// SPDX-License-Identifier: GPL-3.0-or-later
// Diodes against Shockley's equation and the rules of the text books.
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

// Voltage of a diode for a current, from the equation itself.
double shockley(double amperes, double forward, double emission, double ohms) {
  const double vt = emission * kThermal, saturation = 0.01 / std::expm1((forward - 0.01 * ohms) / vt);
  return amperes * ohms + vt * std::log1p(amperes / saturation);
}

// Current of a source behind a resistor through such a diode, by bisection.
double currentThrough(double volts, double resistance, double forward = 0.7, double emission = 1, double ohms = 0.5) {
  double low = 0, high = volts / resistance;
  for (int i = 0; i < 200; ++i) {
    const double middle = (low + high) / 2;
    (middle * resistance + shockley(middle, forward, emission, ohms) > volts ? high : low) = middle;
  }
  return low;
}

} // namespace

TEST_CASE("a diode follows Shockley's equation") {
  struct Kind {
    const char *type;
    double forward, emission, ohms;
  };
  for (const Kind &kind : {Kind{"diode", 0.7, 1, 0.5}, Kind{"schottky", 0.3, 1, 0.2}, Kind{"lightdiode", 2, 2, 5}})
    for (const double volts : {0.05, 0.3, 0.7, 1.0, 5.0, 12.0, 500.0, 1e5})
      for (const double ohms : {1e-3, 1.0, 330.0, 1e5, 1e9}) {
        CAPTURE(kind.type, volts, ohms);
        Bench b;
        b.add("vsource", {1, 0}, {volts});
        const auto r = b.add("resistor", {1, 2}, {ohms});
        const auto d = b.add(kind.type, {2, 0});
        b.start();
        const double expected = currentThrough(volts, ohms, kind.forward, kind.emission, kind.ohms);
        // Blocking lets a picoampere for each volt through.
        CHECK_THAT(b.amps(d), WithinRel(expected, 1e-6) || WithinAbs(expected, 1e-11));
        // The resistor has it from a difference of voltages with 16 digits.
        CHECK_THAT(b.amps(r), WithinRel(b.amps(d), 1e-9) || WithinAbs(b.amps(d), 1e-18 + 1e-15 * volts / ohms));
      }
  // The value that is typed in is the one at 10 mA.
  Bench b;
  b.add("isource", {1, 0}, {0.01});
  b.add("diode", {1, 0}, {0.65});
  b.add("isource", {2, 0}, {0.1});
  b.add("diode", {2, 0}, {0.65});
  b.start();
  CHECK_THAT(b.volts(1), WithinAbs(0.65, 1e-9));
  CHECK_THAT(b.volts(2), WithinAbs(0.65 + kThermal * std::log(10) + 0.09 * 0.5, 1e-6)); // 60 mV for ten times the current
}

TEST_CASE("diodes block the other direction") {
  for (const char *type : {"diode", "schottky", "lightdiode"}) {
    CAPTURE(type);
    Bench b;
    b.add("battery", {0, 1}, {9, 0});
    b.add("resistor", {1, 2}, {1000});
    const auto d = b.add(type, {2, 0});
    b.start();
    CHECK_THAT(b.volts(2), WithinAbs(-9, 1e-3));
    CHECK(std::abs(b.amps(d)) < 1e-6);
  }
  // Two of them against each other: the node between is not loose.
  Bench b;
  b.add("battery", {1, 0}, {9, 0});
  const auto first = b.add("diode", {1, 2}), second = b.add("diode", {3, 2});
  b.add("resistor", {3, 0}, {1000});
  b.start();
  CHECK_THAT(b.volts(2), WithinAbs(9, 0.2));
  CHECK(std::abs(b.amps(first)) < 1e-10);
  CHECK_THAT(b.amps(second), WithinRel(-b.amps(first), 1e-6));

  // A current that is forced through breaks them instead of a giant voltage.
  Bench forced;
  forced.add("isource", {0, 1}, {1e-3});
  forced.add("diode", {1, 0});
  forced.start();
  CHECK_THAT(forced.volts(1), WithinAbs(-1000, 0.1));
}

TEST_CASE("a Zener diode holds its voltage") {
  for (const double zener : {2.4, 5.1, 12.0, 200.0}) {
    CAPTURE(zener);
    Bench b;
    b.add("isource", {1, 0}, {5e-3});
    b.add("zener", {0, 1}, {zener, 5});
    b.start();
    CHECK_THAT(b.volts(1), WithinAbs(zener, 1e-6));
  }
  // The usual regulator: the load hardly matters while the input is high enough.
  const auto output = [](double in, double load) {
    Bench b;
    b.add("vsource", {1, 0}, {in});
    b.add("resistor", {1, 2}, {220});
    b.add("zener", {0, 2});
    b.add("resistor", {2, 0}, {load});
    b.start();
    return b.volts(2);
  };
  CHECK_THAT(output(9, 1000), WithinAbs(5.1, 0.1));
  CHECK_THAT(output(15, 1000), WithinAbs(5.2, 0.1));
  CHECK_THAT(output(9, 1e6), WithinAbs(5.15, 0.1));
  CHECK_THAT(output(3, 1000), WithinAbs(3000.0 / 1220, 0.001)); // too low: only a divider
  Bench b; // forward it is an ordinary diode
  b.add("isource", {1, 0}, {0.01});
  b.add("zener", {1, 0});
  b.start();
  CHECK_THAT(b.volts(1), WithinAbs(0.7, 1e-6));
}

