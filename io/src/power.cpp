// SPDX-License-Identifier: GPL-3.0-or-later
#include "io/power.h"

#include <algorithm>
#include <cmath>

namespace io {

void PowerMeter::observe(const Circuit &circuit, const analog::Simulator &analog, const Boards &boards, double seconds) {
  if (analog.time() < last_) restart();
  last_ = analog.time();
  const std::vector<analog::Part> &parts = analog.parts();
  const analog::Solution &solution = analog.solution();
  seconds_ += seconds;
  for (std::size_t p = 0; p < circuit.analogItems.size() && p < parts.size() && p < solution.parts.size(); ++p) {
    const std::string_view type = parts[p].type->id;
    if (type == "ground" || type == "voltmeter") continue;
    const std::vector<double> &currents = solution.parts[p].currents;
    Sum &sum = sums_[circuit.analogItems[p]];
    sum.type = type;
    double now = 0;
    if (findBoard(type)) {
      now = boards.current(circuit.analogItems[p]);
    } else if (type == "lipo") {
      now = currents.empty() ? 0 : -currents[0];
      sum.capacity = parts[p].values[0];
      sum.level = parts[p].type->reading(parts[p], solution.parts[p]).value_or(0);
    } else {
      // What goes through it: the most that goes into one of its pins.
      for (const double into : currents) now = std::max(now, into);
    }
    sum.charge += now * seconds;
  }
}

std::vector<PowerMeter::Use> PowerMeter::uses() const {
  std::vector<Use> uses;
  if (seconds_ <= 0) return uses;
  for (const auto &[item, sum] : sums_)
    if (sum.type != "lipo" && sum.charge / seconds_ > 1e-6) uses.push_back({item, sum.type, sum.charge / seconds_});
  std::stable_sort(uses.begin(), uses.end(), [](const Use &a, const Use &b) { return a.amperes > b.amperes; });
  return uses;
}

std::vector<PowerMeter::Battery> PowerMeter::batteries() const {
  std::vector<Battery> batteries;
  if (seconds_ <= 0) return batteries;
  for (const auto &[item, sum] : sums_) {
    if (sum.type != "lipo") continue;
    Battery b{item, sum.charge / seconds_, sum.capacity, sum.level, 0, 0};
    if (b.amperes > 1e-7) b.hoursFull = b.capacity / b.amperes, b.hoursLeft = b.hoursFull * b.charge / 100;
    batteries.push_back(b);
  }
  return batteries;
}

} // namespace io
