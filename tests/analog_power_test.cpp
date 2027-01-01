// SPDX-License-Identifier: GPL-3.0-or-later
// The crystal, Darlington pairs, controlled sources and the parts of power
// electronics, against the equations of the text books.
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

TEST_CASE("a Darlington pair multiplies the gains and needs two junction voltages", "[round2b]") {
  for (const bool pnp : {false, true}) {
    CAPTURE(pnp);
    const double sign = pnp ? -1 : 1;
    Bench b;
    b.add("isource", {1, 0}, {sign * 5e-6});
    b.add("vsource", {2, 0}, {sign * 10});
    const auto t = b.add(pnp ? "pdarlington" : "ndarlington", {1, 2, 0}, {1000, 5});
    b.start();
    CHECK_THAT(b.amps(t, 1), WithinRel(sign * 5e-3, 1e-3));
    CHECK(sign * b.volts(1) > 1.2);
    CHECK(sign * b.volts(1) < 1.5);
    CHECK_THAT(b.amps(t, 0), WithinRel(sign * 5e-6, 1e-3));
    CHECK_THAT(b.amps(t, 0) + b.amps(t, 1) + b.amps(t, 2), WithinAbs(0, 1e-9));
  }
}

TEST_CASE("the currents of a Darlington wired backwards still add up to nothing", "[round2b]") {
  Bench b;
  b.add("vsource", {1, 0}, {5});
  b.add("resistor", {1, 2}, {1000});
  const auto t = b.add("ndarlington", {2, 3, 4}, {1000, 5}); // base, collector, emitter
  b.add("resistor", {3, 0}, {100});
  b.add("resistor", {1, 4}, {100});
  b.start();
  CHECK_THAT(b.amps(t, 0) + b.amps(t, 1) + b.amps(t, 2), WithinAbs(0, 1e-9));
}

TEST_CASE("a circuit that Newton's method alone misses is found by turning up the sources", "[round2b]") {
  // Found by the random circuits: chips with their pins mixed up.
  Bench b;
  b.add("vsource", {1, 0}, {5});
  b.add("vsource", {2, 0}, {12});
  b.add("pjfet", {3, 3, 4}, {3, 0.01, 0.05}, 0.37);
  b.add("resistor", {3, 5}, {2100});
  b.add("w25q80", {4, 2, 0, 2, 5, 4}, {}, 0.22);
  b.add("resistor", {1, 4}, {8000});
  b.add("ntc", {1, 1}, {10000, 3950}, 0.33);
  b.add("resistor", {3, 6}, {4100});
  b.add("l298n", {4, 0, 0, 5, 6, 5, 6, 1, 4, 4, 3, 3, 0}, {}, 0.45);
  b.add("resistor", {1, 6}, {4200});
  b.add("reg1117", {6, 1, 5}, {}, 0.94);
  b.add("resistor", {2, 4}, {600});
  b.sim.setLongestStep(1e-3);
  b.sim.setCircuit(b.parts, b.nets);
  for (int step = 0; step < 40 && b.sim.step(0.02); ++step) {}
  CHECK(b.sim.solution().faults.empty());
}

TEST_CASE("the four controlled sources follow their input", "[round2b]") {
  Bench b;
  b.add("vsource", {1, 0}, {0.5});
  b.add("vcvs", {1, 0, 2, 0}, {10});
  b.add("resistor", {2, 0}, {1000});
  b.add("vccs", {1, 0, 3, 0}, {2e-3});
  b.add("resistor", {3, 0}, {1000});
  b.add("resistor", {1, 4}, {100}); // 5 mA into the two current inputs
  const auto h = b.add("ccvs", {4, 5, 6, 0}, {1000});
  b.add("resistor", {6, 0}, {1000});
  b.add("cccs", {5, 0, 7, 0}, {4});
  b.add("resistor", {7, 0}, {1000});
  b.start();
  CHECK_THAT(b.volts(2), WithinRel(5.0, 1e-4));
  CHECK_THAT(b.volts(3), WithinRel(1.0, 1e-4));
  const double current = b.amps(h, 0);
  CHECK_THAT(current, WithinRel(5e-3, 1e-3));
  CHECK_THAT(b.volts(6), WithinRel(current * 1000, 1e-4));
  CHECK_THAT(b.volts(7), WithinRel(current * 4 * 1000, 1e-4));
}

TEST_CASE("a crystal resonates in series and a little higher in parallel", "[round2b]") {
  Bench b;
  const auto in = b.add("sine", {1, 0}, {1, 1000, 0});
  b.add("crystal", {1, 2}, {1e6, 100, 20e-15, 5e-12});
  b.add("resistor", {2, 0}, {50});
  b.start();
  const double parallel = 1e6 * std::sqrt(1 + 20e-15 / 5e-12);
  const std::vector<double> at{1e6, parallel};
  const auto answer = b.sim.response(in, 2, 0, at);
  REQUIRE(answer.size() == 2);
  CHECK_THAT(std::abs(answer[0]), WithinRel(50.0 / 150, 0.01));
  CHECK(std::abs(answer[1]) < 0.002);
}

