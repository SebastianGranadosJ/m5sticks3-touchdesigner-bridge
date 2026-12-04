#include "audio.h"

#include <M5Unified.h>
#include <math.h>

#include "config.h"
#include "state.h"

// ---- Parameters ----
static constexpr uint32_t SAMPLE_RATE = 16000;  // Hz -> frequencies up to 8 kHz
static constexpr int HOP = 256;                  // samples per block (16 ms)
static constexpr int N = 512;                    // FFT size (32 ms, 31.25 Hz per bin)
static constexpr float BAND_LO_HZ = 60.0f;       // lower edge of band 0
static constexpr float BAND_HI_HZ = 8000.0f;     // upper edge of the last band

// ---- Room-noise calibration ----
// Each band has its own "floor" (the room noise, in dBFS). The value sent is
// 0 at the floor and 1 at RANGE_DB above it. The floor is measured at boot
// (CALIB_S seconds) and on recalibration (KEY1/KEY2 hold or from TD).
// If the room gets quieter the floor drops by itself; it never rises by
// itself, so a long song does not end up "learned" as if it were noise.
static constexpr float RANGE_DB    = 40.0f;   // dB above the floor that map to 1.0
static constexpr float CALIB_S     = 2.0f;    // calibration length
static constexpr float CALIB_MARGIN_DB = 6.0f;// margin above the average (noise fluctuates)
static constexpr float FLOOR_DROP_DB_S = 2.0f;// how fast the floor drops per second when it gets quieter

// Release smoothing: values rise instantly but fall over ~80 ms, so a short
// hit is not lost between two sends to TD.
static constexpr float RELEASE_S = 0.08f;

// Beat: the bass exceeds BEAT_RATIO times its recent average.
static constexpr float BEAT_RATIO = 1.6f;
static constexpr float BEAT_OVER_FLOOR_DB = 6.0f; // and is at least 6 dB above the noise
static constexpr uint32_t BEAT_GAP_MS = 200;      // at most ~5 beats per second

// ---- Buffers ----
static int16_t recBuf[2][HOP];          // M5Unified records here, alternating
static float window[N];                 // last N samples (sliding window)
static float hann[N];
static float re[N], im[N];
static float twCos[N / 2], twSin[N / 2];
static int bandLo[AUDIO_BANDS], bandHi[AUDIO_BANDS];
static QueueHandle_t readyQueue;        // pointers to buffers that are full

// Called by M5Unified (from its capture task) when a buffer is full.
static void onBufferReady(void*, void* data, size_t) {
  xQueueSend(readyQueue, &data, 0);
}

