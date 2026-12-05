// Runs the selected lock visual. The display task calls these; visuals
// themselves only implement LockVisual (visual.h).
#pragma once
#include "visual.h"

bool lockVisualAvailable();               // a visual is selected in visuals.cpp
void lockVisualStart(M5Canvas& canvas);   // the stick was just locked: start the visual
void lockVisualFrame(M5Canvas& canvas);   // draw one frame
