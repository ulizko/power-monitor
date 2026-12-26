#pragma once

struct TouchHold { int zone = 0; int samples = 0; };

constexpr int TOUCH_HOLD_SAMPLES = 20;

inline int touch_hold_update(TouchHold &h, int zone) {
  if (!zone) h = {};
  if (!zone || h.samples == TOUCH_HOLD_SAMPLES) return 0;
  if (zone != h.zone) h = {zone, 0};
  return ++h.samples == TOUCH_HOLD_SAMPLES ? zone : 0;
}
