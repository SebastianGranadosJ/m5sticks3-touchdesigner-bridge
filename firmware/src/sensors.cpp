#include "sensors.h"

#include <M5Unified.h>

#include "config.h"
#include "fusion.h"
#include "motion.h"
#include "state.h"

static constexpr float DEG2RAD = 0.01745329252f;

// ---- BMI270 ----
// M5Unified leaves the BMI270 at its defaults: accelerometer at 100 Hz (±8 g)
// and gyroscope at 200 Hz (±2000 °/s). The accelerometer is raised to 200 Hz
// so taps (knocks a few milliseconds long) are detected better.
static constexpr uint8_t BMI270_ADDR    = 0x68;
static constexpr uint8_t BMI270_ACC_CONF = 0x40;
static constexpr uint8_t ACC_CONF_200HZ  = 0xA9;   // "performance" filter, normal averaging, ODR 200 Hz

static constexpr float BETA_START = 2.5f;     // at startup: converge quickly to the real orientation
static constexpr float BETA_RUN   = 0.06f;    // afterwards: smooth, trusts the gyroscope more
static constexpr uint32_t START_MS = 1500;

// ---- Buttons ----
// Custom click / double-click / hold logic. (M5Unified's uses the same time
// for "hold" and for the double-click wait, and groups fast clicks into
// series that count as neither click nor double click.)
static constexpr uint32_t HOLD_MS        = 600;  // pressed this long = "hold"
static constexpr uint32_t DCLICK_WIN_MS  = 300;  // max wait between the two clicks of a double click
static constexpr uint32_t TAP_MUTE_MS    = 200;  // ignore taps after a button press/release
static constexpr uint32_t COMBO_HOLD_MS  = 1000; // KEY1 + KEY2 held together this long = toggle the lock

struct ButtonLogic {
  bool wasDown = false;
  bool holdFired = false;
  uint32_t downMs = 0;
  uint32_t lastUpMs = 0;
  uint8_t pendingClicks = 0;
  bool suppressed = false;   // part of a KEY1 + KEY2 combo: no hold or click until released

  // Called while both keys are down: the combo is its own gesture, so this
  // press must not also count as a hold or a click of this key.
  void suppress() {
    suppressed = true;
    pendingClicks = 0;
  }

  // Returns true at the instant the "hold" is reached.
  bool update(bool down, uint32_t now, ButtonData& d) {
    bool holdEvent = false;
    if (down && !wasDown) {            // just pressed
      d.presses++;
      downMs = now;
      holdFired = false;
    }
    if (down && !holdFired && !suppressed && now - downMs >= HOLD_MS) {   // reached "hold"
      holdFired = true;
      d.holds++;
      pendingClicks = 0;               // a "hold" is not part of a click
      holdEvent = true;
    }
    if (!down && wasDown) {            // just released
      if (!holdFired && !suppressed) pendingClicks++;
      suppressed = false;
      lastUpMs = now;
    }
    // The double-click window passed with no other click: decide what it was
    if (!down && pendingClicks && now - lastUpMs > DCLICK_WIN_MS) {
      if (pendingClicks == 1) d.clicks++;
      else d.dclicks++;                // 2 or more fast clicks count as a double click
      pendingClicks = 0;
    }
    d.pressed = down;
    d.holding = down && holdFired;
    wasDown = down;
    return holdEvent;
  }
};

// ---- System (battery and temperature) ----
// A Li-ion battery's voltage does not drop in a straight line: it stays a long
// time between 3.7 and 3.9 V and falls quickly at the end. This table (resting
// voltage -> %) gives a much more realistic percentage than a straight line.
static constexpr uint32_t SYSTEM_PERIOD_MS = 1000;
static constexpr uint32_t CHARGE_HOLD_MS = 10000;  // the pin has gaps of several seconds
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
    // ~10 s smoothing: voltage jumps with every Wi-Fi burst
    s.batVolt = s.valid ? s.batVolt + 0.1f * (v - s.batVolt) : v;
    s.batPct = lipoPercent(s.batVolt);
  }
  s.usb = M5.Power.getVBUSVoltage() > 4000;   // mV; the USB cable gives ~5 V

  // The charger status pin (CHG_STAT, on the PM1 chip) gives stray "not
  // charging" readings while charging. So it counts as charging if there was
  // at least one charging reading in the last CHARGE_HOLD_MS.
  static uint32_t lastChargingMs = 0;
  uint32_t now = millis();
  if (M5.Power.isCharging()) lastChargingMs = now;
  s.charging = s.usb && lastChargingMs != 0 && now - lastChargingMs < CHARGE_HOLD_MS;

  s.tempC = temperatureRead();                // ESP32-S3 internal sensor
  if (!s.valid)
    Serial.printf("[sys] battery %.2f V (%d%%), USB %s\n", s.batVolt, s.batPct, s.usb ? "yes" : "no");
  s.valid = true;
}