TEST_CASE("an SCR fires with a gate pulse and stays on until the current stops", "[round2b]") {
  Bench b;
  b.add("vsource", {1, 0}, {12});
  b.add("resistor", {1, 2}, {100});
  const auto line = b.add("contact", {2, 3}, {}, 1);
  const auto scr = b.add("scr", {3, 0, 4});    // anode, cathode, gate
  b.add("vsource", {5, 0}, {5});
  const auto key = b.add("contact", {5, 6}, {}, 0);
  b.add("resistor", {6, 4}, {470});
  b.start(1e-3);
  const auto set = [&](std::size_t part, double value, double until) {
    b.parts[part].setting = value;
    b.sim.setCircuit(b.parts, b.nets);
    b.run(until);
  };
  b.run(0.01);
  CHECK(std::abs(b.amps(scr, 0)) < 1e-4);
  set(key, 1, 0.02);
  CHECK(b.amps(scr, 0) > 0.09);
  set(key, 0, 0.03);
  CHECK(b.amps(scr, 0) > 0.09); // latched
  set(line, 0, 0.04);
  set(line, 1, 0.05);
  CHECK(std::abs(b.amps(scr, 0)) < 1e-4);
}

TEST_CASE("an SCR with too little load lets go with the gate, and blocks backwards", "[round2b]") {
  for (const double supply : {12.0, -12.0}) {
    CAPTURE(supply);
    Bench b;
    b.add("vsource", {1, 0}, {supply});
    b.add("resistor", {1, 3}, {supply > 0 ? 10e3 : 100.0});
    const auto scr = b.add("scr", {3, 0, 4});
    b.add("vsource", {5, 0}, {5});
    const auto key = b.add("contact", {5, 6}, {}, 1);
    b.add("resistor", {6, 4}, {470});
    b.start(1e-3);
    b.run(0.01);
    if (supply < 0) CHECK(std::abs(b.amps(scr, 0)) < 1e-4);
    else CHECK(b.amps(scr, 0) > 0.8e-3);
    b.parts[key].setting = 0;
    b.sim.setCircuit(b.parts, b.nets);
    b.run(0.02);
    CHECK(std::abs(b.amps(scr, 0)) < 1e-4);
  }
}

TEST_CASE("a triac conducts both ways and lets go at each zero crossing", "[round2b]") {
  Bench b;
  b.add("sine", {1, 0}, {24, 50, 0});
  b.add("resistor", {1, 2}, {100});
  const auto triac = b.add("triac", {2, 0, 3}); // MT2, MT1, gate
  b.add("resistor", {2, 4}, {220});
  const auto key = b.add("contact", {4, 3}, {}, 1);
  b.start(1e-3);
  double most = 0, least = 0;
  b.run(0.06, [&](double) { most = std::max(most, b.amps(triac, 0)), least = std::min(least, b.amps(triac, 0)); });
  CHECK(most > 0.18);
  CHECK(least < -0.18);
  b.parts[key].setting = 0;
  b.sim.setCircuit(b.parts, b.nets);
  double after = 0;
  b.run(0.12, [&](double time) {
    if (time > 0.08) after = std::max(after, std::abs(b.amps(triac, 0)));
  });
  CHECK(after < 1e-3);
}

TEST_CASE("a diac blocks below its breakover voltage and conducts above it", "[round2b]") {
  for (const double volts : {25.0, 40.0, -40.0}) {
    CAPTURE(volts);
    Bench b;
    b.add("vsource", {1, 0}, {volts});
    b.add("resistor", {1, 2}, {1000});
    const auto d = b.add("diac", {2, 0}, {32, 2e-3, 1});
    b.start(1e-3);
    b.run(0.01);
    if (std::abs(volts) < 32) CHECK(std::abs(b.amps(d, 0)) < 1e-4);
    else CHECK(std::abs(b.amps(d, 0)) > 0.03);
  }
}

TEST_CASE("an IGBT is switched by its gate voltage and takes no gate current", "[round2b]") {
  for (const double gate : {0.0, 15.0}) {
    CAPTURE(gate);
    Bench b;
    b.add("vsource", {1, 0}, {100});
    b.add("vsource", {3, 0}, {gate});
    b.add("resistor", {1, 2}, {100});
    const auto t = b.add("igbt", {3, 2, 0}); // gate, collector, emitter
    b.start();
    CHECK_THAT(b.amps(t, 0), WithinAbs(0, 1e-8));
    if (gate == 0) CHECK(b.amps(t, 1) < 1e-6);
    else {
      CHECK(b.volts(2) < 3);
      CHECK(b.volts(2) > 0.6);
    }
  }
}

