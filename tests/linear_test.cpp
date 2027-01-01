// SPDX-License-Identifier: GPL-3.0-or-later
// The equations of a circuit, solved with the whole matrix and along a plan.
#include "linear.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

using analog::LinearSystem;
using analog::SparsePlan;

namespace {

// Like a circuit: resistors between nodes near each other, some to ground, and
// voltage sources, which have an equation of their own with a 0 in the middle.
struct Equations {
  std::size_t size;
  std::vector<double> matrix, right;
};
Equations circuit(std::mt19937 &random, std::size_t nodes, std::size_t sources, double decades) {
  const std::size_t size = nodes + sources;
  Equations e{size, std::vector<double>(size * size), std::vector<double>(size)};
  std::uniform_real_distribution<double> power(-decades, 0), volts(-10, 10);
  const auto resistor = [&](std::size_t a, std::size_t b) { // b == nodes is ground
    const double siemens = std::pow(10, power(random));
    e.matrix[a * size + a] += siemens;
    if (b == nodes) return;
    e.matrix[b * size + b] += siemens, e.matrix[a * size + b] -= siemens, e.matrix[b * size + a] -= siemens;
  };
  for (std::size_t n = 0; n + 1 < nodes; ++n) resistor(n, n + 1);
  for (std::size_t n = 0; n < nodes; n += 3) resistor(n, nodes);
  for (std::size_t i = 0; i < nodes / 2; ++i)
    if (const std::size_t a = random() % nodes, b = random() % nodes; a != b) resistor(a, b);
  for (std::size_t s = 0; s < sources; ++s) { // from every fifth node to ground
    const std::size_t n = 5 * s, row = nodes + s;
    e.matrix[n * size + row] = e.matrix[row * size + n] = 1;
    e.right[row] = volts(random);
  }
  return e;
}

double difference(const std::vector<double> &a, const std::vector<double> &b) {
  double most = 0, largest = 1e-300;
  for (std::size_t i = 0; i < a.size(); ++i) most = std::max(most, std::abs(a[i] - b[i])), largest = std::max(largest, std::abs(b[i]));
  return most / largest;
}

} // namespace

TEST_CASE("equations along a plan have the same solution as with the whole matrix", "[linear]") {
  std::mt19937 random(4711);
  int planned = 0;
  for (int round = 0; round < 200; ++round) {
    const std::size_t nodes = 10 + random() % 60;
    Equations e = circuit(random, nodes, 1 + random() % (nodes / 5), 6);
    LinearSystem whole, quick;
    std::shared_ptr<const SparsePlan> plan;
    std::vector<double> x, y;
    // The same circuit again with other values goes along the same plan.
    for (int again = 0; again < 3; ++again) {
      CAPTURE(round, again, e.size);
      REQUIRE(whole.factor(e.matrix, e.size));
      REQUIRE(quick.factor(e.matrix, e.size, plan));
      const auto before = plan;
      REQUIRE(whole.solve(e.right, x));
      REQUIRE(quick.solve(e.right, y));
      CHECK(difference(y, x) < 1e-8);
      CHECK(quick.negative() == whole.negative());
      planned += quick.followsPlan();
      CHECK(before == plan);
      for (std::size_t n = 0; n < nodes; ++n) e.matrix[n * e.size + n] += std::pow(10, -static_cast<double>(random() % 9));
    }
  }
  CHECK(planned > 590); // of 600
}

TEST_CASE("a plan gives way when the matrix does not fit it", "[linear]") {
  std::mt19937 random(5);
  Equations e = circuit(random, 20, 2, 3);
  LinearSystem system, whole;
  std::shared_ptr<const SparsePlan> plan;
  std::vector<double> x, y;
  REQUIRE(system.factor(e.matrix, e.size, plan));
  const auto first = plan;
  // A number where there was none.
  REQUIRE(e.matrix[1 * e.size + 17] == 0);
  e.matrix[1 * e.size + 17] = 0.5;
  REQUIRE(system.factor(e.matrix, e.size, plan));
  CHECK(plan != first);
  REQUIRE((system.solve(e.right, x) && whole.factor(e.matrix, e.size) && whole.solve(e.right, y)));
  CHECK(difference(x, y) < 1e-10);

  // Pivots that become nearly nothing: the result has to be right all the same.
  Equations ring{12, std::vector<double>(144), std::vector<double>(12, 1)};
  const auto fill = [&ring](double diagonal) {
    for (std::size_t i = 0; i < 12; ++i) ring.matrix[i * 12 + i] = diagonal, ring.matrix[i * 12 + (i + 1) % 12] = i % 2 == 0 ? 1 : 0.5;
  };
  fill(10);
  plan.reset();
  REQUIRE((system.factor(ring.matrix, 12, plan) && system.solve(ring.right, x)));
  for (const double tiny : {1e-3, 1e-9, 1e-14}) {
    fill(tiny);
    CAPTURE(tiny);
    REQUIRE((system.factor(ring.matrix, 12, plan) && system.solve(ring.right, x)));
    REQUIRE((whole.factor(ring.matrix, 12) && whole.solve(ring.right, y)));
    CHECK(difference(x, y) < 1e-10);
    CHECK(system.negative() == whole.negative());
  }
}

TEST_CASE("equations without a single solution are refused along a plan as well", "[linear]") {
  std::mt19937 random(9);
  Equations e = circuit(random, 30, 2, 3);
  LinearSystem system;
  std::shared_ptr<const SparsePlan> plan;
  REQUIRE(system.factor(e.matrix, e.size, plan));
  for (std::size_t c = 0; c < e.size; ++c) e.matrix[7 * e.size + c] = 0; // nothing at a node
  CHECK_FALSE(system.factor(e.matrix, e.size, plan));
  e.matrix[7 * e.size + 7] = std::nan("");
  std::vector<double> x;
  CHECK_FALSE((system.factor(e.matrix, e.size, plan) && system.solve(e.right, x)));
}