static ButtonLogic btnLogic[2];
static uint32_t comboStartMs = 0;   // when both keys went down together (0 = not now)
static bool comboFired = false;     // the lock was already toggled in this combo
static Madgwick fusion;
static MotionDetector motion;
static float biasX = 0, biasY = 0, biasZ = 0; // gyroscope bias (°/s), learned while still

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

    // ---- System (once per second; also uses I2C) ----
    if (!sys.valid || now - lastSystemMs >= SYSTEM_PERIOD_MS) {
      lastSystemMs = now;
      readSystem(sys);
      gState.setSystem(sys);
    }

    // ---- Buttons ----
    M5.update();   // reads the button pins (debounced)
    bool aDown = M5.BtnA.isPressed(), bDown = M5.BtnB.isPressed();
    if (aDown != d.btn[0].pressed || bDown != d.btn[1].pressed)
      motion.suppressTapsUntil(now + TAP_MUTE_MS);   // the button click is not a tap

    // KEY1 + KEY2 held together for COMBO_HOLD_MS = toggle the recalibration
    // lock. One toggle per combo: both keys must be released before the next.
    if (aDown && bDown) {
      btnLogic[0].suppress();
      btnLogic[1].suppress();
      if (comboStartMs == 0) comboStartMs = now | 1;   // never 0 while active
      if (!comboFired && now - comboStartMs >= COMBO_HOLD_MS) {
        comboFired = true;
        bool locked = !gState.locked();
        gState.setLocked(locked);
        d.lockChangedMs = now | 1;
        Serial.printf("[btn] recalibration %s\n", locked ? "LOCKED" : "unlocked");
      }
    } else {
      comboStartMs = 0;
      if (!aDown && !bDown) comboFired = false;
    }

    bool aHold = btnLogic[0].update(aDown, now, d.btn[0]);
    bool bHold = btnLogic[1].update(bDown, now, d.btn[1]);

    // KEY1 hold = "reset references": new front (yaw 0) and recalibrate the
    // microphone's room noise, all at once.
    // KEY2 hold = recalibrate the microphone only.
    // While locked, the holds still reach TD as button events, but they do
    // not recalibrate anything.
    bool locked = gState.locked();
    if ((aHold || bHold) && locked) d.lockDeniedMs = now | 1;
    if ((aHold || bHold) && !locked) gState.requestMicCalibrate();

    // KEY1 hold (or a request from TD) = this is the new "front" (yaw 0).
    // (TD requests are already filtered by the lock in net.cpp.)
    bool zeroYaw = (aHold && !locked) || gState.takeYawZeroRequest();
    if (zeroYaw) {
      fusion.zeroYaw();
      d.yawZeroedMs = now;
    }

    // ---- IMU ----
    // M5Unified already remaps the BMI270 axes for the StickS3.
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

    // Linear acceleration = measured - estimated gravity
    float grx, gry, grz;
    fusion.gravity(grx, gry, grz);
    d.lx = d.ax - grx;  d.ly = d.ay - gry;  d.lz = d.az - grz;

    Quat q = fusion.qZeroed();
    d.qw = q.w;  d.qx = q.x;  d.qy = q.y;  d.qz = q.z;
    d.roll = fusion.roll();
    d.pitch = fusion.pitch();
    d.yaw = fusion.yaw();

    // ---- Motion events ----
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

    // Gyroscope bias: when the stick is still, whatever the gyroscope reads is
    // pure error. Learn it slowly and subtract it. This greatly reduces yaw
    // drift.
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
    Serial.println("[imu] ERROR: IMU not detected");
  } else {
    M5.In_I2C.writeRegister8(BMI270_ADDR, BMI270_ACC_CONF, ACC_CONF_200HZ, 400000);
    uint8_t v = M5.In_I2C.readRegister8(BMI270_ADDR, BMI270_ACC_CONF, 400000);
    Serial.printf("[imu] BMI270 ACC_CONF=0x%02X (%s)\n", v, v == ACC_CONF_200HZ ? "200 Hz" : "could not change it");
  }
  // Core 1, slightly lower priority than the network.
  xTaskCreatePinnedToCore(sensorsTask, "sensors", 6144, nullptr, 5, nullptr, 1);
}
