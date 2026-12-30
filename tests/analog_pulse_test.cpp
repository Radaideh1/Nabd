// SPDX-License-Identifier: GPL-3.0-or-later
// Pulses from the pins of a board, and looking ahead.
#include "analog/solver.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <random>
#include <vector>

using namespace analog;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr std::uint32_t kOpen = Part::kOpen;
constexpr std::uint32_t kGpio4 = 25, kGpio34 = 3;

Part board(std::uint32_t pin, std::uint32_t net, Drive drive) {
  Part p{findPartType("esp32"), {1}, 0, std::vector<std::uint32_t>(30, kOpen), std::vector<Drive>(30)};
  p.nets[pin] = net;
  p.nets[13] = 0;
  p.drives[pin] = drive;
  return p;
}
Part part(const char *type, std::vector<std::uint32_t> nets, std::vector<double> values) { return {findPartType(type), std::move(values), 0, std::move(nets)}; }
double volts(const Simulator &s, std::uint32_t net) { return s.solution().voltages.at(net).value(); }

} // namespace

TEST_CASE("a pin of a board drives a load") {
  Simulator s;
  s.setCircuit({board(kGpio4, 1, {Drive::Kind::Volts, 3.3}), part("resistor", {1, 0}, {300})}, 2);
  CHECK_THAT(volts(s, 1), WithinRel(3.3 * 300 / 330, 1e-9));
  CHECK_FALSE(s.changesWithTime());
  s.setCircuit({board(kGpio4, 1, {Drive::Kind::PullUp}), part("resistor", {1, 0}, {45e3})}, 2);
  CHECK_THAT(volts(s, 1), WithinRel(1.65, 1e-9));
  s.setCircuit({board(kGpio34, 1, {}), part("resistor", {1, 0}, {1000})}, 2);
  CHECK_THAT(volts(s, 1), WithinAbs(0, 1e-12));
  // The supply pin, and that of USB behind its diode.
  s.setCircuit({board(29, 1, {}), part("resistor", {1, 0}, {33})}, 2);
  CHECK_THAT(volts(s, 1), WithinRel(3.3 * 33 / 33.1, 1e-9));
  s.setCircuit({board(14, 1, {}), part("resistor", {1, 0}, {470})}, 2);
  CHECK_THAT(volts(s, 1), WithinAbs(4.7, 0.05));
  CHECK(s.solution().faults.empty());
}

TEST_CASE("pulses have their share of each period, and few steps") {
  for (const double duty : {0.25, 0.5, 0.9, 1.0 / 3}) {
    Simulator s;
    s.setCircuit({board(kGpio4, 1, {Drive::Kind::Pulses, 3.3, 1000, duty}), part("resistor", {1, 0}, {1e6})}, 2);
    REQUIRE(s.changesWithTime());
    double high = 0;
    int steps = 0;
    for (double before = 0; s.step(0.1); before = s.time(), ++steps)
      if (volts(s, 1) > 1) high += s.time() - before;
    CHECK_THAT(high / s.time(), WithinAbs(duty, 2e-3));
    CHECK(steps <= 600);
  }
}

TEST_CASE("a filter makes a voltage of pulses") {
  // 10 kΩ and 1 µF: a ripple of about f * R * C = 10 ms / 1 ms.
  Simulator s;
  s.setCircuit({board(kGpio4, 1, {Drive::Kind::Pulses, 3.3, 1000, 0.25}), part("resistor", {1, 2}, {10e3}), part("capacitor", {2, 0}, {1e-6})}, 3);
  while (s.step(0.1)) {}
  double sum = 0, start = s.time(), low = 9, high = 0;
  for (double before = start; s.step(0.12); before = s.time()) {
    const double v = volts(s, 2);
    sum += v * (s.time() - before);
    low = std::min(low, v), high = std::max(high, v);
  }
  CHECK_THAT(sum / (s.time() - start), WithinRel(3.3 * 0.25, 0.01));
  // V * d * (1 - d) / (f * R * C)
  CHECK_THAT(high - low, WithinRel(3.3 * 0.25 * 0.75 / 10.03, 0.02));
}

TEST_CASE("a new share does not shift the pulses") {
  Simulator s;
  const auto circuit = [&](double duty) { return std::vector<Part>{board(kGpio4, 1, {Drive::Kind::Pulses, 3.3, 100, duty}), part("resistor", {1, 0}, {1e6})}; };
  s.setCircuit(circuit(0.5), 2);
  while (s.stepExactly(0.0320)) {}
  CHECK(volts(s, 1) > 3);
  s.setCircuit(circuit(0.1), 2);
  CHECK(volts(s, 1) < 1);
  while (s.stepExactly(0.0405)) {}
  CHECK(volts(s, 1) > 3);
}

TEST_CASE("steps can be undone, and give the same again") {
  Simulator s, straight;
  const std::vector<Part> parts{board(kGpio4, 1, {Drive::Kind::Pulses, 3.3, 500, 0.4}), part("resistor", {1, 2}, {1e3}), part("capacitor", {2, 0}, {1e-6}), part("lightdiode", {2, 3}, {2, 0.03}), part("resistor", {3, 0}, {220})};
  s.setCircuit(parts, 4);
  straight.setCircuit(parts, 4);
  for (int i = 0; i < 400; ++i) {
    s.remember();
    const double before = s.time();
    for (int k = 0; k < i % 4; ++k) s.step(1);
    s.goBack();
    REQUIRE(s.time() == before);
    s.step(1), straight.step(1);
    REQUIRE(s.time() == straight.time());
    REQUIRE(s.solution().voltages == straight.solution().voltages);
    REQUIRE(s.solution().parts[3].currents == straight.solution().parts[3].currents);
  }
}