TEST_CASE("load of an LED and a Zener diode") {
  Bench b;
  b.add("battery", {1, 0}, {9, 0});
  b.add("resistor", {1, 2}, {470});
  const auto led = b.add("lightdiode", {2, 0});
  b.add("resistor", {1, 3}, {100});
  const auto zener = b.add("zener", {0, 3}, {5.1, 0.1});
  b.start();
  const auto load = [&](std::size_t part) { return b.parts[part].type->load(b.parts[part], b.sim.solution().parts[part]); };
  CHECK_THAT(load(led), WithinRel(b.amps(led) / 0.03, 1e-12));
  CHECK_THAT(load(led), WithinAbs(0.5, 0.01)); // 7 V at 470 ohms
  CHECK_THAT(load(zener), WithinRel(b.power(zener) / 0.1, 1e-12));
  CHECK(load(zener) > 1.5);
}

TEST_CASE("a bridge gives both halves of a sine") {
  Bench b;
  b.add("sine", {1, 2}, {10, 50, 0});
  const auto bridge = b.add("bridge", {1, 2, 3, 0});
  const auto r = b.add("resistor", {3, 0}, {1000});
  b.start();
  double highest = 0;
  b.run(0.04, [&](double t) {
    const double in = std::abs(10 * std::sin(2 * std::numbers::pi * 50 * t));
    // Two diodes with the same current, one after the other.
    double expected = 0, low = 0, high = in / 1000;
    for (int i = 0; i < 100; ++i) {
      const double middle = (low + high) / 2;
      (middle * 1000 + 2 * shockley(middle, 0.7, 1, 0.5) > in ? high : low) = middle;
    }
    expected = low * 1000;
    REQUIRE_THAT(b.volts(3), WithinAbs(expected, 1e-6));
    REQUIRE_THAT(b.amps(bridge, 2) + b.amps(r), WithinAbs(0, 1e-12));
    REQUIRE_THAT(b.amps(bridge, 0) + b.amps(bridge, 1) + b.amps(bridge, 2) + b.amps(bridge, 3), WithinAbs(0, 1e-12));
    highest = std::max(highest, b.volts(3));
  });
  CHECK_THAT(highest, WithinAbs(10 - 2 * 0.7, 0.05));
}

TEST_CASE("a rectifier with a smoothing capacitor") {
  // Against a simple calculation with very short steps.
  constexpr double kHertz = 50, kLoad = 1000, kFarads = 47e-6, kInner = 10;
  Bench b;
  b.add("sine", {1, 0}, {10, kHertz, 0});
  b.add("resistor", {1, 2}, {kInner});
  b.add("diode", {2, 3});
  b.add("capacitor", {3, 0}, {kFarads});
  b.add("resistor", {3, 0}, {kLoad});
  b.start();
  constexpr double kShort = 2e-6;
  double t = 0, v = 0;
  const auto slope = [&](double time, double volts) {
    const double over = 10 * std::sin(2 * std::numbers::pi * kHertz * time) - volts;
    return ((over > 0 ? currentThrough(over, kInner) : 0) - volts / kLoad) / kFarads;
  };
  double worst = 0;
  const int steps = b.run(0.06, [&](double now) {
    while (t < now) {
      const double h = std::min(kShort, now - t), middle = v + h / 2 * slope(t, v);
      v += h * slope(t + h / 2, middle);
      t += h;
    }
    worst = std::max(worst, std::abs(b.volts(3) - v));
  });
  CHECK(worst < 0.01);
  CHECK(steps < 3000);

  // The capacitor alone feeds the load after the peak.
  double from = 0, begin = 0;
  int looked = 0;
  b.run(0.12, [&](double now) {
    const double phase = now * kHertz - std::floor(now * kHertz);
    if (phase < 0.4 || phase > 0.95) {
      from = 0;
    } else if (from == 0) {
      from = now, begin = b.volts(3);
    } else {
      ++looked;
      REQUIRE_THAT(b.volts(3), WithinRel(begin * std::exp(-(now - from) / (kLoad * kFarads)), 1e-4));
    }
  });
  CHECK(looked > 50);
}

