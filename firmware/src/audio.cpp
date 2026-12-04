#include "audio.h"

#include <M5Unified.h>
#include <math.h>

#include "config.h"
#include "state.h"

// ---- Parámetros ----
static constexpr uint32_t SAMPLE_RATE = 16000;  // Hz -> frecuencias hasta 8 kHz
static constexpr int HOP = 256;                  // muestras por bloque (16 ms)
static constexpr int N = 512;                    // tamaño de la FFT (32 ms, 31.25 Hz por bin)
static constexpr float BAND_LO_HZ = 60.0f;       // borde inferior de la banda 0
static constexpr float BAND_HI_HZ = 8000.0f;     // borde superior de la última banda

// ---- Calibración del ruido ambiental ----
// Cada banda tiene su propio "piso" (el ruido del lugar, en dBFS). El valor
// enviado es 0 en el piso y 1 a RANGE_DB por encima. El piso se mide al
// encender (CALIB_S segundos) y al recalibrar (KEY2 mantenido o desde TD).
// Si el lugar se vuelve más silencioso el piso baja solo; nunca sube solo,
// para que una canción larga no termine "aprendida" como si fuera ruido.
static constexpr float RANGE_DB    = 40.0f;   // dB sobre el piso que equivalen a 1.0
static constexpr float CALIB_S     = 2.0f;    // duración de la calibración
static constexpr float CALIB_MARGIN_DB = 6.0f;// margen sobre el promedio (el ruido fluctúa)
static constexpr float FLOOR_DROP_DB_S = 2.0f;// cuánto baja el piso por segundo si hay más silencio

// Suavizado de bajada: los valores suben al instante pero bajan en ~80 ms,
// para que un golpe corto no se pierda entre dos envíos a TD.
static constexpr float RELEASE_S = 0.08f;

// Beat: el bajo supera BEAT_RATIO veces su promedio reciente.
static constexpr float BEAT_RATIO = 1.6f;
static constexpr float BEAT_OVER_FLOOR_DB = 6.0f; // y está al menos 6 dB sobre el ruido
static constexpr uint32_t BEAT_GAP_MS = 200;      // máximo ~5 beats por segundo

// ---- Búferes ----
static int16_t recBuf[2][HOP];          // M5Unified graba aquí, alternando
static float window[N];                 // últimas N muestras (ventana deslizante)
static float hann[N];
static float re[N], im[N];
static float twCos[N / 2], twSin[N / 2];
static int bandLo[AUDIO_BANDS], bandHi[AUDIO_BANDS];
static QueueHandle_t readyQueue;        // punteros a búferes ya llenos

// Lo llama M5Unified (desde su tarea de captura) cuando un búfer está lleno.
static void onBufferReady(void*, void* data, size_t) {
  xQueueSend(readyQueue, &data, 0);
}

