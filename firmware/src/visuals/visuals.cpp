#include "visuals.h"

#include <math.h>
#include <string.h>

// =====================================================================
// Registry. Visuals add themselves with REGISTER_LOCK_VISUAL (visual.h), so
// this file never names them: a visual can live in this folder or in another
// project that builds this firmware (see visuals/README.md).
static constexpr int MAX_VISUALS = 8;
static LockVisual* gVisuals[MAX_VISUALS];   // zero-initialized before any registrar runs
static bool gIsExample[MAX_VISUALS];
static int gCount = 0;

void registerLockVisual(LockVisual* v, bool example) {
  if (gCount < MAX_VISUALS) {
    gVisuals[gCount] = v;
    gIsExample[gCount] = example;
    gCount++;
  }
}

// Which visual plays:
//  - build flag -DLOCK_VISUAL=\"name\" picks one by name ("none" = no visual);
//  - otherwise the first registered visual that is not an example;
//  - otherwise the bundled example.
static LockVisual* pick() {
#ifdef LOCK_VISUAL
  for (int i = 0; i < gCount; i++)
    if (strcmp(gVisuals[i]->name(), LOCK_VISUAL) == 0) return gVisuals[i];
  return nullptr;
#else
  for (int i = 0; i < gCount; i++)
    if (!gIsExample[i]) return gVisuals[i];
  return gCount > 0 ? gVisuals[0] : nullptr;
#endif
}

static LockVisual* current() {
  static LockVisual* chosen = pick();   // decided once, after all registrars ran
  return chosen;
}
// =====================================================================

// Screen axes in the stick frame (stick: +X right, +Y nose, +Z out of the
// screen). The screen runs in landscape; RIGHT x DOWN must equal -Z.
// If tilting feels mirrored on your stick, flip the sign of both vectors.
static const float SCREEN_RIGHT[3] = {0, 1, 0};
static const float SCREEN_DOWN[3]  = {1, 0, 0};

bool lockVisualAvailable() { return current() != nullptr; }

// ---- small vector helpers ----
static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross3(const float a[3], const float b[3], float out[3]) {
  out[0] = a[1] * b[2] - a[2] * b[1];
  out[1] = a[2] * b[0] - a[0] * b[2];
  out[2] = a[0] * b[1] - a[1] * b[0];
}
static bool normalize3(float v[3]) {
  float n = sqrtf(dot3(v, v));
  if (n < 1e-4f) return false;
  v[0] /= n; v[1] /= n; v[2] /= n;
  return true;
}

// "Up" in the stick frame: the accelerometer minus linear acceleration is the
// reaction to gravity, so it points away from the floor.
static void upVector(const SensorData& s, float up[3]) {
  up[0] = s.ax - s.lx;
  up[1] = s.ay - s.ly;
  up[2] = s.az - s.lz;
  if (!normalize3(up)) { up[0] = 0; up[1] = 0; up[2] = 1; }
}

// ---- runner state ----
static uint32_t startMs = 0, lastMs = 0;
static float up0[3];               // "up" when the visual started (the neutral pose)
static float rightPerp[3], downPerp[3];   // screen axes projected perpendicular to up0
static uint32_t lastTaps, lastShakes, lastBeats, lastClickA, lastClickB;

static void fillContext(VisualContext& ctx, M5Canvas& canvas, uint32_t now) {
  ctx.s = gState.sensors();
  ctx.a = gState.audio();
  ctx.sys = gState.system();
  ctx.nowMs = now;
  ctx.dt = lastMs ? (now - lastMs) / 1000.0f : 0.0f;
  ctx.t = (now - startMs) / 1000.0f;
  ctx.width = canvas.width();
  ctx.height = canvas.height();

  ctx.tap = ctx.s.taps != lastTaps;
  ctx.shake = ctx.s.shakes != lastShakes;
  ctx.beat = ctx.a.beats != lastBeats;
  ctx.clickA = ctx.s.btn[0].clicks != lastClickA;
  ctx.clickB = ctx.s.btn[1].clicks != lastClickB;
  lastTaps = ctx.s.taps;
  lastShakes = ctx.s.shakes;
  lastBeats = ctx.a.beats;
  lastClickA = ctx.s.btn[0].clicks;
  lastClickB = ctx.s.btn[1].clicks;

  // Tilt: how "up" moved since the start, measured along the screen axes.
  // Works in any pose (lying flat, worn on the chest...) and does not drift.
  float up[3];
  upVector(ctx.s, up);
  float d[3] = {up[0] - up0[0], up[1] - up0[1], up[2] - up0[2]};
  ctx.tiltX = -dot3(d, rightPerp);
  ctx.tiltY = -dot3(d, downPerp);

  // Turning (°/s) from the gyroscope, along the same axes as the tilt: in the
  // stick frame "up" turns as du/dt = u x w, so the rate of tiltX is
  // w . (up x rightPerp). It reacts instantly, while the tilt is smoothed,
  // and keeps the same sign as the tilt in any pose.
  float g[3] = {ctx.s.gx, ctx.s.gy, ctx.s.gz};
  float axX[3], axY[3];
  cross3(up, rightPerp, axX);
  cross3(up, downPerp, axY);
  ctx.turnX = dot3(g, axX);
  ctx.turnY = dot3(g, axY);
}

void lockVisualStart(M5Canvas& canvas) {
  LockVisual* v = current();
  if (!v) return;
  uint32_t now = millis();
  startMs = now;
  lastMs = 0;

  SensorData s = gState.sensors();
  AudioData a = gState.audio();
  lastTaps = s.taps; lastShakes = s.shakes; lastBeats = a.beats;
  lastClickA = s.btn[0].clicks; lastClickB = s.btn[1].clicks;

  // Neutral pose and the screen axes perpendicular to it
  upVector(s, up0);
  float k = dot3(SCREEN_RIGHT, up0);
  for (int i = 0; i < 3; i++) rightPerp[i] = SCREEN_RIGHT[i] - k * up0[i];
  if (!normalize3(rightPerp)) {          // screen's right axis is vertical
    cross3(SCREEN_DOWN, up0, rightPerp);
    normalize3(rightPerp);
  }
  cross3(rightPerp, up0, downPerp);      // perpendicular to both, oriented like SCREEN_DOWN

  Serial.printf("[vis] lock visual: %s\n", v->name());
  VisualContext ctx;
  fillContext(ctx, canvas, now);
  v->begin(ctx);
}

void lockVisualFrame(M5Canvas& canvas) {
  LockVisual* v = current();
  if (!v) return;
  uint32_t now = millis();
  VisualContext ctx;
  fillContext(ctx, canvas, now);
  lastMs = now;
  v->draw(canvas, ctx);
}