TEST_CASE("a board tells when its pins have to stand too much") {
  const auto load = [](const Part &p, const Part &other) {
    const Solution s = solve(std::vector<Part>{p, other}, 2);
    return p.type->load(p, s.parts[0]);
  };
  const Part high = board(kGpio4, 1, {Drive::Kind::Volts, 3.3}), input = board(kGpio4, 1, {});
  CHECK(load(high, part("resistor", {1, 0}, {1000})) < 0.1);
  CHECK(load(high, part("resistor", {1, 0}, {1})) > 2); // a short circuit
  CHECK(load(input, part("vsource", {1, 0}, {3.3})) < 1);
  CHECK(load(input, part("vsource", {1, 0}, {5})) > 1);
  CHECK(load(input, part("vsource", {1, 0}, {-1})) > 1);
  CHECK(load(board(29, 1, {}), part("resistor", {1, 0}, {10})) < 1);
  CHECK(load(board(29, 1, {}), part("resistor", {1, 0}, {3})) > 1);
}

TEST_CASE("a circuit whose pins switch is solved like a new one") {
  // GPIO 4, 5, 18 and 19 of a board, with a transistor, an LED, a thermometer
  // that can also drive GPIO 19, and resistors between the pins.
  std::vector<double> gain;
  for (const Parameter &p : findPartType("npn")->parameters) gain.push_back(p.standard);
  std::vector<Part> parts{board(29, 1, {}), part("ds18b20", {1, 5, 0}, {}), part("resistor", {1, 5}, {4700}), part("resistor", {2, 6}, {220}), part("lightdiode", {6, 0}, {2, 0.03}),
                          part("resistor", {3, 7}, {1000}), part("npn", {7, 8, 0}, gain), part("resistor", {1, 8}, {330}), part("resistor", {4, 3}, {10e3})};
  constexpr std::uint32_t kPins[] = {25, 22, 21, 20};
  for (std::uint32_t i = 0; i < 4; ++i) parts[0].nets[kPins[i]] = 2 + i;
  Simulator switched;
  switched.setCircuit(parts, 9);
  std::mt19937 random(5);
  using Kind = Drive::Kind;
  constexpr Kind kKinds[] = {Kind::None, Kind::Volts, Kind::Volts, Kind::Volts, Kind::PullUp, Kind::PullDown};
  for (int i = 0; i < 400; ++i) {
    CAPTURE(i);
    const Kind kind = kKinds[random() % std::size(kKinds)];
    parts[0].drives[kPins[random() % 4]] = {kind, random() % 2 != 0 ? 3.3 : 0.0};
    parts[1].drives.assign(3, {});
    if (random() % 3 == 0) parts[1].drives[1] = {Kind::Volts, random() % 2 != 0 ? 1.0 : 0.0};
    if (i % 50 == 49) parts[3].values[0] = static_cast<double>(100 + random() % 1000); // the user turns a knob in between
    switched.setCircuit(parts, 9);
    const Solution expected = solve(parts, 9), &got = switched.solution();
    REQUIRE(expected.faults.empty());
    REQUIRE(got.faults.empty());
    for (std::size_t n = 0; n < 9; ++n) {
      CAPTURE(n);
      REQUIRE(got.voltages[n].has_value() == expected.voltages[n].has_value());
      if (expected.voltages[n]) REQUIRE(std::abs(*got.voltages[n] - *expected.voltages[n]) < 1e-6);
    }
    for (std::size_t p = 0; p < parts.size(); ++p) {
      REQUIRE(got.parts[p].currents.size() == expected.parts[p].currents.size());
      for (std::size_t pin = 0; pin < expected.parts[p].currents.size(); ++pin) REQUIRE(std::abs(got.parts[p].currents[pin] - expected.parts[p].currents[pin]) < 1e-8);
    }
  }
}

TEST_CASE("a charge stays while pins switch between circuits that were there before") {
  // GPIO 4 charges 1 µF over 10 kΩ. It is an output or an input by turns.
  std::vector<Part> parts{board(kGpio4, 1, {}), part("resistor", {1, 2}, {10e3}), part("capacitor", {2, 0}, {1e-6})};
  Simulator s;
  double expected = 0, time = 0;
  for (int i = 0; i < 40; ++i) {
    CAPTURE(i);
    const int what = i % 4; // HIGH, nothing, LOW, nothing
    parts[0].drives[kGpio4] = what % 2 != 0 ? Drive{} : Drive{Drive::Kind::Volts, what == 0 ? 3.3 : 0.0};
    s.setCircuit(parts, 3);
    CHECK_THAT(volts(s, 2), WithinAbs(expected, 1e-3));
    time += 3e-3;
    while (s.stepExactly(time)) {}
    if (what % 2 == 0) expected += ((what == 0 ? 3.3 : 0.0) - expected) * (1 - std::exp(-3e-3 / (10030 * 1e-6)));
    CHECK_THAT(volts(s, 2), WithinAbs(expected, 1e-3));
  }
}
