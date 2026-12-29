// SPDX-License-Identifier: GPL-3.0-or-later
// Measures how long the analog engine needs for one solution.
#include "analog/solver.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace analog;

namespace {

std::vector<Part> ladder(std::uint32_t nodes) {
  std::vector<Part> parts{{findPartType("ground"), {}, 0, {0}}, {findPartType("vsource"), {10}, 0, {1, 0}}};
  for (std::uint32_t n = 1; n < nodes; ++n) {
    parts.push_back({findPartType("resistor"), {1000}, 0, {n, n + 1}});
    parts.push_back({findPartType("resistor"), {2000}, 0, {n + 1, 0}});
  }
  return parts;
}

// A square net of resistors: every node has up to four neighbours.
std::vector<Part> grid(std::uint32_t side) {
  std::vector<Part> parts{{findPartType("ground"), {}, 0, {0}}, {findPartType("vsource"), {10}, 0, {side * side - 1, 0}}};
  for (std::uint32_t y = 0; y < side; ++y)
    for (std::uint32_t x = 0; x < side; ++x) {
      const std::uint32_t n = y * side + x;
      if (x + 1 < side) parts.push_back({findPartType("resistor"), {1000}, 0, {n, n + 1}});
      if (y + 1 < side) parts.push_back({findPartType("resistor"), {1000}, 0, {n, n + side}});
    }
  return parts;
}

// A line of low-pass filters behind a square wave.
std::vector<Part> filters(std::uint32_t stages) {
  std::vector<Part> parts{{findPartType("ground"), {}, 0, {0}}, {findPartType("square"), {5, 0, 1000}, 0, {1, 0}}};
  for (std::uint32_t n = 1; n <= stages; ++n) {
    parts.push_back({findPartType("resistor"), {1000}, 0, {n, n + 1}});
    parts.push_back({findPartType("capacitor"), {1e-7}, 0, {n + 1, 0}});
  }
  return parts;
}

// Bridge rectifiers side by side at one source, so that they are one area.
std::vector<Part> rectifiers(std::uint32_t count) {
  std::vector<Part> parts{{findPartType("ground"), {}, 0, {0}}, {findPartType("sine"), {10, 1000, 0}, 0, {1, 2}}};
  for (std::uint32_t n = 3; n < 3 + count; ++n) {
    parts.push_back({findPartType("bridge"), {0.7}, 0, {1, 2, n, 0}});
    parts.push_back({findPartType("capacitor"), {1e-5}, 0, {n, 0}});
    parts.push_back({findPartType("resistor"), {1000}, 0, {n, 0}});
  }
  return parts;
}

// Inverters in a row behind a square wave, two transistors each.
std::vector<Part> inverters(std::uint32_t count) {
  std::vector<Part> parts{{findPartType("ground"), {}, 0, {0}}, {findPartType("vsource"), {5}, 0, {1, 0}}, {findPartType("square"), {5, 0, 1000}, 0, {2, 0}}};
  for (std::uint32_t n = 2; n < 2 + count; ++n) {
    parts.push_back({findPartType("pmos"), {-2, 0.1, 1}, 0, {n, n + 1, 1}});
    parts.push_back({findPartType("nmos"), {2, 0.1, 1}, 0, {n, n + 1, 0}});
  }
  return parts;
}

// Amplifiers with one bipolar transistor at one source.
std::vector<Part> amplifiers(std::uint32_t count) {
  std::vector<Part> parts{{findPartType("ground"), {}, 0, {0}}, {findPartType("vsource"), {12}, 0, {1, 0}}, {findPartType("sine"), {0.1, 1000, 0}, 0, {2, 0}}};
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t base = 3 + 3 * i, collector = base + 1, emitter = base + 2;
    parts.push_back({findPartType("capacitor"), {2.2e-7}, 0, {2, base}});
    parts.push_back({findPartType("resistor"), {47000}, 0, {1, base}});
    parts.push_back({findPartType("resistor"), {10000}, 0, {base, 0}});
    parts.push_back({findPartType("resistor"), {4700}, 0, {1, collector}});
    parts.push_back({findPartType("resistor"), {1000}, 0, {emitter, 0}});
    parts.push_back({findPartType("npn"), {100, 1}, 0, {base, collector, emitter}});
  }
  return parts;
}

// Op-amps that amplify a sine 10 times each.
std::vector<Part> opamps(std::uint32_t count) {
  std::vector<Part> parts{{findPartType("ground"), {}, 0, {0}}, {findPartType("vsource"), {12}, 0, {1, 0}}, {findPartType("vsource"), {12}, 0, {0, 2}}, {findPartType("sine"), {0.1, 1000, 0}, 0, {3, 0}}};
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t minus = 4 + 2 * i, out = minus + 1;
    parts.push_back({findPartType("opamp"), {}, 0, {3, minus, out, 1, 2}});
    parts.push_back({findPartType("resistor"), {9000}, 0, {out, minus}});
    parts.push_back({findPartType("resistor"), {1000}, 0, {minus, 0}});
  }
  return parts;
}

} // namespace

// Without arguments all circuits; `analog_bench 2 4` measures the third of four shares of them.
int main(int argc, char **argv) {
  const unsigned long share = argc > 2 ? std::strtoul(argv[1], nullptr, 10) : 0, shares = argc > 2 ? std::max(1ul, std::strtoul(argv[2], nullptr, 10)) : 1;
  unsigned long number = 0;
  bool solved = true;
  const auto measure = [&](const char *name, const std::vector<Part> &parts, std::uint32_t nets) {
    if (number++ % shares != share) return;
    double best = 1e9;
    for (int i = 0; i < 5; ++i) {
      const auto start = std::chrono::steady_clock::now();
      const Solution s = solve(parts, nets);
      best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
      solved = solved && s.faults.empty() && s.voltages.back();
    }
    std::printf("%-28s %8.3f ms\n", name, best);
  };
  measure("ladder of 10 nodes", ladder(10), 11);
  measure("ladder of 100 nodes", ladder(100), 101);
  measure("grid of 10 x 10 nodes", grid(10), 100);
  measure("grid of 20 x 20 nodes", grid(20), 400);
  const auto follow = [&](const char *name, const std::vector<Part> &parts, std::uint32_t nets) {
    if (number++ % shares != share) return;
    double best = 1e9;
    int steps = 0;
    for (int i = 0; i < 3; ++i) {
      Simulator simulator;
      simulator.setLongestStep(1);
      simulator.setCircuit(parts, nets);
      const auto start = std::chrono::steady_clock::now();
      for (steps = 0; simulator.step(0.02);) ++steps; // 20 periods
      best = std::min(best, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count());
      solved = solved && simulator.solution().faults.empty() && simulator.time() > 0.0199; // it got to the end
    }
    std::printf("%-28s %8.2f us per step, %d steps\n", name, best / steps, steps);
  };
  follow("1 low-pass filter", filters(1), 3);
  follow("10 low-pass filters", filters(10), 12);
  follow("50 low-pass filters", filters(50), 52);
  follow("1 bridge rectifier", rectifiers(1), 4);
  follow("10 bridge rectifiers", rectifiers(10), 13);
  follow("1 transistor amplifier", amplifiers(1), 6);
  follow("10 transistor amplifiers", amplifiers(10), 33);
  follow("10 CMOS inverters", inverters(10), 13);
  follow("1 op-amp", opamps(1), 6);
  follow("10 op-amps", opamps(10), 24);
  return solved ? EXIT_SUCCESS : EXIT_FAILURE;
}