// ---------------------------------------------------------------- FFT
// Iterative radix-2 complex FFT (Cooley-Tukey), in place on re[]/im[].
static void fft() {
  // bit-reversal reordering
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
  // Log-spaced bands (the way the ear hears): each band covers the same
  // "musical interval". Each one has at least 1 bin.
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

// Noise floors: [0..AUDIO_BANDS-1] = bands, [AUDIO_BANDS] = overall level,
// [AUDIO_BANDS+1] = bass (for the beat).
static constexpr int NFLOOR = AUDIO_BANDS + 2;
static float floorDb[NFLOOR];
static float smoothDb[NFLOOR];  // smoothed dB (~0.5 s): the instant value fluctuates too much
static double calibSum[NFLOOR];
static int calibCount = 0;
static int calibTarget = 0;   // > 0 while calibrating

// ---------------------------------------------------------------- task

static void audioTask(void*) {
  AudioData a;
  const float hopS = float(HOP) / SAMPLE_RATE;
  const float release = expf(-hopS / RELEASE_S);
  // An FFT of a full-scale sine with a Hann window gives |X| = 32768 * N / 4
  const float fullScale = 32768.0f * N / 4.0f;
  float bassAvg = 0;
  uint32_t lastBeatMs = 0;
  const int calibHops = int(CALIB_S / hopS);
  for (int i = 0; i < NFLOOR; i++) floorDb[i] = smoothDb[i] = -60.0f;   // provisional until calibrated
  const float kSmooth = hopS / (0.5f + hopS);
  float bassFast = 0;   // bass power with short smoothing (~30 ms) for the beat
  bool startCalib = true;                                 // calibrate at boot

  // Two requests queued: while one is processed, the other records (no gaps).
  M5.Mic.record(recBuf[0], HOP, SAMPLE_RATE);
  M5.Mic.record(recBuf[1], HOP, SAMPLE_RATE);

  for (;;) {
    int16_t* buf;
    if (xQueueReceive(readyQueue, &buf, pdMS_TO_TICKS(500)) != pdTRUE) {
      Serial.println("[mic] no data from the microphone");
      continue;
    }

    // Shift the window and append the new block; RMS level and peak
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
    // Hand the buffer back to M5Unified so it keeps recording into it
    M5.Mic.record(buf, HOP, SAMPLE_RATE);

    float rms = sqrtf(float(sumSq / HOP)) / 32768.0f;
    float pk = peak / 32768.0f;
    a.rms = max(rms, a.rms * release);
    a.peak = max(pk, a.peak * release);
    a.db = 20.0f * log10f(rms + 1e-6f);

    // FFT
    for (int i = 0; i < N; i++) { re[i] = window[i] * hann[i]; im[i] = 0; }
    fft();

    // dB of each band, the overall level and the bass
    float dbs[NFLOOR];
    float bassPow = 0;
    for (int b = 0; b < AUDIO_BANDS; b++) {
      float p = 0;
      for (int k = bandLo[b]; k < bandHi[b]; k++) p += re[k] * re[k] + im[k] * im[k];
      p /= float(bandHi[b] - bandLo[b]);                 // mean power per bin
      dbs[b] = 10.0f * log10f(p / (fullScale * fullScale) + 1e-12f);
      if (b < 4) bassPow += p;                           // bands 0-3 ≈ 60-160 Hz
    }
    dbs[AUDIO_BANDS] = a.db;
    bassFast += 0.5f * (bassPow - bassFast);
    float bassDb = 10.0f * log10f(bassFast / 4.0f / (fullScale * fullScale) + 1e-12f);
    dbs[AUDIO_BANDS + 1] = bassDb;
    for (int i = 0; i < NFLOOR; i++) smoothDb[i] += kSmooth * (dbs[i] - smoothDb[i]);

    // ---- Calibration ----
    uint32_t now = millis();
    if (gState.takeMicCalibrateRequest()) startCalib = true;
    if (startCalib) {
      startCalib = false;
      calibTarget = calibHops;
      calibCount = 0;
      for (int i = 0; i < NFLOOR; i++) calibSum[i] = 0;
      a.calibrating = true;
      Serial.println("[mic] calibrating room noise (quiet, please)...");
    }
    if (calibTarget > 0) {
      for (int i = 0; i < NFLOOR; i++) calibSum[i] += dbs[i];
      if (++calibCount >= calibTarget) {
        for (int i = 0; i < NFLOOR; i++) floorDb[i] = float(calibSum[i] / calibCount) + CALIB_MARGIN_DB;
        calibTarget = 0;
        a.calibrating = false;
        a.calibratedMs = now;
        Serial.printf("[mic] calibrated: overall floor %.0f dBFS, low %.0f, high %.0f\n",
                      floorDb[AUDIO_BANDS], floorDb[0], floorDb[AUDIO_BANDS - 1]);
      }
    } else {
      // If it is quieter than during calibration (the smoothed average is 3 dB
      // below the calibrated average), the floor drops slowly.
      for (int i = 0; i < NFLOOR; i++)
        if (smoothDb[i] < floorDb[i] - CALIB_MARGIN_DB - 3.0f) floorDb[i] -= FLOOR_DROP_DB_S * hopS;
    }

    // ---- Normalized values (0 = room noise) ----
    for (int b = 0; b < AUDIO_BANDS; b++)
      a.bands[b] = max(toNorm(dbs[b], floorDb[b]), a.bands[b] * release);
    a.level = max(toNorm(a.db, floorDb[AUDIO_BANDS]), a.level * release);

    // Beat: sudden rise of the bass over its average of the last second
    if (!a.calibrating && bassAvg > 0 && bassFast > bassAvg * BEAT_RATIO &&
        bassDb > floorDb[AUDIO_BANDS + 1] + BEAT_OVER_FLOOR_DB &&
        now - lastBeatMs > BEAT_GAP_MS) {
      a.beats++;
      lastBeatMs = now;
    }
    float k = hopS / (1.0f + hopS);   // average with a ~1 s time constant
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
  Serial.printf("[mic] %s\n", ok ? "microphone ready (16 kHz)" : "ERROR: could not start the microphone");
  return ok;
}

void audioStartTask() {
  prepareTables();
  readyQueue = xQueueCreate(4, sizeof(int16_t*));
  M5.Mic.setBufferReleaseCallback(nullptr, onBufferReady);
  // Core 1, lower priority than sensors and network.
  xTaskCreatePinnedToCore(audioTask, "audio", 6144, nullptr, 4, nullptr, 1);
}
