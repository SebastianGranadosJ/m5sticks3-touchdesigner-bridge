#include "sensors.h"

#include <M5Unified.h>

#include "config.h"
#include "fusion.h"
#include "motion.h"
#include "state.h"

static constexpr float DEG2RAD = 0.01745329252f;

// ---- BMI270 ----
// M5Unified deja el BMI270 con sus valores de fábrica: acelerómetro a 100 Hz
// (±8 g) y giroscopio a 200 Hz (±2000 °/s). Subimos el acelerómetro a 200 Hz
// para que los taps (golpes de pocos milisegundos) se detecten mejor.
static constexpr uint8_t BMI270_ADDR    = 0x68;
static constexpr uint8_t BMI270_ACC_CONF = 0x40;
static constexpr uint8_t ACC_CONF_200HZ  = 0xA9;   // filtro "performance", promedio normal, ODR 200 Hz

static constexpr float BETA_START = 2.5f;     // al arrancar: converge rápido a la orientación real
static constexpr float BETA_RUN   = 0.06f;    // luego: suave, confía más en el giroscopio
static constexpr uint32_t START_MS = 1500;

// ---- Botones ----
// Lógica propia de clic / doble clic / mantener. (La de M5Unified usa el
// mismo tiempo para "mantener" y para esperar el doble clic, y junta los
// clics rápidos en series que no cuentan como clic ni doble clic.)
static constexpr uint32_t HOLD_MS        = 600;  // presionado este tiempo = "mantener"
static constexpr uint32_t DCLICK_WIN_MS  = 300;  // espera máxima entre los dos clics de un doble clic
static constexpr uint32_t TAP_MUTE_MS    = 200;  // ignorar taps tras presionar/soltar un botón

struct ButtonLogic {
  bool wasDown = false;
  bool holdFired = false;
  uint32_t downMs = 0;
  uint32_t lastUpMs = 0;
  uint8_t pendingClicks = 0;

  // Devuelve true en el instante en que se cumple el "mantener".
  bool update(bool down, uint32_t now, ButtonData& d) {
    bool holdEvent = false;
    if (down && !wasDown) {            // se acaba de presionar
      d.presses++;
      downMs = now;
      holdFired = false;
    }
    if (down && !holdFired && now - downMs >= HOLD_MS) {   // llegó a "mantener"
      holdFired = true;
      d.holds++;
      pendingClicks = 0;               // un "mantener" no es parte de un clic
      holdEvent = true;
    }
    if (!down && wasDown) {            // se acaba de soltar
      if (!holdFired) pendingClicks++;
      lastUpMs = now;
    }
    // Pasó la ventana del doble clic sin otro clic: decidir qué fue
    if (!down && pendingClicks && now - lastUpMs > DCLICK_WIN_MS) {
      if (pendingClicks == 1) d.clicks++;
      else d.dclicks++;                // 2 o más clics rápidos cuentan como doble clic
      pendingClicks = 0;
    }
    d.pressed = down;
    d.holding = down && holdFired;
    wasDown = down;
    return holdEvent;
  }
};

// ---- Sistema (batería y temperatura) ----
// El voltaje de una batería de litio no baja en línea recta: se queda mucho
// tiempo entre 3.7 y 3.9 V y cae rápido al final. Esta tabla (voltaje en
// reposo -> %) da un porcentaje mucho más realista que una recta.
static constexpr uint32_t SYSTEM_PERIOD_MS = 1000;
static constexpr uint32_t CHARGE_HOLD_MS = 10000;  // el pin da huecos de varios segundos
static const float LIPO_V[]   = {3.30f, 3.61f, 3.69f, 3.73f, 3.77f, 3.80f, 3.84f, 3.87f, 3.91f, 3.98f, 4.08f, 4.20f};
static const float LIPO_PCT[] = {0,     5,     10,    20,    30,    40,    50,    60,    65,    75,    85,    100};

static int lipoPercent(float v) {
  const int n = sizeof(LIPO_V) / sizeof(LIPO_V[0]);
  if (v <= LIPO_V[0]) return 0;
  if (v >= LIPO_V[n - 1]) return 100;
  for (int i = 1; i < n; i++)
    if (v < LIPO_V[i]) {
      float t = (v - LIPO_V[i - 1]) / (LIPO_V[i] - LIPO_V[i - 1]);
      return int(LIPO_PCT[i - 1] + t * (LIPO_PCT[i] - LIPO_PCT[i - 1]) + 0.5f);
    }
  return 100;
}

static void readSystem(SystemData& s) {
  int mv = M5.Power.getBatteryVoltage();
  if (mv > 2500 && mv < 4500) {
    float v = mv / 1000.0f;
    // Suavizado de ~10 s: el voltaje salta con cada ráfaga de Wi-Fi
    s.batVolt = s.valid ? s.batVolt + 0.1f * (v - s.batVolt) : v;
    s.batPct = lipoPercent(s.batVolt);
  }
  s.usb = M5.Power.getVBUSVoltage() > 4000;   // mV; el cable USB da ~5 V

  // El pin de estado del cargador (CHG_STAT, en el chip PM1) da lecturas
  // sueltas de "no cargando" mientras carga. Por eso se cuenta como cargando
  // si hubo al menos una lectura de carga en los últimos CHARGE_HOLD_MS.
  static uint32_t lastChargingMs = 0;
  uint32_t now = millis();
  if (M5.Power.isCharging()) lastChargingMs = now;
  s.charging = s.usb && lastChargingMs != 0 && now - lastChargingMs < CHARGE_HOLD_MS;

  s.tempC = temperatureRead();                // sensor interno del ESP32-S3
  if (!s.valid)
    Serial.printf("[sys] bateria %.2f V (%d%%), USB %s\n", s.batVolt, s.batPct, s.usb ? "si" : "no");
  s.valid = true;
}

