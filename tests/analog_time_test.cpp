// SPDX-License-Identifier: GPL-3.0-or-later
// Capacitors, inductors and waves against the equations of the text books.
#include "analog/solver.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>
#include <limits>
#include <numbers>
#include <random>

using namespace analog;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

// Net 0 is ground.
struct Bench {
  std::vector<Part> parts;
  std::uint32_t nets = 0;
  Simulator sim;

  std::size_t add(const char *type, std::vector<std::uint32_t> pins, std::vector<double> values = {}, double setting = 0) {
    for (const std::uint32_t net : pins)
      if (net != Part::kOpen) nets = std::max(nets, net + 1);
    parts.push_back({findPartType(type), std::move(values), setting, std::move(pins)});
    return parts.size() - 1;
  }
  void start(double longest) {
    sim.setLongestStep(longest);
    apply();
  }
  bool apply() { return sim.setCircuit(parts, nets); }
  double volts(std::uint32_t net) const { return sim.solution().voltages.at(net).value_or(kNaN); }
  double amps(std::size_t part) const {
    const auto &currents = sim.solution().parts.at(part).currents;
    return currents.empty() ? kNaN : currents[0];
  }
  // Calls `check` after every step; returns the number of steps.
  int run(double until, const std::function<void(double)> &check = {}) {
    int steps = 0;
    while (sim.step(until)) {
      ++steps;
      if (check) check(sim.time());
    }
    return steps;
  }
};

} // namespace

TEST_CASE("a capacitor charges and discharges through a resistor") {
  Bench b;
  b.add("ground", {0});
  b.add("battery", {1, 0}, {9, 0});
  const auto contact = b.add("contact", {1, 2}, {}, 1), drain = b.add("contact", {2, 0});
  const auto r = b.add("resistor", {2, 3}, {1000});
  const auto c = b.add("capacitor", {3, 0}, {1e-3}); // one second
  b.start(0.01);
  CHECK(b.sim.changesWithTime());
  CHECK(b.sim.time() == 0);
  CHECK(b.volts(3) == 0); // empty at the start, and the full current at once
  CHECK_THAT(b.amps(r), WithinRel(0.009, 1e-9));
  double worst = 0;
  const int steps = b.run(3, [&](double t) {
    worst = std::max(worst, std::abs(b.volts(3) - 9 * (1 - std::exp(-t))));
    REQUIRE_THAT(b.amps(c), WithinAbs(0.009 * std::exp(-t), 1e-6));
  });
  CHECK(worst < 9 * 2e-5);
  CHECK(steps < 700);
  CHECK(b.sim.time() > 2.98);

  // The switches are used: time and charge go on.
  const double from = b.sim.time(), full = b.volts(3);
  b.parts[contact].setting = 0;
  CHECK_FALSE(b.apply());
  CHECK(b.sim.time() == from);
  CHECK_THAT(b.volts(3), WithinRel(full, 1e-12));
  CHECK_THAT(b.amps(r), WithinAbs(0, 1e-12));
  b.run(from + 1);
  CHECK_THAT(b.volts(3), WithinRel(full, 1e-9)); // keeps its charge
  b.parts[drain].setting = 1;
  b.apply();
  const double opened = b.sim.time();
  CHECK_THAT(b.amps(r), WithinRel(-full / 1000, 1e-9)); // the other way
  b.run(opened + 2, [&](double t) { REQUIRE_THAT(b.volts(3), WithinAbs(full * std::exp(-(t - opened)), 9 * 2e-5)); });

  b.sim.restart();
  CHECK(b.sim.time() == 0);
  CHECK(b.volts(3) == 0);
}

