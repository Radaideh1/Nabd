// SPDX-License-Identifier: GPL-3.0-or-later
// How long digital outputs with analog loads take. Results in docs/performance.md.
#include "core/components.h"
#include "io/bridge.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace {

// Clocks with an LED and a resistor each.
io::Circuit lights(std::uint32_t count) {
  io::Circuit c;
  c.digitalNets = count;
  c.netCount = 2 * count + 1;
  const std::uint32_t ground = 2 * count;
  c.analogParts.push_back({analog::findPartType("ground"), {}, 0, {ground}});
  const analog::PartType *led = analog::findPartType("lightdiode");
  std::vector<double> values;
  for (const analog::Parameter &p : led->parameters) values.push_back(p.standard);
  for (std::uint32_t i = 0; i < count; ++i) {
    c.parts.push_back({i + 1, "clock", {.halfPeriod = 500}, {i}});
    c.analogParts.push_back({analog::findPartType("resistor"), {330}, 0, {i, count + i}});
    c.analogParts.push_back({led, values, 0, {count + i, ground}});
  }
  c.analogItems.resize(c.analogParts.size());
  return c;
}

} // namespace

int main() {
  core::Registry registry;
  core::registerComponents(registry);
  bool solved = true;
  for (const std::uint32_t count : {1u, 10u, 30u}) {
    const io::Circuit circuit = lights(count);
    double best = 1e9;
    constexpr int kEdges = 100;
    for (int i = 0; i < 3; ++i) {
      core::Simulator digital(io::buildNetlist(circuit, registry));
      io::Bridge bridge(circuit, registry);
      analog::Simulator analog;
      std::vector<analog::Part> parts = circuit.analogParts;
      for (const analog::Part &p : bridge.parts(digital)) parts.push_back(p);
      analog.setCircuit(std::move(parts), circuit.netCount);
      bridge.restart(digital, analog);
      bridge.takeVoltages(digital, analog);
      const auto start = std::chrono::steady_clock::now();
      bridge.run(digital, analog, 0.5 * kEdges, {});
      best = std::min(best, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count());
      solved = solved && analog.solution().faults.empty();
    }
    std::printf("%2u outputs with an LED %8.1f us per change of all\n", count, best / kEdges);
  }
  return solved ? EXIT_SUCCESS : EXIT_FAILURE;
}
