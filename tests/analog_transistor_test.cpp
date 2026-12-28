// SPDX-License-Identifier: GPL-3.0-or-later
// Transistors against the equations of the text books.
#include "analog/solver.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>
#include <random>

using namespace analog;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kThermal = 0.025852; // volts at 300 K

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
    REQUIRE(sim.solution().faults.empty());
  }
  double volts(std::uint32_t net) const { return sim.solution().voltages.at(net).value_or(kNaN); }
  double amps(std::size_t part, std::size_t pin = 0) const {
    const auto &currents = sim.solution().parts.at(part).currents;
    return currents.empty() ? kNaN : currents[pin];
  }
  double power(std::size_t part) const { return sim.solution().parts.at(part).power().value_or(kNaN); }
  int run(double until, const std::function<void(double)> &check = {}) {
    int steps = 0;
    while (sim.step(until)) {
      ++steps;
      if (check) check(sim.time());
    }
    REQUIRE(sim.solution().faults.empty());
    return steps;
  }
};

} // namespace

TEST_CASE("the collector carries the base current times the gain") {
  for (const bool pnp : {false, true})
    for (const double gain : {20.0, 100.0, 400.0}) {
      CAPTURE(pnp, gain);
      Bench b;
      const double sign = pnp ? -1 : 1;
      b.add("isource", {1, 0}, {sign * 20e-6});
      b.add("vsource", {2, 0}, {sign * 5});
      const auto t = b.add(pnp ? "pnp" : "npn", {1, 2, 0}, {gain, 1});
      b.start();
      CHECK_THAT(b.amps(t, 0), WithinRel(sign * 20e-6, 1e-6));
      CHECK_THAT(b.amps(t, 1), WithinRel(sign * 20e-6 * gain, 1e-6));
      CHECK_THAT(b.amps(t, 2), WithinRel(-sign * 20e-6 * (gain + 1), 1e-6));
      // Shockley's equation for the emitter.
      const double emitter = 20e-6 * (gain + 1);
      CHECK_THAT(sign * b.volts(1), WithinAbs(0.7 + kThermal * std::log(emitter / 0.01) + (emitter - 0.01) * 0.2, 1e-6));
    }
  Bench b; // without a base current it blocks
  b.add("vsource", {2, 0}, {5});
  const auto t = b.add("npn", {Part::kOpen, 2, 0});
  b.start();
  CHECK(std::abs(b.amps(t, 1)) < 1e-9);
}

TEST_CASE("a transistor as a switch saturates") {
  Bench b;
  b.add("vsource", {1, 0}, {5});
  b.add("resistor", {1, 2}, {1000}); // collector
  b.add("resistor", {1, 3}, {10000});
  const auto t = b.add("npn", {3, 2, 0});
  b.start();
  const double base = b.amps(t, 0), collector = b.amps(t, 1);
  CHECK_THAT(base, WithinRel((5 - 0.7) / 10000, 0.03));
  CHECK_THAT(collector, WithinRel(0.005, 0.02));
  // Ebers and Moll, with a gain of 1 backwards.
  const double forced = collector / base, ideal = kThermal * std::log((2 + forced) / (1 - forced / 100));
  CHECK_THAT(b.volts(2), WithinAbs(ideal, 0.003)); // and a millivolt at the resistances
}

TEST_CASE("base and collector junction are diodes, and both directions fit together") {
  // The transistor of Ebers and Moll with changed places has the gain 1.
  Bench b;
  b.add("isource", {1, 0}, {1e-3});
  b.add("vsource", {2, 0}, {5});
  const auto t = b.add("npn", {1, 0, 2});
  b.start();
  CHECK_THAT(b.amps(t, 2), WithinRel(1e-3, 1e-6));
}

