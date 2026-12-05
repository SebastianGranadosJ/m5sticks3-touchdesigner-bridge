// Pulse: the minimal example visual bundled with the firmware. A circle that
// follows the tilt, grows with the sound and flashes on every beat.
//
// It plays only when no other visual is built in. To make your own, copy this
// file, rename the class and the name(), and draw whatever you like.
#include "visual.h"

class PulseVisual : public LockVisual {
 public:
  const char* name() const override { return "pulse"; }

  void begin(const VisualContext& ctx) override { glow_ = 0; }

  void draw(M5Canvas& c, const VisualContext& ctx) override {
    if (ctx.beat) glow_ = 1;                          // flash on every beat
    glow_ = glow_ > ctx.dt * 3 ? glow_ - ctx.dt * 3 : 0;

    int cx = ctx.width / 2 + int(ctx.tiltX * 80);     // follows the tilt
    int cy = ctx.height / 2 + int(ctx.tiltY * 60);
    int r = 20 + int(40 * ctx.a.level) + int(15 * glow_);

    c.fillScreen(TFT_BLACK);
    c.fillCircle(cx, cy, r, c.color565(255, 60 + int(150 * glow_), 120));
  }

 private:
  float glow_ = 0;
};

REGISTER_EXAMPLE_LOCK_VISUAL(PulseVisual);