TEST_CASE("the current in an inductor rises slowly") {
  Bench b;
  b.add("ground", {0});
  b.add("vsource", {1, 0}, {12});
  const auto contact = b.add("contact", {1, 2}, {}, 1);
  b.add("resistor", {2, 3}, {6});
  const auto l = b.add("inductor", {3, 0}, {3}); // half a second
  b.start(0.01);
  CHECK(b.amps(l) == 0);
  CHECK_THAT(b.volts(3), WithinRel(12.0, 1e-12)); // all of the voltage at first
  b.run(2, [&](double t) { REQUIRE_THAT(b.amps(l), WithinAbs(2 * (1 - std::exp(-2 * t)), 2 * 2e-5)); });

  // Opening the switch ends the current at once. The endless voltage of that
  // moment is not shown, and nothing rings afterwards.
  b.parts[contact].setting = 0;
  b.apply();
  CHECK_THAT(b.amps(l), WithinAbs(0, 1e-9));
  CHECK_THAT(b.volts(3), WithinAbs(0, 1e-6));
  b.run(3, [&](double) { REQUIRE_THAT(b.volts(3), WithinAbs(0, 1e-6)); });
}

TEST_CASE("a series RLC circuit rings as the equations say") {
  const double l = 0.1, c = 1e-6, w0 = 1 / std::sqrt(l * c); // 503 Hz
  for (const double r : {40.0, 632.4555320336759, 2000.0}) { // under, critically and over damped
    CAPTURE(r);
    Bench b;
    b.add("ground", {0});
    b.add("vsource", {1, 0}, {10});
    b.add("resistor", {1, 2}, {r});
    b.add("inductor", {2, 3}, {l});
    b.add("capacitor", {3, 0}, {c});
    b.start(1e-4);
    const double a = r / (2 * l);
    b.run(0.02, [&](double t) {
      double v;
      if (std::abs(a - w0) < 1e-3 * w0) v = 10 * (1 - (1 + a * t) * std::exp(-a * t));
      else if (a < w0) {
        const double w = std::sqrt(w0 * w0 - a * a);
        v = 10 * (1 - std::exp(-a * t) * (std::cos(w * t) + a / w * std::sin(w * t)));
      } else {
        const double d = std::sqrt(a * a - w0 * w0), p = -a + d, q = -a - d;
        v = 10 * (1 + (q * std::exp(p * t) - p * std::exp(q * t)) / (p - q));
      }
      REQUIRE_THAT(b.volts(3), WithinAbs(v, 0.01)); // of up to 20 V
    });
  }
}

TEST_CASE("the energy of an LC circuit stays") {
  Bench b;
  b.add("ground", {0});
  b.add("battery", {1, 0}, {10, 0});
  const auto contact = b.add("contact", {1, 2}, {}, 1);
  b.add("capacitor", {2, 0}, {1e-6});
  const auto second = b.add("contact", {2, 3});
  const auto l = b.add("inductor", {3, 0}, {1e-3});
  b.start(1e-5);
  CHECK(b.volts(2) == 10.0); // charged at once by an ideal battery
  b.parts[contact].setting = 0;
  b.parts[second].setting = 1;
  b.apply();
  const double period = 2 * kPi * std::sqrt(1e-9);
  const auto energy = [&] { return 0.5e-6 * b.volts(2) * b.volts(2) + 0.5e-3 * b.amps(l) * b.amps(l); };
  CHECK_THAT(energy(), WithinRel(0.5e-4, 1e-6));
  double highest = 0, lastZero = 0, before = b.volts(2);
  int zeros = 0;
  b.run(100 * period, [&](double t) {
    if ((b.volts(2) > 0) != (before > 0)) ++zeros, lastZero = t;
    before = b.volts(2);
    if (t > 99 * period) highest = std::max(highest, std::abs(before));
  });
  CHECK_THAT(energy(), WithinRel(0.5e-4, 0.005)); // after 100 periods
  CHECK_THAT(highest, WithinRel(10.0, 0.005));
  CHECK(zeros == 200);
  CHECK_THAT(lastZero, WithinRel(99.75 * period, 0.001));
}

TEST_CASE("a sine through an RC low pass has the right size and phase") {
  for (const double hertz : {15.9154943, 159.154943, 1591.54943}) { // the corner is at 159 Hz
    CAPTURE(hertz);
    Bench b;
    b.add("ground", {0});
    b.add("sine", {1, 0}, {5, hertz, 1});
    b.add("resistor", {1, 2}, {1000});
    b.add("capacitor", {2, 0}, {1e-6});
    b.start(1);
    CHECK(b.volts(1) == 1.0);
    const double w = 2 * kPi * hertz;
    const std::complex<double> gain = 1.0 / std::complex<double>(1, w * 1e-3);
    b.run(0.02 + 5 / hertz, [&](double t) {
      REQUIRE_THAT(b.volts(1), WithinAbs(1 + 5 * std::sin(w * t), 1e-9));
      if (t < 0.02) return; // until the start is forgotten
      REQUIRE_THAT(b.volts(2), WithinAbs(1 + 5 * std::abs(gain) * std::sin(w * t + std::arg(gain)), 5 * 1e-3 * std::abs(gain)));
    });
  }
}