TEST_CASE("a unijunction transistor makes the classic relaxation oscillator", "[round2b]") {
  Bench b;
  b.add("vsource", {1, 0}, {12});
  b.add("resistor", {1, 2}, {100e3});
  b.add("capacitor", {2, 0}, {100e-9});
  b.add("ujt", {2, 0, 1}, {0.63}); // emitter, base 1, base 2
  b.start(1e-3);
  double highest = 0;
  const auto e = b.edges(2, 5, 0.08);
  REQUIRE(e.up.size() >= 4);
  const double period = e.up[3] - e.up[2];
  CHECK_THAT(period, WithinRel(100e3 * 100e-9 * std::log(1 / (1 - (0.63 + 0.65 / 12))), 0.1));
  b.run(0.1, [&](double) { highest = std::max(highest, b.volts(2)); });
  CHECK_THAT(highest, WithinRel(0.63 * 12 + 0.65, 0.05));
}

// Two of the random circuits of analog_parts_test.cpp. Their voltages were found
// with separate equations at 50 digits. No real part would stand them, but the
// teaching models know no other limit.
TEST_CASE("a balance that is far away is found in shorter steps", "[round2b]") {
  Bench b;
  b.add("vsource", {1, 0}, {5});
  b.add("vsource", {2, 0}, {12});
  b.add("opamp", {6, 4, 2, 3, 0}, {}, 0.59);
  b.add("resistor", {4, 3}, {2600});
  b.add("ccvs", {4, 1, 5, 6}, {1000}, 0.3);
  b.add("resistor", {2, 5}, {4100});
  b.add("l298n", {3, 2, 2, 5, 2, 2, 6, 0, 5, 6, 5, 3, 5}, {}, 0.63);
  b.add("resistor", {4, 4}, {8000});
  b.add("modbussensor", {5, 4, 1, 0}, {1}, 0.1);
  b.add("resistor", {5, 3}, {9300});
  b.add("bme280", {2, 1, 4, 3}, {0}, 0.79);
  b.add("resistor", {5, 5}, {2500});
  b.start(1e-3);
  CHECK_THAT(b.volts(3), WithinRel(50.158349, 1e-6));
  CHECK_THAT(b.volts(4), WithinRel(5.0663328, 1e-6));
  CHECK_THAT(b.volts(5), WithinRel(2188.2182, 1e-6));
  CHECK_THAT(b.volts(6), WithinRel(-3782.5495, 1e-6));
}

// The only balance of this one is like a ball on the tip of a hill.
TEST_CASE("a balance that cannot last is not shown", "[round2b]") {
  Bench b;
  b.add("vsource", {1, 0}, {5});
  b.add("vsource", {2, 0}, {12});
  b.add("lcd2004p", {2, 5, 6, 1, 0, 4, 1, 5, 4, 3, 0, 2, 1, 3, 2, 5}, {}, 0.01);
  b.add("resistor", {0, 3}, {3600});
  b.add("cccs", {1, 3, 1, 5}, {10}, 0.74);
  b.add("resistor", {6, 3}, {5000});
  b.add("tsl2561", {2, 5, 4, 6}, {0}, 0.56);
  b.add("resistor", {4, 3}, {7300});
  b.add("mhz19", {1, 3, 5, 2, 2}, {}, 0.74);
  b.add("resistor", {4, 4}, {3200});
  b.add("aht20", {5, 3, 2, 4}, {}, 1);
  b.add("resistor", {1, 4}, {7800});
  b.sim.setLongestStep(1e-3);
  b.sim.setCircuit(b.parts, b.nets);
  REQUIRE(b.sim.solution().faults.size() == 1);
  CHECK(b.sim.solution().faults.front().kind == Fault::Kind::Unsolvable);
  CHECK_FALSE(b.sim.solution().voltages.at(4).has_value());
}

// Without a cell everything is at 0 V, and a current is the difference of two equal
// numbers: what rounding leaves of it is no reason to go on looking. With a cell the
// real chip takes less than 2 uA from it, which counts for months on a battery.
TEST_CASE("a charger without an input is at rest and leaves the cell alone", "[round2b]") {
  for (const double amperes : {0.1, 0.5, 1.0, 3.0})
    for (const double input : {0.0, 3.0, kNaN}) { // the last one is open
      CAPTURE(amperes, input);
      const std::uint32_t in = input == 0 ? 0 : 2;
      Bench empty;
      empty.add("tp4056", {in, 0, Part::kOpen, Part::kOpen}, {amperes});
      if (input == 3) empty.add("battery", {in, 0}, {3, 0});
      empty.start();

      Bench b;
      b.add("tp4056", {in, 0, 1, Part::kOpen}, {amperes});
      if (input == 3) b.add("battery", {in, 0}, {3, 0});
      const std::size_t cell = b.add("battery", {1, 0}, {3.7, 0.1});
      b.start();
      CHECK(std::abs(b.amps(cell)) < 2e-6);
      CHECK_THAT(b.volts(1), WithinAbs(3.7, 1e-6));
    }
}