TEST_CASE("an amplifier with one transistor") {
  // Common emitter with a resistor at the emitter: the gain is about -RC / RE.
  Bench b;
  b.add("vsource", {1, 0}, {12});
  b.add("resistor", {1, 2}, {47000});
  b.add("resistor", {2, 0}, {10000});
  b.add("resistor", {1, 3}, {4700});
  b.add("resistor", {4, 0}, {1000});
  const auto t = b.add("npn", {2, 3, 4});
  b.add("sine", {5, 0}, {0.1, 1000, 0});
  b.add("capacitor", {5, 2}, {1e-5});
  b.start();
  // Direct current: Thevenin of the divider.
  const double vth = 12 * 10.0 / 57, rth = 47000.0 * 10000 / 57000;
  double low = 0, high = 0.01;
  for (int i = 0; i < 100; ++i) {
    const double base = (low + high) / 2, emitter = base * 101;
    (base * rth + 0.7 + kThermal * std::log(emitter / 0.01) + (emitter - 0.01) * 0.2 + emitter * 1000 > vth ? high : low) = base;
  }
  b.run(1); // the capacitor is charged after 80 ms
  double least = 100, most = 0, in = 0, out = 0;
  int count = 0;
  b.run(1.01, [&](double) { least = std::min(least, b.volts(3)), most = std::max(most, b.volts(3)), in += b.volts(5), out += b.volts(3), ++count; });
  CHECK_THAT(out / count, WithinAbs(12 - 4700 * low * 100, 0.02));
  const double emitter = low * 101, gain = 4700 * 100.0 / 101 / (1000 + 0.2 + kThermal / emitter);
  CHECK_THAT((most - least) / 0.2, WithinRel(gain, 0.005));
  CHECK(b.amps(t, 1) > 0);
}

TEST_CASE("an emitter follower and a current mirror") {
  Bench b;
  b.add("vsource", {1, 0}, {12});
  b.add("vsource", {2, 0}, {5});
  b.add("npn", {2, 1, 3});
  b.add("resistor", {3, 0}, {100});
  b.add("resistor", {1, 4}, {10000}); // the mirror
  const auto first = b.add("npn", {4, 4, 0}), second = b.add("npn", {4, 5, 0});
  b.add("resistor", {1, 5}, {1000});
  b.start();
  CHECK_THAT(b.volts(3), WithinAbs(4.27, 0.05));
  CHECK_THAT(b.amps(second, 1), WithinRel(b.amps(first, 1), 1e-6));
  CHECK_THAT(b.amps(second, 1), WithinRel((12 - b.volts(4)) / 10000 / 1.02, 1e-3)); // 1 + 2 / gain
}

TEST_CASE("field-effect transistors follow the square law") {
  for (const bool p : {false, true}) {
    const double sign = p ? -1 : 1;
    for (const double gate : {0.0, 1.9, 2.5, 3.0, 5.0, 10.0})
      for (const double drain : {0.1, 1.0, 5.0, 12.0}) {
        CAPTURE(p, gate, drain);
        Bench b;
        b.add("vsource", {1, 0}, {sign * gate});
        b.add("vsource", {2, 0}, {sign * drain});
        const auto t = b.add(p ? "pmos" : "nmos", {1, 2, 0}, {sign * 2, 0.02, 1});
        b.start();
        const double open = std::max(0.0, gate - 2), square = drain < open ? 0.02 * (open - drain / 2) * drain : 0.01 * open * open;
        CHECK_THAT(sign * b.amps(t, 1), WithinRel(square * (1 + 0.002 * drain), 1e-6) || WithinAbs(0, 1e-10));
        CHECK(std::abs(b.amps(t, 0)) < 1e-10);
        CHECK_THAT(b.amps(t, 2), WithinRel(-b.amps(t, 1), 1e-6) || WithinAbs(0, 1e-10));
      }
  }
  // Backwards the diode of the body conducts without any gate voltage.
  Bench b;
  b.add("isource", {0, 1}, {0.01});
  b.add("nmos", {0, 1, 0});
  b.add("isource", {2, 0}, {0.01});
  b.add("pmos", {0, 2, 0});
  b.start();
  CHECK_THAT(b.volts(1), WithinAbs(-0.7, 1e-6));
  CHECK_THAT(b.volts(2), WithinAbs(0.7, 1e-6));
}

TEST_CASE("a CMOS inverter") {
  const auto inverter = [](double in) {
    Bench b;
    b.add("vsource", {1, 0}, {5});
    b.add("vsource", {2, 0}, {in});
    const auto p = b.add("pmos", {2, 3, 1});
    b.add("nmos", {2, 3, 0});
    b.start();
    return std::pair(b.volts(3), std::abs(b.amps(p, 2)));
  };
  double last = 6;
  for (double in = 0; in <= 5.001; in += 0.05) {
    CAPTURE(in);
    const auto [out, current] = inverter(in);
    CHECK(out <= last + 1e-9);
    if (in <= 2) CHECK_THAT(out, WithinAbs(5, 1e-6));
    if (in >= 3) CHECK_THAT(out, WithinAbs(0, 1e-6));
    if (in <= 1.99 || in >= 3.01) CHECK(current < 1e-9); // no current at rest
    last = out;
  }
  const auto [out, current] = inverter(2.5);
  CHECK_THAT(out, WithinAbs(2.5, 1e-6));
  CHECK_THAT(current, WithinRel(0.05 * 0.25, 0.01));
}