TEST_CASE("resonance of a series RLC circuit") {
  const double r = 100, l = 0.1, c = 1e-6, f0 = 1 / (2 * kPi * std::sqrt(l * c));
  for (const double ratio : {0.5, 0.85, 1.0, 1.2, 2.0}) {
    CAPTURE(ratio);
    const double w = 2 * kPi * f0 * ratio;
    const double expected = 5 * r / std::abs(std::complex<double>(r, w * l - 1 / (w * c)));
    Bench b;
    b.add("ground", {0});
    b.add("sine", {1, 0}, {5, f0 * ratio, 0});
    b.add("inductor", {1, 2}, {l});
    b.add("capacitor", {2, 3}, {c});
    b.add("resistor", {3, 0}, {r});
    b.start(1);
    double highest = 0;
    b.run(0.04, [&](double t) {
      if (t > 0.03) highest = std::max(highest, std::abs(b.volts(3)));
    });
    CHECK_THAT(highest, WithinRel(expected, 0.002)); // at resonance all 5 V are at the resistor
  }
}

TEST_CASE("a capacitor or inductor directly at a sine source") {
  Bench b;
  b.add("ground", {0});
  b.add("sine", {1, 0}, {5, 50, 0});
  const auto c = b.add("capacitor", {1, 0}, {10e-6}), l = b.add("inductor", {1, 0}, {0.5});
  b.start(1);
  const double w = 2 * kPi * 50;
  b.run(0.1, [&](double t) {
    REQUIRE_THAT(b.amps(c), WithinAbs(5 * w * 10e-6 * std::cos(w * t), 5 * w * 10e-6 * 0.03)); // before the voltage
    REQUIRE_THAT(b.amps(l), WithinAbs(5 / (w * 0.5) * (1 - std::cos(w * t)), 5 / (w * 0.5) * 0.002));
  });
}

TEST_CASE("a square wave jumps exactly when it should") {
  Bench b;
  b.add("ground", {0});
  b.add("square", {1, 0}, {5, 1, 250});
  b.add("resistor", {1, 2}, {1000});
  b.add("capacitor", {2, 0}, {1e-6}); // half of the half period
  b.start(1);
  CHECK(b.volts(1) == 5.0);
  double before = -1, last = 5, jumps = 0;
  b.run(0.0201, [&](double t) {
    const double v = b.volts(1);
    REQUIRE((v == 5.0 || v == 1.0));
    if (v != last) {
      ++jumps;
      REQUIRE(t == before); // both values at one time
      REQUIRE_THAT(t, WithinAbs(0.002 * jumps, 1e-12));
    }
    last = v;
    before = t;
  });
  CHECK(jumps == 10);
  // The steady swing, just before a jump down at 18 ms.
  const double low = 1 + 4 * std::exp(-2.0) / (1 + std::exp(-2.0));
  b.sim.restart();
  b.run(0.018);
  CHECK_THAT(b.volts(2), WithinAbs(6 - low, 2e-4));

  // Two waves that do not fit each other.
  Bench two;
  two.add("ground", {0});
  two.add("square", {1, 0}, {1, 0, 1000});
  two.add("square", {2, 0}, {1, 0, 333});
  two.add("resistor", {1, 2}, {1000});
  two.start(1);
  double lastSlow = 1;
  int slow = 0;
  two.run(0.02, [&](double t) {
    if (two.volts(2) != lastSlow) REQUIRE_THAT(t, WithinAbs(++slow / 666.0, 1e-8));
    lastSlow = two.volts(2);
  });
  CHECK(slow == 13);
}

