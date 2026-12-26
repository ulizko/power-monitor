// Run: c++ -std=c++17 test_touch_hold.cpp -o /tmp/th && /tmp/th
#include <cassert>
#include <cstdio>
#include "touch_hold.h"

static int feed(TouchHold &h, int zone, int n) {
  int fired = 0;
  for (int i = 0; i < n; i++) fired += touch_hold_update(h, zone) != 0;
  return fired;
}

int main() {
  {  // fires_on_20th
    TouchHold h;
    assert(feed(h, 1, 19) == 0);
    assert(touch_hold_update(h, 1) == 1);
  }
  {  // fires_once_per_hold
    TouchHold h;
    assert(feed(h, 2, 200) == 1);
  }
  {  // rearms_after_release
    TouchHold h;
    feed(h, 1, 20);
    touch_hold_update(h, 0);
    assert(feed(h, 1, 20) == 1);
  }
  {  // gap_restarts
    TouchHold h;
    feed(h, 1, 19);
    touch_hold_update(h, 0);
    assert(feed(h, 1, 19) == 0);
  }
  {  // zone_change_restarts
    TouchHold h;
    feed(h, 1, 19);
    assert(feed(h, 2, 19) == 0);
    assert(touch_hold_update(h, 2) == 2);
  }
  {  // slide_after_action_does_nothing
    TouchHold h;
    assert(feed(h, 2, 20) == 1);
    assert(feed(h, 1, 200) == 0);
    touch_hold_update(h, 0);
    assert(feed(h, 1, 20) == 1);
  }
  {  // stall_does_not_count: the loop stall yields one stale sample, then release
    TouchHold h;
    assert(feed(h, 1, 5) == 0);
    assert(feed(h, 0, 20) == 0);
  }
  puts("ok");
}