static ButtonLogic btnLogic[2];
static Madgwick fusion;
static MotionDetector motion;
static float biasX = 0, biasY = 0, biasZ = 0; // sesgo del giroscopio (°/s), se aprende estando quieto

static void sensorsTask(void*) {
  const TickType_t period = pdMS_TO_TICKS(1000 / SENSOR_HZ);
  TickType_t lastWake = xTaskGetTickCount();
  const uint32_t startMs = millis();
  uint32_t lastUs = micros();
  SensorData d;
  SystemData sys;
  uint32_t lastSystemMs = 0;

  fusion.setBeta(BETA_START);

  for (;;) {
    vTaskDelayUntil(&lastWake, period);
    uint32_t now = millis();

    // ---- Sistema (1 vez por segundo; también usa el I2C) ----
    if (!sys.valid || now - lastSystemMs >= SYSTEM_PERIOD_MS) {
      lastSystemMs = now;
      readSystem(sys);
      gState.setSystem(sys);
    }

    // ---- Botones ----
    M5.update();   // lee los pines de los botones (con antirrebote)
    bool aDown = M5.BtnA.isPressed(), bDown = M5.BtnB.isPressed();
    if (aDown != d.btn[0].pressed || bDown != d.btn[1].pressed)
      motion.suppressTapsUntil(now + TAP_MUTE_MS);   // el clic del botón no es un tap
    bool aHold = btnLogic[0].update(aDown, now, d.btn[0]);
    bool bHold = btnLogic[1].update(bDown, now, d.btn[1]);

    // KEY1 mantenido = "reiniciar referencias": nuevo frente (yaw 0) y
    // recalibrar el ruido ambiental del micrófono, todo de una vez.
    // KEY2 mantenido = solo recalibrar el micrófono.
    if (aHold || bHold) gState.requestMicCalibrate();

    // KEY1 mantenido (o pedido desde TD) = este es el nuevo "frente" (yaw 0)
    bool zeroYaw = aHold || gState.takeYawZeroRequest();
    if (zeroYaw) {
      fusion.zeroYaw();
      d.yawZeroedMs = now;
    }

    // ---- IMU ----
    // M5Unified ya corrige la orientación de los ejes del BMI270 en el StickS3.
    if (!M5.Imu.update()) {
      gState.setSensors(d);
      continue;
    }
    auto raw = M5.Imu.getImuData();
    uint32_t us = micros();
    float dt = (us - lastUs) * 1e-6f;
    lastUs = us;
    if (dt <= 0 || dt > 0.1f) dt = 1.0f / SENSOR_HZ;

    d.ax = raw.accel.x;  d.ay = raw.accel.y;  d.az = raw.accel.z;
    d.gx = raw.gyro.x - biasX;
    d.gy = raw.gyro.y - biasY;
    d.gz = raw.gyro.z - biasZ;

    if (now - startMs > START_MS) fusion.setBeta(BETA_RUN);
    fusion.update(d.gx * DEG2RAD, d.gy * DEG2RAD, d.gz * DEG2RAD, d.ax, d.ay, d.az, dt);

    // Aceleración lineal = medida - gravedad estimada
    float grx, gry, grz;
    fusion.gravity(grx, gry, grz);
    d.lx = d.ax - grx;  d.ly = d.ay - gry;  d.lz = d.az - grz;

    Quat q = fusion.qZeroed();
    d.qw = q.w;  d.qx = q.x;  d.qy = q.y;  d.qz = q.z;
    d.roll = fusion.roll();
    d.pitch = fusion.pitch();
    d.yaw = fusion.yaw();

    // ---- Eventos de movimiento ----
    float linMag = sqrtf(d.lx * d.lx + d.ly * d.ly + d.lz * d.lz);
    float gyroMag = sqrtf(d.gx * d.gx + d.gy * d.gy + d.gz * d.gz);
    float accMag = sqrtf(d.ax * d.ax + d.ay * d.ay + d.az * d.az);
    motion.update(linMag, gyroMag, accMag, now, dt);
    const MotionEvents& ev = motion.events();
    d.energy = ev.energy;
    d.still = ev.still;
    d.shaking = ev.shaking;
    d.taps = ev.taps;
    d.shakes = ev.shakes;

    // Sesgo del giroscopio: cuando el stick está quieto, lo que marca el
    // giroscopio es error puro. Lo aprendemos despacio y lo restamos.
    // Esto reduce mucho la deriva del yaw.
    if (ev.still) {
      const float k = 0.01f;
      biasX += k * (raw.gyro.x - biasX);
      biasY += k * (raw.gyro.y - biasY);
      biasZ += k * (raw.gyro.z - biasZ);
    }

    d.samples++;
    gState.setSensors(d);
  }
}

void sensorsStartTask() {
  if (!M5.Imu.isEnabled()) {
    Serial.println("[imu] ERROR: no se detecto la IMU");
  } else {
    M5.In_I2C.writeRegister8(BMI270_ADDR, BMI270_ACC_CONF, ACC_CONF_200HZ, 400000);
    uint8_t v = M5.In_I2C.readRegister8(BMI270_ADDR, BMI270_ACC_CONF, 400000);
    Serial.printf("[imu] BMI270 ACC_CONF=0x%02X (%s)\n", v, v == ACC_CONF_200HZ ? "200 Hz" : "no se pudo cambiar");
  }
  // Núcleo 1, prioridad un poco menor que la red.
  xTaskCreatePinnedToCore(sensorsTask, "sensors", 6144, nullptr, 5, nullptr, 1);
}