TEST_CASE("ideal parts that make endless currents or voltages for a moment") {
  SECTION("a capacitor at a battery is full at once") {
    Bench b;
    b.add("ground", {0});
    const auto battery = b.add("battery", {1, 0}, {9, 0});
    b.add("capacitor", {1, 0}, {1e-3});
    b.start(0.01);
    CHECK(b.sim.solution().faults.empty());
    CHECK(b.volts(1) == 9.0);
    CHECK_THAT(b.amps(battery), WithinAbs(0, 1e-9));
    b.run(1, [&](double) { REQUIRE_THAT(b.amps(battery), WithinAbs(0, 1e-9)); });
  }
  SECTION("two capacitors share their charge") {
    Bench b;
    b.add("ground", {0});
    b.add("battery", {1, 0}, {9, 0});
    const auto first = b.add("contact", {1, 2}, {}, 1), second = b.add("contact", {2, 3});
    b.add("capacitor", {2, 0}, {1e-6});
    b.add("capacitor", {3, 0}, {2e-6});
    b.start(0.01);
    b.parts[first].setting = 0;
    b.apply();
    b.parts[second].setting = 1;
    b.apply();
    CHECK_THAT(b.volts(2), WithinRel(3.0, 1e-9));
    CHECK_THAT(b.volts(3), WithinRel(3.0, 1e-9));
  }
  SECTION("capacitors in series divide a voltage") {
    Bench b;
    b.add("ground", {0});
    b.add("battery", {1, 0}, {9, 0});
    b.add("capacitor", {1, 2}, {1e-6});
    b.add("capacitor", {2, 0}, {2e-6});
    b.start(0.01);
    CHECK_THAT(b.volts(2), WithinRel(3.0, 1e-9));
    b.run(1);
    CHECK_THAT(b.volts(2), WithinRel(3.0, 1e-9));
  }
  SECTION("a closed switch empties a capacitor") {
    Bench b;
    b.add("ground", {0});
    b.add("battery", {1, 0}, {9, 0});
    b.add("resistor", {1, 2}, {1000});
    b.add("capacitor", {2, 0}, {1e-6});
    const auto contact = b.add("contact", {2, 0});
    b.start(1e-4);
    b.run(0.01);
    CHECK_THAT(b.volts(2), WithinRel(9.0, 1e-3));
    b.parts[contact].setting = 1;
    b.apply();
    CHECK(b.volts(2) == 0);
    b.parts[contact].setting = 0;
    b.apply();
    CHECK(b.volts(2) == 0);
    CHECK(b.sim.solution().faults.empty());
  }
}

TEST_CASE("a coil at a fast square wave is exact and needs few steps") {
  // As a motor with PWM. Every jump used to begin with the shortest steps again.
  constexpr double kVolts = 12, kOhms = 15, kHenry = 7.5e-3, kHalf = 0.5e-3;
  Bench b;
  b.add("square", {1, 0}, {kVolts, 0, 1 / (2 * kHalf)});
  b.add("resistor", {1, 2}, {kOhms});
  b.add("inductor", {2, 0}, {kHenry});
  b.start(1e-3);
  int steps = 0;
  double worst = 0;
  const double fades = std::exp(-kHalf * kOhms / kHenry);
  std::vector<double> atJump{0}; // the current when each half period begins
  for (int i = 0; i < 40; ++i) atJump.push_back(i % 2 == 0 ? kVolts / kOhms + (atJump.back() - kVolts / kOhms) * fades : atJump.back() * fades);
  b.run(20e-3 - 1e-6, [&](double t) {
    ++steps;
    const double since = std::fmod(t, kHalf);
    if (since < 1e-7 || since > kHalf - 1e-7) return; // it may be before or after the jump
    const auto half = static_cast<std::size_t>(t / kHalf);
    const double goal = half % 2 == 0 ? kVolts / kOhms : 0;
    const double current = ((half % 2 == 0 ? kVolts : 0) - b.volts(2)) / kOhms;
    worst = std::max(worst, std::abs(current - goal - (atJump[half] - goal) * std::exp(-since * kOhms / kHenry)));
  });
  CHECK(worst < 1e-4 * kVolts / kOhms);
  CHECK(steps < 20 * 80);
}

