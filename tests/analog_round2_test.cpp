// SPDX-License-Identifier: GPL-3.0-or-later
// JFETs, the transformer, the 555 timer and the frequency response, against the
// equations of the text books.
#include "analog/solver.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>
#include <limits>
#include <numbers>
#include <vector>

using namespace analog;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

// Net 0 is ground.
struct Bench {
  std::vector<Part> parts;
  std::uint32_t nets = 0;
  Simulator sim;

  Bench() { add("ground", {0}); }
  std::size_t add(const char *type, std::vector<std::uint32_t> pins, std::vector<double> values = {}, double setting = 0) {
    for (const std::uint32_t net : pins)
      if (net != Part::kOpen) nets = std::max(nets, net + 1);
    const PartType *found = findPartType(type);
    REQUIRE(found);
    if (values.empty())
      for (const Parameter &p : found->parameters) values.push_back(p.standard);
    parts.push_back({found, std::move(values), setting, std::move(pins)});
    return parts.size() - 1;
  }
  void start(double longest = 1) {
    sim.setLongestStep(longest);
    sim.setCircuit(parts, nets);
    for (const auto &f : sim.solution().faults) UNSCOPED_INFO("fault " << int(f.kind) << " parts " << f.parts.size() << " at " << sim.time());
    REQUIRE(sim.solution().faults.empty());
  }
  double volts(std::uint32_t net) const { return sim.solution().voltages.at(net).value_or(kNaN); }
  double amps(std::size_t part, std::size_t pin = 0) const {
    const auto &currents = sim.solution().parts.at(part).currents;
    return currents.empty() ? kNaN : currents[pin];
  }
  void run(double until, const std::function<void(double)> &check = {}) {
    int steps = 0;
    while (sim.step(until)) {
      REQUIRE(++steps < 2'000'000);
      if (check) check(sim.time());
    }
    for (const auto &f : sim.solution().faults) UNSCOPED_INFO("fault " << int(f.kind) << " parts " << f.parts.size() << " at " << sim.time());
    REQUIRE(sim.solution().faults.empty());
  }
  // The times at which the net goes above this voltage, and below it.
  struct Edges {
    std::vector<double> up, down;
  };
  Edges edges(std::uint32_t net, double level, double until) {
    Edges e;
    bool high = volts(net) > level;
    run(until, [&](double time) {
      if ((volts(net) > level) == high) return;
      high = !high;
      (high ? e.up : e.down).push_back(time);
    });
    return e;
  }
};

} // namespace

TEST_CASE("a JFET follows the square law from IDSS to pinch-off", "[round2]") {
  for (const bool p : {false, true})
    for (const double gate : {0.0, -1.5, -4.0}) {
      CAPTURE(p, gate);
      const double sign = p ? -1 : 1;
      Bench b;
      b.add("vsource", {1, 0}, {sign * 12});
      b.add("vsource", {3, 0}, {sign * gate});
      b.add("resistor", {1, 2}, {1000});
      const auto t = b.add(p ? "pjfet" : "njfet", {3, 2, 0}, {sign * -3.0, 5e-3, 1});
      b.start();
      const double share = std::pow(std::max(0.0, 1 + gate / 3), 2) * 5e-3;
      const double expected = share * (1 + 0.002 * 12) / (1 + share * 0.002 * 1000);
      CHECK_THAT(b.amps(t, 1), WithinAbs(sign * expected, 1e-8));
      CHECK_THAT(b.amps(t, 0), WithinAbs(0, 1e-9));
      CHECK_THAT(b.amps(t, 0) + b.amps(t, 1) + b.amps(t, 2), WithinAbs(0, 1e-9));
    }
}

TEST_CASE("a transformer divides the voltage by its turns ratio", "[round2]") {
  for (const bool floating : {false, true}) {
    CAPTURE(floating);
    Bench b;
    b.add("sine", {1, 0}, {10, 50, 0});
    const std::uint32_t low = floating ? 3 : 0;
    // primary inductance, turns ratio, coupling, resistance of both windings
    b.add("transformer", {1, 0, 2, low}, {10, 2, 0.999, 0.01, 0.01});
    b.add("resistor", {2, low}, {1000});
    b.start();
    double most = 0, atQuarter = 0;
    b.run(0.1, [&](double time) {
      const double out = b.volts(2) - b.volts(low);
      if (time > 0.08) most = std::max(most, out);
      if (time > 0.0849 && time < 0.0851) atQuarter = out;
    });
    CHECK_THAT(most, WithinRel(10 * 0.999 / 2, 0.01));
    CHECK(atQuarter > 4.5); // in step with the input
  }
}

TEST_CASE("an unused secondary takes only the magnetizing current", "[round2]") {
  Bench b;
  b.add("square", {1, 0}, {1, 1, 50}); // a steady 1 V
  const auto t = b.add("transformer", {1, 0, 2, 0}, {1, 10, 0.999, 1, 0.1});
  b.start(1e-3);
  b.run(1);
  CHECK_THAT(b.amps(t, 0), WithinRel(1 - std::exp(-1.0), 0.005)); // L / R is 1 s
  CHECK_THAT(b.volts(2), WithinRel(0.999 / 10 * std::exp(-1.0), 0.01));
}

