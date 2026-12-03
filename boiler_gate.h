#pragma once
#include <cmath>
#include <cstdint>

struct BoilerIn { bool grid; float grid_w, load_w, boiler_w, soc; };
struct BoilerGate { bool allowed = true; uint32_t ok_since = 0; bool timing = false; };

constexpr uint32_t BOILER_ON_DELAY_MS = 180000;
constexpr float BOILER_HEATING_W = 50;
constexpr float BOILER_RATED_W = 1500, GRID_CUT_W = 6500, GRID_ON_W = 5500, BATTERY_CUT_W = 4800, BATTERY_ON_W = 3500;
inline float boiler_load_w(bool on, float measured) { return on ? std::fmax(measured, BOILER_RATED_W) : 0; }

inline bool boiler_gate_update(BoilerGate &g, const BoilerIn &in, uint32_t now_ms) {
  float net = in.grid ? in.grid_w - in.boiler_w : in.load_w - in.boiler_w;
  if (std::isnan(net) || std::isnan(in.soc)) return g.allowed;

  float total = net + BOILER_RATED_W;
  bool cut = in.grid ? total > GRID_CUT_W : (total > BATTERY_CUT_W || in.soc < 50);
  bool ok = in.grid ? total < GRID_ON_W : (total < BATTERY_ON_W && in.soc >= 50);

  if (cut) {
    g.allowed = false;
    g.timing = false;
  } else if (!g.allowed) {
    if (!ok) {
      g.timing = false;
    } else if (!g.timing) {
      g.timing = true;
      g.ok_since = now_ms;
    } else if (now_ms - g.ok_since >= BOILER_ON_DELAY_MS) {
      g.allowed = true;
      g.timing = false;
    }
  }
  return g.allowed;
}