TEST_CASE("the result does not depend on the slices of time") {
  const auto build = [](Bench &b) {
    b.add("ground", {0});
    b.add("square", {1, 0}, {5, 0, 700});
    b.add("resistor", {1, 2}, {300});
    b.add("inductor", {2, 3}, {0.02});
    b.add("capacitor", {3, 0}, {1e-6});
    b.start(1e-4);
  };
  Bench whole, slices;
  build(whole), build(slices);
  std::vector<double> a, c;
  whole.run(0.01, [&](double) { a.push_back(whole.volts(3)); });
  std::mt19937 rng(3);
  for (double t = 0; t < 0.01; t += 1e-6 * static_cast<double>(rng() % 100)) slices.run(std::min(t, 0.01), [&](double) { c.push_back(slices.volts(3)); });
  slices.run(0.01, [&](double) { c.push_back(slices.volts(3)); });
  CHECK(a == c);
}

TEST_CASE("changes keep the charge, and another circuit starts again") {
  Bench b;
  b.add("ground", {0});
  b.add("battery", {1, 0}, {9, 0});
  const auto r = b.add("resistor", {1, 2}, {1000});
  b.add("capacitor", {2, 0}, {1e-3});
  b.start(0.01);
  b.run(1);
  const double charged = b.volts(2);
  CHECK_THAT(charged, WithinRel(9 * (1 - std::exp(-1.0)), 0.01));
  b.parts[r].values = {2000};
  CHECK_FALSE(b.apply());
  CHECK_THAT(b.volts(2), WithinRel(charged, 1e-9));
  b.sim.setLongestStep(0.001); // another speed
  b.run(2);
  CHECK(b.volts(2) > charged);
  b.add("resistor", {2, 0}, {1e6});
  CHECK(b.apply());
  CHECK(b.sim.time() == 0);
  CHECK(b.volts(2) == 0);

  // Without anything that changes, time just passes.
  Bench still;
  still.add("ground", {0});
  still.add("battery", {1, 0}, {9, 0});
  still.add("resistor", {1, 0}, {1000});
  still.start(0.01);
  CHECK_FALSE(still.sim.changesWithTime());
  CHECK(still.run(100) == 1);
  CHECK(still.sim.time() == 100);
}

TEST_CASE("faults stay faults with time") {
  Bench b;
  b.add("ground", {0});
  const auto sine = b.add("sine", {1, 0}, {5, 50, 0}), meter = b.add("ammeter", {1, 0});
  b.add("square", {2, 0}, {5, 0, 50});
  b.add("resistor", {2, 3}, {100});
  b.add("capacitor", {3, 0}, {1e-6});
  const auto loose = b.add("sine", {4, 5}, {5, 50, 0});
  b.add("capacitor", {4, 5}, {1e-6});
  b.start(1);
  b.run(0.055);
  using Kind = Fault::Kind;
  CHECK(b.sim.solution().faults == std::vector<Fault>{{Kind::ShortCircuit, {sine, meter}}, {Kind::MissingGround, {loose}}});
  CHECK_FALSE(b.sim.solution().voltages[1]);
  CHECK_FALSE(b.sim.solution().voltages[4]);
  CHECK_THAT(b.volts(3), WithinAbs(0, 1e-3)); // the good part goes on
  b.run(0.0605);
  CHECK(b.volts(3) > 4.9);
}

