#pragma once
#include <cmath>
#include <cstdint>

struct BoilerIn { bool grid; float grid_w, load_w, boiler_w, soc; };
struct BoilerLimits { float grid_cut, grid_on, battery_cut, battery_on; uint32_t on_delay_ms; };
struct BoilerGate { bool allowed = true; uint32_t ok_since = 0; bool timing = false; BoilerLimits lim; };

constexpr float BOILER_HEATING_W = 50;
constexpr float BOILER_RATED_W = 1500;
inline float boiler_load_w(bool on, float measured) { return on ? std::fmax(measured, BOILER_RATED_W) : 0; }

inline bool boiler_gate_update(BoilerGate &g, const BoilerIn &in, uint32_t now_ms) {
  float net = in.grid ? in.grid_w - in.boiler_w : in.load_w - in.boiler_w;
  if (std::isnan(net) || std::isnan(in.soc)) return g.allowed;

  float total = net + BOILER_RATED_W;
  const BoilerLimits &l = g.lim;
  bool cut = in.grid ? total > l.grid_cut : (total > l.battery_cut || in.soc < 50);
  bool ok = in.grid ? total < l.grid_on : (total < l.battery_on && in.soc >= 50);

  if (cut) {
    g.allowed = false;
    g.timing = false;
  } else if (!g.allowed) {
    if (!ok) {
      g.timing = false;
    } else if (!g.timing) {
      g.timing = true;
      g.ok_since = now_ms;
    } else if (now_ms - g.ok_since >= l.on_delay_ms) {
      g.allowed = true;
      g.timing = false;
    }
  }
  return g.allowed;
}
