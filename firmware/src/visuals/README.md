# Lock visuals

While recalibration is locked (hold **KEY1 + KEY2** for 1 s), the stick's screen stops showing the status page and plays a **lock visual** instead. It's meant for shows: nobody recalibrates by accident, and the stick the artist carries becomes part of the look.

The firmware ships with one minimal example, **`PulseVisual`** (`pulse_visual.cpp`): a circle that follows the tilt, grows with the sound and flashes on every beat. It plays only when no other visual is built in. For a complete, show-ready visual, see the eye in [m5sticks3-eye](https://github.com/SebastianGranadosJ/m5sticks3-eye).

## How it works

```
display task (core 0, 30 fps while locked)
   └─ visuals.cpp: builds a VisualContext every frame
         └─ your LockVisual::draw(canvas, ctx)
```

- `visual.h`: the `LockVisual` interface, the `VisualContext` struct and the `REGISTER_LOCK_VISUAL` macro.
- `visuals.cpp`: the registry (which visual plays) and the code that fills the context.
- `pulse_visual.cpp`: the bundled example.

The visual starts 2 s after locking (after the "Recalibration LOCKED" message), and `begin()` runs every time it starts. The neutral pose for `tiltX`/`tiltY` is the stick's pose at that moment, so it works the same whether the stick lies on a table or hangs from the artist's chest.

## Make your own

**1. Write the class** in one `.cpp` file and register it with one line at the end. For example `firmware/src/visuals/spot_visual.cpp`:

```cpp
#include "visual.h"

class SpotVisual : public LockVisual {
 public:
  const char* name() const override { return "spot"; }

  void draw(M5Canvas& c, const VisualContext& ctx) override {
    int cx = ctx.width / 2 + int(ctx.tiltX * 80);     // follows the tilt
    int cy = ctx.height / 2 + int(ctx.tiltY * 60);
    c.fillScreen(TFT_BLACK);
    c.fillCircle(cx, cy, 20 + int(40 * ctx.a.level), TFT_CYAN);
  }
};

REGISTER_LOCK_VISUAL(SpotVisual);
```

**2. Build and flash:** `pio run -t upload`. Lock the stick and your visual plays. Nothing else to edit: the macro adds it to the list.

**Which visual plays.** Your visual wins over the bundled example. If several are built in, the first one registered plays; to choose by name, add a build flag in `platformio.ini`: `-DLOCK_VISUAL=\"spot\"` (`\"none\"` keeps the normal status screen while locked).

### In your own project

A visual doesn't have to live in this repo. A project can include this repo as a git submodule and build the firmware together with its own visuals, so the bridge stays untouched and updates with one command. [m5sticks3-eye](https://github.com/SebastianGranadosJ/m5sticks3-eye) does exactly that: copy its `platformio.ini` as a starting point.

## What a visual gets (`VisualContext`)

| Field | What it is |
|---|---|
| `s`, `a`, `sys` | The full sensor, audio and system data (`SensorData`, `AudioData`, `SystemData` in `state.h`) |
| `nowMs`, `dt`, `t` | `millis()`, seconds since the last frame, seconds since the visual started |
| `tap`, `shake`, `beat`, `clickA`, `clickB` | `true` only on the frame the event happens |
| `tiltX`, `tiltY` | Tilt since the visual started, in radians, in screen terms (+X = right side down, +Y = bottom side down). Drift-free and works in any pose |
| `turnX`, `turnY` | How fast `tiltX`/`tiltY` are changing right now, in °/s, straight from the gyroscope (same signs as the tilt). Instant, good for quick reactions |
| `width`, `height` | Screen size: 240 × 135 (landscape) |

Some useful raw fields: `ctx.a.level` (0..1 sound level), `ctx.a.bands[0..15]` (frequency bands), `ctx.s.energy` (how much the stick moves), `ctx.s.still`, `ctx.s.shaking`, `ctx.sys.batPct`.

## Rules of thumb

- **Draw the whole screen every frame.** The canvas keeps the last frame, so start with `fillScreen` (or cover everything).
- **Stay under ~20 ms per frame.** The visual runs at 30 fps on core 0, sharing it with Wi-Fi at the lowest priority, so it never delays the data sent to TouchDesigner. A slow visual just drops frames. The serial log prints the slowest frame every 30 s (`[disp] slowest redraw: ... (lock visual)`).
- **No `delay()`, no I2C, no Wi-Fi** inside a visual. Everything you need is in the context.
- **Randomness:** `esp_random()`. For things that must not flicker (textures, layouts), generate them once in `begin()`.
- **Colors:** the canvas is RGB565; use `c.color565(r, g, b)` or the `TFT_*` constants.
- **Drawing:** the canvas is an M5GFX sprite: `fillRect`, `fillCircle`, `fillEllipse`, `fillTriangle`, `drawLine`, `drawString`, `drawPixel`...

## Testing without pressing buttons

Two developer commands over the USB cable (serial, 115200):

- `l` toggles the lock, so your visual starts or stops.
- `s` takes a screenshot. `tools/stick_screenshot.py` handles it and saves a PNG:

```
~/.platformio/penv/Scripts/python tools/stick_screenshot.py COM4 shot.png --lock
~/.platformio/penv/Scripts/python tools/stick_screenshot.py COM4 anim.png --count 6 --interval 0.2
```

(`--lock` toggles the lock first; run it again with `--lock` to unlock.)

## If the tilt feels mirrored

`tiltX`/`tiltY` and `turnX`/`turnY` depend on how the screen sits on the stick. They are set by `SCREEN_RIGHT` and `SCREEN_DOWN` at the top of `visuals.cpp`. If tilting the right side down moves things left, flip the sign of both vectors. To change how a visual maps the tilt (for example, which way an eye looks), change it in the visual itself.