TEST_CASE("random circuits obey the laws of Kirchhoff at every moment") {
  int solved = 0;
  for (std::uint32_t seed = 0; seed < 120; ++seed) {
    CAPTURE(seed);
    std::mt19937 rng(seed);
    const auto pick = [&rng](std::uint32_t n) { return static_cast<std::uint32_t>(rng() % n); };
    const auto between = [&](double low, double high) { return low + (high - low) * static_cast<double>(rng()) / 4294967296.0; };
    Bench b;
    const std::uint32_t nets = 3 + pick(6);
    b.add("ground", {0});
    for (std::uint32_t n = 1; n < nets; ++n) b.add("resistor", {n, pick(n)}, {std::pow(10, between(1, 5))});
    for (std::uint32_t i = 0; i < 2 * nets; ++i) {
      const std::uint32_t x = pick(nets), y = pick(nets);
      switch (pick(6)) {
      case 0: b.add("capacitor", {x, y}, {std::pow(10, between(-9, -5))}); break;
      case 1: b.add("inductor", {x, y}, {std::pow(10, between(-4, 0))}); break;
      case 2: if (i < 5) b.add("sine", {x, y}, {between(1, 12), between(50, 2000), between(-3, 3)}); break;
      case 3: if (i < 5) b.add("square", {x, y}, {between(1, 12), between(-12, 0), between(50, 2000)}); break;
      case 4: b.add("battery", {x, y}, {between(1, 12), between(1, 50)}); break;
      default: b.add("contact", {x, y}, {}, pick(6) == 0); break;
      }
    }
    b.start(1e-4);
    if (!b.sim.solution().faults.empty()) continue;
    ++solved;
    for (int part = 1; part <= 3; ++part) {
      b.run(0.002 * part, [&](double) {
        const Solution &s = b.sim.solution();
        REQUIRE(s.faults.empty());
        std::vector<double> sum(b.nets), size(b.nets);
        std::vector<bool> open(b.nets, false); // a net with a current that is not known
        for (std::size_t p = 0; p < b.parts.size(); ++p)
          for (std::size_t pin = 0; pin < b.parts[p].nets.size(); ++pin) {
            const std::uint32_t net = b.parts[p].nets[pin];
            if (s.parts[p].currents.empty() || b.parts[p].type->id == "ground") {
              if (b.parts[p].type->id == "ground" || b.parts[p].setting != 0) open[net] = true;
              continue;
            }
            sum[net] += s.parts[p].currents[pin];
            size[net] += std::abs(s.parts[p].currents[pin]);
          }
        for (std::size_t net = 0; net < b.nets; ++net)
          if (!open[net]) REQUIRE_THAT(sum[net], WithinAbs(0, 1e-8 * size[net] + 1e-12));
      });
      for (Part &p : b.parts) // somebody plays with the switches
        if (p.type->id == "contact" && pick(3) == 0) p.setting = 1 - p.setting;
      CHECK_FALSE(b.apply());
      if (!b.sim.solution().faults.empty()) break;
    }
  }
  CHECK(solved > 60);
}

// The part with the fault has no equations, and the steps up to a jump of the wave
// must leave it alone.
TEST_CASE("a fault beside a square wave leaves the rest working", "[analog]") {
  for (const bool curved : {false, true})
    for (const Fault::Kind kind : {Fault::Kind::NoCurrentPath, Fault::Kind::ShortCircuit, Fault::Kind::MissingGround}) {
      CAPTURE(curved, static_cast<int>(kind));
      Bench b;
      b.add("ground", {0});
      b.add("square", {1, 0}, {5, 0, 10});
      b.add("resistor", {1, 2}, {1e3});
      const std::size_t store = b.add("capacitor", {2, 0}, {1e-6});
      b.add("square", {6, 0}, {5, 0, 7.3}), b.add("resistor", {6, 0}, {1e3}); // its jumps are between the steps
      if (curved) b.add("diode", {2, 3}, {0.7}), b.add("resistor", {3, 0}, {1e6});
      if (kind == Fault::Kind::NoCurrentPath) b.add("isource", {4, 0}, {1e-3});
      if (kind == Fault::Kind::ShortCircuit) b.add("vsource", {4, 0}, {9}), b.add("vsource", {4, 0}, {5});
      if (kind == Fault::Kind::MissingGround) b.add("vsource", {4, 5}, {9}), b.add("resistor", {4, 5}, {1e3});
      b.start(1e-3);
      REQUIRE(b.sim.solution().faults.size() == 1);
      CHECK(b.sim.solution().faults.front().kind == kind);
      double most = 0, least = 5;
      while (b.sim.step(0.3)) {
        const double volts = b.sim.solution().parts[store].voltage().value();
        most = std::max(most, volts), least = b.sim.time() > 0.1 ? std::min(least, volts) : least;
      }
      CHECK(b.sim.time() > 0.29);
      CHECK_THAT(most, WithinRel(5.0, 0.01));
      CHECK_THAT(least, WithinAbs(0, 0.01));
    }
}
