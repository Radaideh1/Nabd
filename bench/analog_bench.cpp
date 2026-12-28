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

} // namespace

int main() {
  bool solved = true;
  const auto measure = [&](const char *name, const std::vector<Part> &parts, std::uint32_t nets) {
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
  return solved ? EXIT_SUCCESS : EXIT_FAILURE;
}