TEST_CASE("a chain of inverters and gates of field-effect transistors") {
  Bench b;
  b.add("vsource", {1, 0}, {5});
  b.add("square", {2, 0}, {5, 0, 1000});
  for (std::uint32_t n = 2; n < 22; ++n) {
    b.add("pmos", {n, n + 1, 1});
    b.add("nmos", {n, n + 1, 0});
  }
  b.start();
  b.run(0.01, [&](double) {
    REQUIRE_THAT(b.volts(22), WithinAbs(b.volts(2), 1e-3));
    REQUIRE_THAT(b.volts(21), WithinAbs(5 - b.volts(2), 1e-3));
  });
  // Exactly in the middle each inverter amplifies the rounding of the one before
  // 2000 times. Any result is right, but there has to be one.
  for (const std::uint32_t count : {3u, 10u, 40u}) {
    CAPTURE(count);
    Bench middle;
    middle.add("vsource", {1, 0}, {5});
    middle.add("vsource", {2, 0}, {2.5});
    for (std::uint32_t n = 2; n < 2 + count; ++n) {
      middle.add("pmos", {n, n + 1, 1});
      middle.add("nmos", {n, n + 1, 0});
    }
    middle.start();
    CHECK_THAT(middle.volts(3), WithinAbs(2.5, 0.002)); // a microvolt, 2000 times
  }
  // NAND of four transistors.
  for (int inputs = 0; inputs < 4; ++inputs) {
    CAPTURE(inputs);
    Bench g;
    g.add("vsource", {1, 0}, {5});
    g.add("vsource", {2, 0}, {inputs & 1 ? 5.0 : 0.0});
    g.add("vsource", {3, 0}, {inputs & 2 ? 5.0 : 0.0});
    g.add("pmos", {2, 4, 1});
    g.add("pmos", {3, 4, 1});
    g.add("nmos", {2, 4, 5});
    g.add("nmos", {3, 5, 0});
    g.start();
    CHECK_THAT(g.volts(4), WithinAbs(inputs == 3 ? 0 : 5, 1e-3));
  }
}

TEST_CASE("two transistors remember") {
  // Each collector drives the other base; a closed switch pulls a base down.
  Bench b;
  b.add("vsource", {1, 0}, {5});
  b.add("resistor", {1, 2}, {1000});
  b.add("resistor", {1, 3}, {1000});
  b.add("resistor", {2, 5}, {10000});
  b.add("resistor", {3, 4}, {10000});
  b.add("npn", {4, 2, 0});
  b.add("npn", {5, 3, 0});
  const auto set = b.add("contact", {4, 0}), reset = b.add("contact", {5, 0});
  b.start();
  const auto use = [&](std::size_t contact) {
    for (const double closed : {1.0, 0.0}) {
      b.parts[contact].setting = closed;
      b.sim.setCircuit(b.parts, b.nets);
      REQUIRE(b.sim.solution().faults.empty());
    }
  };
  // Never stuck in the middle, where both conduct a little.
  CHECK(std::abs(b.volts(2) - b.volts(3)) > 3);
  for (int i = 0; i < 3; ++i) {
    use(set);
    CHECK(b.volts(2) > 4);
    CHECK(b.volts(3) < 0.2);
    use(reset);
    CHECK(b.volts(2) < 0.2);
    CHECK(b.volts(3) > 4);
  }
}

