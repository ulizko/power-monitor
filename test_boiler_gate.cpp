// Run: c++ -std=c++17 test_boiler_gate.cpp -o /tmp/tb && /tmp/tb
#include <cassert>
#include <cmath>
#include <cstdio>
#include "boiler_gate.h"

static BoilerGate fresh() { return {true, 0, false, {6500, 5500, 4800, 3500, 180000}}; }

static BoilerGate cut_gate() {
  BoilerGate g = fresh();
  boiler_gate_update(g, {true, 6600, 6500, 1500, 90}, 0);
  assert(!g.allowed);
  return g;
}

int main() {
  {  // grid_total_over_6500_cuts_immediately
    BoilerGate g = fresh();
    assert(!boiler_gate_update(g, {true, 6600, 6500, 1500, 90}, 0));
  }
  {  // grid_cuts_above_6500
    BoilerGate g = fresh();
    assert(boiler_gate_update(g, {true, 6500, 6400, 1500, 90}, 0));
    assert(!boiler_gate_update(g, {true, 6600, 6500, 1500, 90}, 0));
  }
  {  // grid_reenable_needs_3min
    BoilerGate g = cut_gate();
    assert(!boiler_gate_update(g, {true, 3600, 3600, 0, 90}, 0));
    assert(!boiler_gate_update(g, {true, 3600, 3600, 0, 90}, 179999));
    assert(boiler_gate_update(g, {true, 3600, 3600, 0, 90}, 180000));
  }
  {  // grid_dip_resets_timer
    BoilerGate g = cut_gate();
    boiler_gate_update(g, {true, 3600, 3600, 0, 90}, 0);
    assert(!boiler_gate_update(g, {true, 4100, 4100, 0, 90}, 100000));
    assert(!boiler_gate_update(g, {true, 3600, 3600, 0, 90}, 100010));
    assert(!boiler_gate_update(g, {true, 3600, 3600, 0, 90}, 280000));
    assert(boiler_gate_update(g, {true, 3600, 3600, 0, 90}, 280010));
  }
  {  // offgrid_between_thresholds_holds_off
    BoilerGate g = cut_gate();
    for (uint32_t t = 0; t <= 600000; t += 10000) assert(!boiler_gate_update(g, {false, 0, 2100, 0, 90}, t));
  }
  {  // between_thresholds_holds_off
    BoilerGate g = cut_gate();
    for (uint32_t t = 0; t <= 600000; t += 10000) assert(!boiler_gate_update(g, {true, 4500, 4500, 0, 90}, t));
  }
  {  // offgrid_total_over_5000_cuts
    BoilerGate g = fresh();
    assert(!boiler_gate_update(g, {false, 0, 5100, 1500, 90}, 0));
  }
  {  // offgrid_margin_cuts_above_4800
    BoilerGate g = fresh();
    assert(boiler_gate_update(g, {false, 0, 4800, 1500, 90}, 0));
    assert(!boiler_gate_update(g, {false, 0, 4900, 1500, 90}, 0));
  }
  {  // offgrid_soc_cut
    BoilerGate g = fresh();
    assert(!boiler_gate_update(g, {false, 0, 1600, 1500, 49}, 0));
  }
  {  // offgrid_reenable
    BoilerGate g = cut_gate();
    boiler_gate_update(g, {false, 0, 1900, 0, 50}, 0);
    assert(boiler_gate_update(g, {false, 0, 1900, 0, 50}, 180000));
    BoilerGate h = cut_gate();
    boiler_gate_update(h, {false, 0, 1900, 0, 49}, 0);
    assert(!boiler_gate_update(h, {false, 0, 1900, 0, 49}, 180000));
  }
  {  // nan_keeps_state
    BoilerGate on = fresh();
    assert(boiler_gate_update(on, {true, NAN, 9000, 1500, 90}, 0));
    assert(boiler_gate_update(on, {false, 0, 9000, 1500, NAN}, 0));
    BoilerGate off = cut_gate();
    boiler_gate_update(off, {true, 3600, 3600, 0, 90}, 0);
    assert(!boiler_gate_update(off, {true, 3600, 3600, 0, NAN}, 100000));
    assert(off.timing && off.ok_since == 0);
    assert(boiler_gate_update(off, {true, 3600, 3600, 0, 90}, 180000));
  }
  {  // millis_wrap
    BoilerGate g = cut_gate();
    boiler_gate_update(g, {true, 3600, 3600, 0, 90}, 0xFFFFFFF0u);
    assert(!boiler_gate_update(g, {true, 3600, 3600, 0, 90}, 0x0002BF0Fu));
    assert(boiler_gate_update(g, {true, 3600, 3600, 0, 90}, 0x0002BF10u));
  }
  {  // custom_limits
    BoilerGate g = fresh();
    g.lim = {5000, 4500, 3000, 2700, 60000};
    assert(!boiler_gate_update(g, {true, 3600, 3600, 0, 90}, 0));
    assert(!boiler_gate_update(g, {true, 3100, 3100, 0, 90}, 0));
    boiler_gate_update(g, {true, 2900, 2900, 0, 90}, 0);
    assert(!boiler_gate_update(g, {true, 2900, 2900, 0, 90}, 59999));
    assert(boiler_gate_update(g, {true, 2900, 2900, 0, 90}, 60000));
    assert(!boiler_gate_update(g, {false, 0, 1600, 0, 90}, 60000));
  }
  {  // boiler_load_counts_rated_power_while_plug_reports_zero
    assert(boiler_load_w(true, 0) == 1500);
    assert(boiler_load_w(true, NAN) == 1500);
    assert(boiler_load_w(true, 1543) == 1543);
    assert(boiler_load_w(false, 12) == 0);
    BoilerGate g = fresh();
    assert(boiler_gate_update(g, {false, 0, 1700, boiler_load_w(true, 0), 89}, 0));
  }
  puts("ok");
}