// ---------------------------------------------------------------- FFT
// FFT compleja radix-2 iterativa (Cooley-Tukey), in situ sobre re[]/im[].
static void fft() {
  // reordenar por inversión de bits
  for (int i = 1, j = 0; i < N; i++) {
    int bit = N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (int len = 2; len <= N; len <<= 1) {
    int half = len >> 1, step = N / len;
    for (int i = 0; i < N; i += len) {
      for (int k = 0; k < half; k++) {
        float wr = twCos[k * step], wi = -twSin[k * step];
        int a = i + k, b = a + half;
        float xr = re[b] * wr - im[b] * wi;
        float xi = re[b] * wi + im[b] * wr;
        re[b] = re[a] - xr; im[b] = im[a] - xi;
        re[a] += xr;        im[a] += xi;
      }
    }
  }
}

static void prepareTables() {
  for (int i = 0; i < N; i++) hann[i] = 0.5f - 0.5f * cosf(2.0f * M_PI * i / (N - 1));
  for (int k = 0; k < N / 2; k++) {
    twCos[k] = cosf(2.0f * M_PI * k / N);
    twSin[k] = sinf(2.0f * M_PI * k / N);
  }
  // Bandas espaciadas en escala logarítmica (como oye el oído): cada banda
  // cubre el mismo "intervalo musical". Cada una tiene al menos 1 bin.
  const float df = float(SAMPLE_RATE) / N;
  int prevHi = 1;
  for (int b = 0; b < AUDIO_BANDS; b++) {
    float f0 = BAND_LO_HZ * powf(BAND_HI_HZ / BAND_LO_HZ, float(b) / AUDIO_BANDS);
    float f1 = BAND_LO_HZ * powf(BAND_HI_HZ / BAND_LO_HZ, float(b + 1) / AUDIO_BANDS);
    int lo = max(prevHi, int(roundf(f0 / df)));
    int hi = max(lo + 1, int(roundf(f1 / df)));
    hi = min(hi, N / 2);
    lo = min(lo, hi - 1);
    bandLo[b] = lo; bandHi[b] = hi;   // bins [lo, hi)
    prevHi = hi;
  }
}

static float toNorm(float db, float floorDb) {
  float v = (db - floorDb) / RANGE_DB;
  return v < 0 ? 0 : (v > 1 ? 1 : v);
}

// Pisos de ruido: [0..AUDIO_BANDS-1] = bandas, [AUDIO_BANDS] = nivel general,
// [AUDIO_BANDS+1] = bajo (para el beat).
static constexpr int NFLOOR = AUDIO_BANDS + 2;
static float floorDb[NFLOOR];
static float smoothDb[NFLOOR];  // dB suavizados (~0.5 s): el valor instantáneo fluctúa demasiado
static double calibSum[NFLOOR];
static int calibCount = 0;
static int calibTarget = 0;   // > 0 mientras se calibra

// ---------------------------------------------------------------- tarea

static void audioTask(void*) {
  AudioData a;
  const float hopS = float(HOP) / SAMPLE_RATE;
  const float release = expf(-hopS / RELEASE_S);
  // Una FFT de una sinusoide a escala completa con ventana Hann da |X| = 32768 * N / 4
  const float fullScale = 32768.0f * N / 4.0f;
  float bassAvg = 0;
  uint32_t lastBeatMs = 0;
  const int calibHops = int(CALIB_S / hopS);
  for (int i = 0; i < NFLOOR; i++) floorDb[i] = smoothDb[i] = -60.0f;   // provisional hasta calibrar
  const float kSmooth = hopS / (0.5f + hopS);
  float bassFast = 0;   // potencia del bajo con un suavizado corto (~30 ms) para el beat
  bool startCalib = true;                                 // calibrar al encender

  // Dos pedidos en cola: mientras procesamos uno, se graba el otro (sin huecos).
  M5.Mic.record(recBuf[0], HOP, SAMPLE_RATE);
  M5.Mic.record(recBuf[1], HOP, SAMPLE_RATE);

  for (;;) {
    int16_t* buf;
    if (xQueueReceive(readyQueue, &buf, pdMS_TO_TICKS(500)) != pdTRUE) {
      Serial.println("[mic] sin datos del microfono");
      continue;
    }

    // Correr la ventana y agregar el bloque nuevo; nivel RMS y pico
    memmove(window, window + HOP, sizeof(float) * (N - HOP));
    double sumSq = 0;
    int peak = 0;
    for (int i = 0; i < HOP; i++) {
      int s = buf[i];
      window[N - HOP + i] = float(s);
      sumSq += double(s) * s;
      int as = s < 0 ? -s : s;
      if (as > peak) peak = as;
    }
    // Devolver el búfer a M5Unified para que siga grabando en él
    M5.Mic.record(buf, HOP, SAMPLE_RATE);

    float rms = sqrtf(float(sumSq / HOP)) / 32768.0f;
    float pk = peak / 32768.0f;
    a.rms = max(rms, a.rms * release);
    a.peak = max(pk, a.peak * release);
    a.db = 20.0f * log10f(rms + 1e-6f);

    // FFT
    for (int i = 0; i < N; i++) { re[i] = window[i] * hann[i]; im[i] = 0; }
    fft();

    // dB de cada banda, del nivel general y del bajo
    float dbs[NFLOOR];
    float bassPow = 0;
    for (int b = 0; b < AUDIO_BANDS; b++) {
      float p = 0;
      for (int k = bandLo[b]; k < bandHi[b]; k++) p += re[k] * re[k] + im[k] * im[k];
      p /= float(bandHi[b] - bandLo[b]);                 // potencia media por bin
      dbs[b] = 10.0f * log10f(p / (fullScale * fullScale) + 1e-12f);
      if (b < 4) bassPow += p;                           // bandas 0-3 ≈ 60-160 Hz
    }
    dbs[AUDIO_BANDS] = a.db;
    bassFast += 0.5f * (bassPow - bassFast);
    float bassDb = 10.0f * log10f(bassFast / 4.0f / (fullScale * fullScale) + 1e-12f);
    dbs[AUDIO_BANDS + 1] = bassDb;
    for (int i = 0; i < NFLOOR; i++) smoothDb[i] += kSmooth * (dbs[i] - smoothDb[i]);

    // ---- Calibración ----
    uint32_t now = millis();
    if (gState.takeMicCalibrateRequest()) startCalib = true;
    if (startCalib) {
      startCalib = false;
      calibTarget = calibHops;
      calibCount = 0;
      for (int i = 0; i < NFLOOR; i++) calibSum[i] = 0;
      a.calibrating = true;
      Serial.println("[mic] calibrando el ruido ambiental (silencio, por favor)...");
    }
    if (calibTarget > 0) {
      for (int i = 0; i < NFLOOR; i++) calibSum[i] += dbs[i];
      if (++calibCount >= calibTarget) {
        for (int i = 0; i < NFLOOR; i++) floorDb[i] = float(calibSum[i] / calibCount) + CALIB_MARGIN_DB;
        calibTarget = 0;
        a.calibrating = false;
        a.calibratedMs = now;
        Serial.printf("[mic] calibrado: piso general %.0f dBFS, graves %.0f, agudos %.0f\n",
                      floorDb[AUDIO_BANDS], floorDb[0], floorDb[AUDIO_BANDS - 1]);
      }
    } else {
      // Si hay más silencio que cuando se calibró (el promedio suavizado queda
      // 3 dB por debajo del promedio calibrado), el piso baja poco a poco.
      for (int i = 0; i < NFLOOR; i++)
        if (smoothDb[i] < floorDb[i] - CALIB_MARGIN_DB - 3.0f) floorDb[i] -= FLOOR_DROP_DB_S * hopS;
    }

    // ---- Valores normalizados (0 = ruido ambiental) ----
    for (int b = 0; b < AUDIO_BANDS; b++)
      a.bands[b] = max(toNorm(dbs[b], floorDb[b]), a.bands[b] * release);
    a.level = max(toNorm(a.db, floorDb[AUDIO_BANDS]), a.level * release);

    // Beat: subida brusca del bajo respecto a su promedio del último segundo
    if (!a.calibrating && bassAvg > 0 && bassFast > bassAvg * BEAT_RATIO &&
        bassDb > floorDb[AUDIO_BANDS + 1] + BEAT_OVER_FLOOR_DB &&
        now - lastBeatMs > BEAT_GAP_MS) {
      a.beats++;
      lastBeatMs = now;
    }
    float k = hopS / (1.0f + hopS);   // promedio con constante de ~1 s
    bassAvg += k * (bassFast - bassAvg);

    a.frames++;
    gState.setAudio(a);
  }
}

bool audioBegin() {
  auto cfg = M5.Mic.config();
  cfg.sample_rate = SAMPLE_RATE;
  cfg.task_pinned_core = 1;
  M5.Mic.config(cfg);
  bool ok = M5.Mic.begin();
  Serial.printf("[mic] %s\n", ok ? "microfono listo (16 kHz)" : "ERROR: no se pudo iniciar el microfono");
  return ok;
}

void audioStartTask() {
  prepareTables();
  readyQueue = xQueueCreate(4, sizeof(int16_t*));
  M5.Mic.setBufferReleaseCallback(nullptr, onBufferReady);
  // Núcleo 1, prioridad menor que sensores y red.
  xTaskCreatePinnedToCore(audioTask, "audio", 6144, nullptr, 4, nullptr, 1);
}