TEST_CASE("a 555 as an oscillator has the period of the data sheet", "[round2]") {
  Bench b;
  b.add("vsource", {1, 0}, {9});
  b.add("resistor", {1, 2}, {1e3});  // VCC to DIS
  b.add("resistor", {2, 3}, {10e3}); // DIS to THR and TRIG
  b.add("capacitor", {3, 0}, {1e-6});
  // GND, TRIG, OUT, RESET, CTRL, THR, DIS, VCC
  b.add("timer555", {0, 3, 4, 1, Part::kOpen, 3, 2, 1});
  b.add("resistor", {4, 0}, {1e4});
  b.start(1e-3);
  const auto e = b.edges(4, 4, 0.1);
  REQUIRE(e.up.size() >= 4);
  REQUIRE(e.down.size() >= 4);
  const double period = e.up[3] - e.up[2], tau = std::numbers::ln2 * 1e-6;
  // The discharge pin has 10 ohms, so the capacitor heads for 89 mV, not 0.
  const double rest = 9 * 10.0 / 1010, fall = 10010e-6 * std::log((6 - rest) / (3 - rest));
  CHECK_THAT(period, WithinRel(tau * 11e3 + fall, 0.002));
  const auto down = *std::upper_bound(e.down.begin(), e.down.end(), e.up[2]);
  CHECK_THAT(down - e.up[2], WithinRel(tau * 11e3, 0.01));
}

TEST_CASE("a 555 gives one pulse of 1.1 R C, and none while it is held in reset", "[round2]") {
  for (const bool held : {false, true}) {
    CAPTURE(held);
    Bench b;
    b.add("vsource", {1, 0}, {5});
    b.add("resistor", {1, 2}, {10e3});
    b.add("capacitor", {2, 0}, {10e-6});
    b.add("resistor", {1, 3}, {10e3});  // holds TRIG high
    b.add("contact", {3, 0}, {}, 0);    // a key that pulls it low
    b.add("timer555", {0, 3, 4, held ? 0u : 1u, Part::kOpen, 2, 2, 1});
    b.add("resistor", {4, 0}, {1e4});
    b.start(1e-3);
    b.run(0.02);
    CHECK(b.volts(4) < 0.1);
    b.parts[5].setting = 1;
    b.sim.setCircuit(b.parts, b.nets);
    b.run(0.021);
    CHECK((held ? b.volts(4) < 0.1 : b.volts(4) > 3.3));
    b.parts[5].setting = 0;
    b.sim.setCircuit(b.parts, b.nets);
    const auto e = b.edges(4, 2, 0.3);
    if (held) CHECK(e.up.empty());
    else {
      REQUIRE(e.down.size() == 1);
      CHECK_THAT(e.down[0] - 0.02, WithinRel(std::log(3.0) * 10e3 * 10e-6, 0.01));
    }
  }
}

namespace {
std::complex<double> gainAt(Bench &b, std::size_t source, std::uint32_t out, double hertz) {
  const std::vector<double> at{hertz};
  const auto answer = b.sim.response(source, out, 0, at);
  REQUIRE(answer.size() == 1);
  return answer[0];
}
double degrees(std::complex<double> value) { return std::arg(value) * 180 / std::numbers::pi; }
} // namespace

TEST_CASE("the frequency response of an RC low pass", "[round2]") {
  Bench b;
  const auto in = b.add("sine", {1, 0}, {5, 1000, 0});
  b.add("resistor", {1, 2}, {1000});
  b.add("capacitor", {2, 0}, {1e-6});
  b.start();
  const double corner = 1 / (2 * std::numbers::pi * 1e-3);
  for (const double ratio : {0.01, 1.0, 100.0}) {
    const auto gain = gainAt(b, in, 2, ratio * corner);
    CHECK_THAT(std::abs(gain), WithinRel(1 / std::sqrt(1 + ratio * ratio), 1e-6));
    CHECK_THAT(degrees(gain), WithinAbs(-std::atan(ratio) * 180 / std::numbers::pi, 1e-3));
  }
  CHECK(b.sim.time() == 0); // asking does not move the circuit
}

TEST_CASE("a series resonance, a transformer and a transistor amplifier answer as calculated", "[round2]") {
  {
    Bench b;
    const auto in = b.add("vsource", {1, 0}, {0});
    b.add("inductor", {1, 2}, {10e-3});
    b.add("capacitor", {2, 3}, {1e-6});
    b.add("resistor", {3, 0}, {10});
    b.start();
    const auto gain = gainAt(b, in, 3, 1 / (2 * std::numbers::pi * std::sqrt(10e-3 * 1e-6)));
    CHECK_THAT(std::abs(gain), WithinRel(1.0, 1e-6));
    CHECK_THAT(degrees(gain), WithinAbs(0, 0.01));
  }
  {
    Bench b;
    const auto in = b.add("sine", {1, 0}, {1, 1000, 0});
    b.add("transformer", {1, 0, 2, 0}, {10, 4, 0.999, 0.01, 0.01});
    b.add("resistor", {2, 0}, {10e3});
    b.start();
    CHECK_THAT(std::abs(gainAt(b, in, 2, 1000)), WithinRel(0.999 / 4, 0.001));
  }
  {
    Bench b;
    b.add("vsource", {1, 0}, {12});
    const auto in = b.add("sine", {2, 0}, {0.01, 1000, 3}); // 1 V above the threshold
    b.add("resistor", {1, 3}, {200});
    b.add("nmos", {2, 3, 0}, {2, 0.02, 1});
    b.start();
    // ID = K/2 (1 + l VDS); gm = K (1 + l VDS); go = K/2 l
    const double current = 0.01 * (1 + 0.002 * 12) / (1 + 0.01 * 0.002 * 200), vds = 12 - 200 * current;
    const double gm = 0.02 * (1 + 0.002 * vds), go = 0.01 * 0.002;
    const auto gain = gainAt(b, in, 3, 1000);
    CHECK_THAT(gain.real(), WithinRel(-gm / (1.0 / 200 + go), 0.001));
    CHECK_THAT(gain.imag(), WithinAbs(0, 1e-6));
  }
}