TEST_CASE("a blinker of two transistors") {
  // The periods are from a separate calculation with the equations of Ebers and
  // Moll and steps of 0.25 ms. The formula 0.69 (R1 + R2) C is for an ideal
  // switch; a transistor begins to conduct earlier and gives less.
  struct Case {
    double second, period, longest, error;
  };
  for (const auto &[second, period, longest, error] : {Case{47000, 0.6761, 0.008, 0.015}, {50000, 0.6973, 0.008, 0.015}, {47000, 0.6761, 0.0005, 0.002}}) { // also with two equal halves
    CAPTURE(second, longest);
    Bench b;
    b.add("vsource", {1, 0}, {5});
    b.add("resistor", {1, 2}, {1000});
    b.add("resistor", {1, 3}, {1000});
    b.add("resistor", {1, 4}, {47000});
    b.add("resistor", {1, 5}, {second});
    b.add("capacitor", {2, 5}, {1e-5});
    b.add("capacitor", {3, 4}, {1e-5});
    b.add("npn", {4, 2, 0});
    b.add("npn", {5, 3, 0});
    b.start(longest);
    std::vector<double> rises;
    bool high = false;
    const int steps = b.run(8, [&](double t) {
      if (!high && b.volts(2) > 2.5) rises.push_back(t);
      high = b.volts(2) > 2.5;
    });
    REQUIRE(rises.size() > 8);
    CHECK_THAT(rises[7] - rises[6], WithinRel(period, error));
    CHECK(steps < 20000);
  }
}

TEST_CASE("Kirchhoff's laws hold in random circuits with transistors") {
  std::mt19937 random(12);
  const auto pick = [&](std::uint32_t n) { return static_cast<std::uint32_t>(random() % n); };
  int solved = 0;
  for (int round = 0; round < 400; ++round) {
    CAPTURE(round);
    Bench b;
    const std::uint32_t nets = 3 + pick(8);
    const bool alternating = round % 2 == 1;
    for (std::uint32_t n = 1; n < nets; ++n) b.add("resistor", {n, pick(n)}, {std::pow(10, pick(7))}); // everything is connected
    static constexpr const char *kKinds[] = {"npn", "pnp", "nmos", "pmos", "diode", "resistor", "capacitor", "inductor"};
    for (std::uint32_t i = 0; i < nets * 2; ++i) {
      const char *kind = kKinds[pick(alternating ? 8 : 6)];
      std::vector<std::uint32_t> pins;
      for (std::uint32_t p = 0; p < findPartType(kind)->pins; ++p) pins.push_back(pick(nets));
      b.add(kind, pins);
    }
    b.nets = nets;
    b.add(alternating ? "sine" : "vsource", {1 + pick(nets - 1), 0}, alternating ? std::vector<double>{std::pow(10, pick(4)), 50, 0} : std::vector<double>{std::pow(10, pick(4))});
    b.sim.setLongestStep(1);
    b.sim.setCircuit(b.parts, b.nets);
    const auto check = [&] {
      REQUIRE(b.sim.solution().faults.empty());
      std::vector<double> sum(nets, 0), size(nets, 0);
      double taken = 0, given = 0;
      for (std::size_t p = 0; p < b.parts.size(); ++p) {
        const PartResult &result = b.sim.solution().parts[p];
        for (std::size_t i = 0; i < result.currents.size(); ++i) sum[b.parts[p].nets[i]] += result.currents[i], size[b.parts[p].nets[i]] += std::abs(result.currents[i]);
        const double watts = result.power().value();
        taken += watts, given += std::abs(watts);
        const std::string_view type = b.parts[p].type->id;
        // Such parts never give energy.
        if (type != "sine" && type != "vsource" && type != "capacitor" && type != "inductor") REQUIRE(watts >= -1e-9 * (1 + given));
      }
      double top = 0;
      for (std::uint32_t n = 1; n < nets; ++n) top = std::max(top, std::abs(b.volts(n)));
      // A computer has 16 digits, and a field-effect transistor with 1000 V at
      // the gate has a slope of K * 1000 V = 100 A for each volt.
      const double rounding = 10 * 2.2e-16 * top * (1 + 0.1 * top);
      for (std::uint32_t n = 1; n < nets; ++n) REQUIRE(std::abs(sum[n]) <= 1e-9 * size[n] + 1e-12 + rounding);
      double most = 1e-9; // the power is the sum of voltage times what is wrong at each node
      for (std::uint32_t n = 1; n < nets; ++n) most += std::abs(b.volts(n)) * (1e-9 * size[n] + 1e-12 + rounding);
      REQUIRE(std::abs(taken) <= most);
    };
    check();
    if (alternating) {
      int steps = 0;
      while (steps < 300 && b.sim.step(0.04)) ++steps, check();
    }
    ++solved;
  }
  CHECK(solved == 400);
}
