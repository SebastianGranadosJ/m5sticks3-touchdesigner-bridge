// Lock visuals: what the stick's screen shows while recalibration is locked
// (hold KEY1 + KEY2 for 1 s). Meant for shows: the status screen disappears
// and the stick becomes part of the look.
//
// To make your own visual, subclass LockVisual and add one line to its .cpp:
//     REGISTER_LOCK_VISUAL(MyVisual);
// See visuals/README.md for a step-by-step guide.
#pragma once
#include <M5Unified.h>

#include "../state.h"

// Everything a visual may need, prepared fresh for every frame.
struct VisualContext {
  // Raw shared data (same structs the rest of the firmware uses)
  SensorData s;          // orientation, IMU, buttons, motion
  AudioData a;           // microphone: level, bands, beat counter...
  SystemData sys;        // battery, USB, temperature

  // Time
  uint32_t nowMs = 0;    // millis()
  float dt = 0;          // seconds since the previous frame
  float t = 0;           // seconds since this visual started

  // One-frame events: true only on the frame they happen
  bool tap = false;      // short knock on the stick
  bool shake = false;    // shake gesture
  bool beat = false;     // bass beat from the microphone
  bool clickA = false;   // KEY1 click
  bool clickB = false;   // KEY2 click

  // Motion in screen terms (the screen is landscape, 240 x 135)
  float tiltX = 0;       // radians; + = screen's right side went down, since the visual started
  float tiltY = 0;       // radians; + = screen's bottom side went down, since the visual started
  float turnX = 0;       // °/s from the gyroscope: how fast tiltX is changing right now (same sign)
  float turnY = 0;       // °/s from the gyroscope: how fast tiltY is changing right now (same sign)

  // Screen size in pixels
  int width = 0;
  int height = 0;
};

class LockVisual {
 public:
  virtual ~LockVisual() = default;

  // Short name, printed on the serial log when the visual starts.
  virtual const char* name() const = 0;

  // Called every time the visual starts (each time the stick gets locked).
  // Reset your animation state here.
  virtual void begin(const VisualContext& ctx) {}

  // Draw one frame into the canvas (an off-screen image; the firmware copies
  // it to the screen afterwards). Draw the whole screen every frame. Called
  // VISUAL_HZ times per second on core 0; keep it under ~20 ms.
  virtual void draw(M5Canvas& canvas, const VisualContext& ctx) = 0;
};

// ---- Registration ----
// Adds a visual to the list the firmware picks from (visuals.cpp). Use the
// macros below instead of calling it directly.
void registerLockVisual(LockVisual* visual, bool example);

struct LockVisualRegistrar {
  LockVisualRegistrar(LockVisual* visual, bool example) { registerLockVisual(visual, example); }
};

// Put one of these in your visual's .cpp file (not in a header). It creates
// the visual and registers it before setup() runs.
#define REGISTER_LOCK_VISUAL(Class)          \
  static Class lockVisualInstance_##Class;   \
  static LockVisualRegistrar lockVisualRegistrar_##Class(&lockVisualInstance_##Class, false)

// Same, for the example bundled with the firmware: any other visual wins over it.
#define REGISTER_EXAMPLE_LOCK_VISUAL(Class)  \
  static Class lockVisualInstance_##Class;   \
  static LockVisualRegistrar lockVisualRegistrar_##Class(&lockVisualInstance_##Class, true)
