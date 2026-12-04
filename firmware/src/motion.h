// Software motion-event detection.
//
//  - energy:  how much the stick is moving, smoothed (0 = still).
//  - still:   1 after a while without moving.
//  - shaking: 1 while it is being shaken (with hysteresis: no flicker).
//  - tap:     short, sharp knock (with a finger or against the table).
//  - shake:   a shake gesture (several strong peaks within ~1 s).
//
// Events (tap, shake) are counters that only go up. That way TouchDesigner
// never misses one even if a packet is lost: just watch for the number to
// change.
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
  // linMag: |linear acceleration| in g. gyroMag: |gyroscope| in °/s.
  // accMag: |total acceleration| in g. nowMs: millis(). dt: seconds.
  void update(float linMag, float gyroMag, float accMag, uint32_t nowMs, float dt);
  const MotionEvents& events() const { return ev_; }

  // Do not count taps until this moment (e.g. pressing a button makes a
  // small mechanical knock that is not a tap).
  void suppressTapsUntil(uint32_t ms) { tapSuppressUntilMs_ = ms; }

 private:
  MotionEvents ev_;

  // still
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

  // shake (counter)
  static constexpr int PEAKS = 8;
  uint32_t peakMs_[PEAKS] = {};
  int peakIdx_ = 0;
  bool shakeHigh_ = false;
  uint32_t lastShakeMs_ = 0;
};
