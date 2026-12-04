#include "motion.h"

#include <math.h>

// ---- Thresholds (tune them if events are too sensitive or too hard to trigger) ----
static constexpr float STILL_ACC_TOL   = 0.06f;  // |acc| must be within ±0.06 g of 1 g
static constexpr float STILL_GYRO_MAX  = 4.0f;   // and rotation below 4 °/s
static constexpr uint32_t STILL_MS     = 500;    // for half a second

static constexpr float SHAKING_ON      = 0.9f;   // energy to start "shaking"
static constexpr float SHAKING_OFF     = 0.5f;   // energy to end it...
static constexpr uint32_t SHAKING_OFF_MS = 300;  // ...if it stays low this long

static constexpr float TAP_TH          = 1.2f;   // linear-acceleration peak (g)
static constexpr uint32_t TAP_MAX_MS   = 60;     // a tap is shorter than this
static constexpr uint32_t TAP_GAP_MS   = 150;    // minimum time between taps
static constexpr float TAP_PRE_ENERGY  = 0.35f;  // the stick must be calm before the tap

static constexpr float SHAKE_TH        = 1.0f;   // peak of |acc| - 1 g (g)
static constexpr uint32_t SHAKE_WIN_MS = 1000;   // window for counting peaks
static constexpr int SHAKE_PEAKS       = 4;      // peaks needed inside the window
static constexpr uint32_t SHAKE_GAP_MS = 1000;   // at most one shake per second

void MotionDetector::update(float linMag, float gyroMag, float accMag, uint32_t now, float dt) {
  // --- energy: mix of linear motion and rotation, smoothed (~0.15 s) ---
  float raw = linMag + gyroMag / 360.0f;
  float a = dt / (0.15f + dt);
  ev_.energy += a * (raw - ev_.energy);

  // --- still ---
  bool calmNow = fabsf(accMag - 1.0f) < STILL_ACC_TOL && gyroMag < STILL_GYRO_MAX;
  if (calmNow && !calm_) calmSinceMs_ = now;
  calm_ = calmNow;
  ev_.still = calm_ && (now - calmSinceMs_ >= STILL_MS);

  // --- shaking: high energy, with hysteresis so it does not flicker ---
  if (!ev_.shaking) {
    if (ev_.energy > SHAKING_ON) ev_.shaking = true;
    shakeLowSinceMs_ = now;
  } else if (ev_.energy > SHAKING_OFF) {
    shakeLowSinceMs_ = now;
  } else if (now - shakeLowSinceMs_ > SHAKING_OFF_MS) {
    ev_.shaking = false;
  }

  // --- tap: goes above the threshold and drops back quickly ---
  if (!tapHigh_ && linMag > TAP_TH) {
    tapHigh_ = true;
    tapStartMs_ = now;
    preEnergy_ = ev_.energy;   // energy right before the knock
  } else if (tapHigh_ && linMag < TAP_TH * 0.5f) {
    tapHigh_ = false;
    bool shortSpike = now - tapStartMs_ <= TAP_MAX_MS;
    bool calmBefore = preEnergy_ < TAP_PRE_ENERGY;
    bool notShaking = !ev_.shaking && now - lastShakeMs_ > SHAKE_GAP_MS;
    bool notButton = int32_t(now - tapSuppressUntilMs_) > 0;
    if (shortSpike && calmBefore && notShaking && notButton && now - lastTapMs_ > TAP_GAP_MS) {
      ev_.taps++;
      lastTapMs_ = now;
    }
  }

  // --- shake (counter): several strong peaks inside a time window ---
  // Uses |acc| - 1 g (not linear acceleration), because hard shaking throws
  // off the orientation estimate and linear acceleration stops being reliable.
  float dev = fabsf(accMag - 1.0f);
  if (!shakeHigh_ && dev > SHAKE_TH) {
    shakeHigh_ = true;
    peakMs_[peakIdx_] = now;
    peakIdx_ = (peakIdx_ + 1) % PEAKS;
  } else if (shakeHigh_ && dev < SHAKE_TH * 0.5f) {
    shakeHigh_ = false;
  }
  int recent = 0;
  for (int i = 0; i < PEAKS; i++)
    if (peakMs_[i] && now - peakMs_[i] <= SHAKE_WIN_MS) recent++;
  if (recent >= SHAKE_PEAKS && now - lastShakeMs_ > SHAKE_GAP_MS) {
    ev_.shakes++;
    lastShakeMs_ = now;
  }
}
