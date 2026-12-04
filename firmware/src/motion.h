// Detección de eventos de movimiento por software.
//
//  - energy:  qué tanto se está moviendo el stick, suavizado (0 = quieto).
//  - still:   1 si lleva un rato sin moverse.
//  - shaking: 1 mientras se sacude (con histéresis: no parpadea).
//  - tap:     golpe corto y seco (con el dedo o contra la mesa).
//  - shake:   sacudida (varios picos fuertes seguidos en ~1 s).
//
// Los eventos (tap, shake) se cuentan con contadores que solo suben. Así
// TouchDesigner no se pierde ninguno aunque se pierda algún paquete: basta
// con ver cuándo cambia el número.
#pragma once
#include <stdint.h>

struct MotionEvents {
  float energy = 0;
  bool still = false;
  bool shaking = false;
  uint32_t taps = 0;
  uint32_t shakes = 0;
};

class MotionDetector {
 public:
  // linMag: |aceleración lineal| en g. gyroMag: |giroscopio| en °/s.
  // accMag: |aceleración total| en g. nowMs: millis(). dt: segundos.
  void update(float linMag, float gyroMag, float accMag, uint32_t nowMs, float dt);
  const MotionEvents& events() const { return ev_; }

  // No contar taps hasta este momento (ej. al presionar un botón, el
  // clic mecánico produce un golpecito que no es un tap).
  void suppressTapsUntil(uint32_t ms) { tapSuppressUntilMs_ = ms; }

 private:
  MotionEvents ev_;

  // quieto
  uint32_t calmSinceMs_ = 0;
  bool calm_ = false;

  // shaking
  uint32_t shakeLowSinceMs_ = 0;

  // tap
  bool tapHigh_ = false;
  uint32_t tapStartMs_ = 0;
  uint32_t lastTapMs_ = 0;
  uint32_t tapSuppressUntilMs_ = 0;
  float preEnergy_ = 0;

  // sacudida (contador)
  static constexpr int PEAKS = 8;
  uint32_t peakMs_[PEAKS] = {};
  int peakIdx_ = 0;
  bool shakeHigh_ = false;
  uint32_t lastShakeMs_ = 0;
};
