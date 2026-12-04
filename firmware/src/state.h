// "Shared state": the latest reading of everything.
//
// Each task writes its own part and the others read a COPY. The copy is made
// inside a very short critical section (a few microseconds), so no task waits
// on another and data is never read half-updated (for example, the X of one
// reading with the Y of the next).
#pragma once
#include <Arduino.h>

#include "config.h"

// Button state. Events are counters that only go up: TD detects an event
// when the number changes (it is not missed even if a packet is lost).
struct ButtonData {
  bool pressed = false;     // pressed right now
  bool holding = false;     // pressed longer than the "hold" threshold
  uint32_t presses = 0;     // every press (immediate)
  uint32_t clicks = 0;      // single click (decided once the double-click wait ends)
  uint32_t dclicks = 0;     // double click
  uint32_t holds = 0;       // every time the "hold" threshold is reached
};

struct SensorData {
  // IMU (gyroscope with bias already removed)
  float ax = 0, ay = 0, az = 0;     // accelerometer, in g
  float gx = 0, gy = 0, gz = 0;     // gyroscope, in °/s
  float lx = 0, ly = 0, lz = 0;     // linear acceleration (gravity removed), in g

  // Orientation (Madgwick fusion)
  float qw = 1, qx = 0, qy = 0, qz = 0;   // quaternion, with yaw re-centered
  float roll = 0, pitch = 0, yaw = 0;     // degrees

  // Motion events
  float energy = 0;
  bool still = false;
  bool shaking = false;
  uint32_t taps = 0;
  uint32_t shakes = 0;

  // Buttons: [0] = KEY1 (BtnA, front), [1] = KEY2 (BtnB, side)
  ButtonData btn[2];

  uint32_t samples = 0;         // IMU readings processed
  uint32_t yawZeroedMs = 0;     // when yaw was re-centered (to show it on screen)
  uint32_t lockChangedMs = 0;   // when the recalibration lock was toggled (for the screen)
  uint32_t lockDeniedMs = 0;    // when a recalibration was refused because of the lock
};

struct AudioData {
  float rms = 0;                  // RMS level, 0..1 (1 = full scale)
  float peak = 0;                 // peak, 0..1
  float db = -120;                // RMS level in dBFS (0 = maximum)
  float level = 0;                // overall level 0..1 (0 = calibrated room noise)
  bool calibrating = false;       // measuring room noise
  uint32_t calibratedMs = 0;      // when the last calibration finished
  float bands[AUDIO_BANDS] = {};  // frequency bands, 0..1
  uint32_t beats = 0;             // bass-beat counter
  uint32_t frames = 0;            // blocks processed (tells whether the mic is alive)
};

// System data (read once per second)
struct SystemData {
  bool  valid = false;            // at least one reading has been taken
  float batVolt = 0;              // battery voltage (V), smoothed
  int   batPct = 0;               // 0..100, estimated from a Li-ion discharge curve
  bool  charging = false;         // the charger is charging
  bool  usb = false;              // USB cable present (external power)
  float tempC = 0;                // internal chip temperature (°C)
};

struct NetStatus {
  bool     wifi = false;          // connected to the network
  uint32_t ip = 0;                // stick IP
  bool     td = false;            // TouchDesigner answered recently
  uint32_t tdIp = 0;              // TouchDesigner IP (0 = unknown)
  bool     manualTarget = false;  // TD IP was set manually in the portal
  float    sendHz = 0;            // bundles sent per second (measured)
  int8_t   rssi = 0;              // Wi-Fi signal in dBm
  uint32_t txErrors = 0;          // failed sends since boot (UDP out of memory, etc.)
  float    maxGapMs = 0;          // longest gap between two sends in the last second
};

class SharedState {
 public:
  void setSensors(const SensorData& d) { portENTER_CRITICAL(&mux_); sensors_ = d; portEXIT_CRITICAL(&mux_); }
  SensorData sensors()                 { portENTER_CRITICAL(&mux_); SensorData d = sensors_; portEXIT_CRITICAL(&mux_); return d; }

  void setAudio(const AudioData& a)    { portENTER_CRITICAL(&mux_); audio_ = a; portEXIT_CRITICAL(&mux_); }
  AudioData audio()                    { portENTER_CRITICAL(&mux_); AudioData a = audio_; portEXIT_CRITICAL(&mux_); return a; }

  void setNet(const NetStatus& n)      { portENTER_CRITICAL(&mux_); net_ = n; portEXIT_CRITICAL(&mux_); }
  NetStatus net()                      { portENTER_CRITICAL(&mux_); NetStatus n = net_; portEXIT_CRITICAL(&mux_); return n; }

  void setSystem(const SystemData& s)  { portENTER_CRITICAL(&mux_); sys_ = s; portEXIT_CRITICAL(&mux_); }
  SystemData system()                  { portENTER_CRITICAL(&mux_); SystemData s = sys_; portEXIT_CRITICAL(&mux_); return s; }

  // Requests from other tasks to the sensor/audio tasks (e.g. TD asks to re-center yaw)
  void requestYawZero()                { yawZeroReq_ = true; }
  bool takeYawZeroRequest()            { bool r = yawZeroReq_; yawZeroReq_ = false; return r; }
  void requestMicCalibrate()           { micCalReq_ = true; }
  bool takeMicCalibrateRequest()       { bool r = micCalReq_; micCalReq_ = false; return r; }

  // Recalibration lock (toggled by holding KEY1 + KEY2 together). While locked,
  // yaw re-centering and mic recalibration are refused, from the keys and from
  // TD. It lives in RAM only: a reboot unlocks (and recalibrates anyway).
  void setLocked(bool on)              { locked_ = on; }
  bool locked() const                  { return locked_; }

 private:
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  SensorData sensors_;
  AudioData audio_;
  NetStatus net_;
  SystemData sys_;
  volatile bool yawZeroReq_ = false;
  volatile bool micCalReq_ = false;
  volatile bool locked_ = false;
};

extern SharedState gState;