TEST_CASE("the ripple is about I / (f C), and half of it with a bridge") {
  const auto ripple = [](bool bridge) {
    Bench b;
    if (bridge) {
      b.add("sine", {1, 2}, {12, 50, 0});
      b.add("bridge", {1, 2, 3, 0});
    } else {
      b.add("sine", {1, 0}, {12, 50, 0});
      b.add("diode", {1, 3});
    }
    b.add("capacitor", {3, 0}, {1e-3});
    b.add("resistor", {3, 0}, {1000});
    b.start();
    b.run(0.2);
    double low = 100, high = 0;
    b.run(0.3, [&](double) { low = std::min(low, b.volts(3)), high = std::max(high, b.volts(3)); });
    // The peak without the diodes: they carry more than the load, but less
    // than the most a capacitor takes from this sine.
    const int diodes = bridge ? 2 : 1;
    CHECK(high < 12 - diodes * shockley(high / 1000, 0.7, 1, 0.5));
    CHECK(high > 12 - diodes * shockley(12 * 2 * std::numbers::pi * 50 * 1e-3, 0.7, 1, 0.5));
    return (high - low) / (high / 1000 / (50 * 1e-3));
  };
  CHECK_THAT(ripple(false), WithinAbs(0.93, 0.07)); // the capacitor is charged a little before the peak
  CHECK_THAT(ripple(true), WithinAbs(0.45, 0.05));
}

TEST_CASE("a diode takes over the current of a coil") {
  Bench b;
  b.add("battery", {1, 0}, {12, 0});
  const auto contact = b.add("contact", {1, 2}, {}, 1);
  b.add("resistor", {2, 3}, {100});
  const auto coil = b.add("inductor", {3, 0}, {0.1});
  const auto d = b.add("diode", {0, 2});
  b.start(1e-4);
  b.run(0.02);
  CHECK_THAT(b.amps(coil), WithinRel(0.12, 1e-6));
  b.parts[contact].setting = 0;
  CHECK_FALSE(b.sim.setCircuit(b.parts, b.nets));
  CHECK_THAT(b.amps(d), WithinRel(0.12, 1e-3));
  CHECK_THAT(b.volts(2), WithinAbs(-shockley(0.12, 0.7, 1, 0.5), 1e-3));
  double last = b.amps(coil);
  b.run(0.03, [&](double) {
    REQUIRE(b.amps(coil) <= last + 1e-9);
    REQUIRE(b.amps(coil) > -1e-6);
    last = b.amps(coil);
  });
  CHECK(last < 1e-5); // it does not turn around

  // With the diode in line, the current of the coil stops by itself.
  Bench line;
  line.add("sine", {1, 0}, {10, 50, 0});
  line.add("diode", {1, 2});
  const auto l = line.add("inductor", {2, 3}, {0.05});
  line.add("resistor", {3, 0}, {100});
  line.start();
  double lowest = 0, highest = 0;
  line.run(0.06, [&](double) { lowest = std::min(lowest, line.amps(l)), highest = std::max(highest, line.amps(l)); });
  CHECK(lowest > -1e-6);
  CHECK(highest > 0.08);
}

TEST_CASE("a voltage doubler") {
  Bench b;
  b.add("sine", {1, 0}, {10, 50, 0});
  b.add("capacitor", {1, 2}, {1e-4});
  b.add("diode", {0, 2});
  b.add("diode", {2, 3});
  b.add("capacitor", {3, 0}, {1e-4});
  b.start();
  b.run(1);
  CHECK(b.volts(3) > 18.6); // two peaks without two diodes
  CHECK(b.volts(3) < 19.2);
}

TEST_CASE("steps with diodes do not depend on the slices") {
  const auto run = [](double slice) {
    Bench b;
    b.add("square", {1, 0}, {8, -8, 200});
    b.add("resistor", {1, 2}, {100});
    b.add("zener", {0, 2});
    b.add("diode", {2, 3});
    b.add("capacitor", {3, 0}, {1e-6});
    b.add("resistor", {3, 0}, {5000});
    b.start(1e-4);
    std::vector<double> values;
    for (int i = 1; i * slice <= 0.03 + slice / 2; ++i) b.run(i * slice, [&](double t) { values.push_back(t), values.push_back(b.volts(3)); });
    return values;
  };
  CHECK(run(0.03) == run(0.001));
}

TEST_CASE("Kirchhoff's laws hold in random circuits with diodes") {
  std::mt19937 random(11);
  const auto pick = [&](std::uint32_t n) { return static_cast<std::uint32_t>(random() % n); };
  int solved = 0;
  for (int round = 0; round < 400; ++round) {
    CAPTURE(round);
    Bench b;
    const std::uint32_t nets = 3 + pick(8);
    const bool alternating = round % 2 == 1;
    for (std::uint32_t n = 1; n < nets; ++n) b.add("resistor", {n, pick(n)}, {std::pow(10, pick(7))}); // everything is connected
    static constexpr const char *kKinds[] = {"diode", "schottky", "zener", "lightdiode", "bridge", "resistor", "capacitor", "inductor"};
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
      for (std::uint32_t n = 1; n < nets; ++n) REQUIRE(std::abs(sum[n]) <= 1e-9 * size[n] + 1e-12);
      REQUIRE(std::abs(taken) <= 1e-8 * given + 1e-9);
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
