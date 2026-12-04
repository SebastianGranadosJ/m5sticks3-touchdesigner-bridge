#include "motion.h"

#include <math.h>

// ---- Umbrales (ajústalos si los eventos salen muy sensibles o muy duros) ----
static constexpr float STILL_ACC_TOL   = 0.06f;  // |acc| debe estar a ±0.06 g de 1 g
static constexpr float STILL_GYRO_MAX  = 4.0f;   // y el giro por debajo de 4 °/s
static constexpr uint32_t STILL_MS     = 500;    // durante medio segundo

static constexpr float SHAKING_ON      = 0.9f;   // energía para empezar "shaking"
static constexpr float SHAKING_OFF     = 0.5f;   // energía para terminarlo...
static constexpr uint32_t SHAKING_OFF_MS = 300;  // ...si se mantiene baja este tiempo

static constexpr float TAP_TH          = 1.2f;   // pico de aceleración lineal (g)
static constexpr uint32_t TAP_MAX_MS   = 60;     // un tap dura menos que esto
static constexpr uint32_t TAP_GAP_MS   = 150;    // separación mínima entre taps
static constexpr float TAP_PRE_ENERGY  = 0.35f;  // antes del tap el stick debe estar tranquilo

static constexpr float SHAKE_TH        = 1.0f;   // pico de |acc| - 1 g (g)
static constexpr uint32_t SHAKE_WIN_MS = 1000;   // ventana para contar picos
static constexpr int SHAKE_PEAKS       = 4;      // picos necesarios en la ventana
static constexpr uint32_t SHAKE_GAP_MS = 1000;   // una sacudida por segundo como máximo

void MotionDetector::update(float linMag, float gyroMag, float accMag, uint32_t now, float dt) {
  // --- energía: mezcla de movimiento lineal y giro, suavizada (~0.15 s) ---
  float raw = linMag + gyroMag / 360.0f;
  float a = dt / (0.15f + dt);
  ev_.energy += a * (raw - ev_.energy);

  // --- quieto ---
  bool calmNow = fabsf(accMag - 1.0f) < STILL_ACC_TOL && gyroMag < STILL_GYRO_MAX;
  if (calmNow && !calm_) calmSinceMs_ = now;
  calm_ = calmNow;
  ev_.still = calm_ && (now - calmSinceMs_ >= STILL_MS);

  // --- shaking: energía alta, con histéresis para que no parpadee ---
  if (!ev_.shaking) {
    if (ev_.energy > SHAKING_ON) ev_.shaking = true;
    shakeLowSinceMs_ = now;
  } else if (ev_.energy > SHAKING_OFF) {
    shakeLowSinceMs_ = now;
  } else if (now - shakeLowSinceMs_ > SHAKING_OFF_MS) {
    ev_.shaking = false;
  }

  // --- tap: sube por encima del umbral y baja rápido ---
  if (!tapHigh_ && linMag > TAP_TH) {
    tapHigh_ = true;
    tapStartMs_ = now;
    preEnergy_ = ev_.energy;   // energía justo antes del golpe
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

  // --- sacudida (contador): varios picos fuertes dentro de una ventana ---
  // Usa |acc| - 1 g (no la aceleración lineal), porque al sacudir fuerte la
  // estimación de orientación se desajusta y la lineal deja de ser fiable.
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
