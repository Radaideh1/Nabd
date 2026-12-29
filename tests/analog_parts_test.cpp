// SPDX-License-Identifier: GPL-3.0-or-later
// Sensors, outputs, switches and analog chips.
#include "analog/solver.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>
#include <map>
#include <random>

using namespace analog;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr std::uint32_t kOpen = Part::kOpen;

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

// Resistance of a sensor with two pins.
double ohms(const char *type, double setting, std::vector<double> values = {}) {
  Bench b;
  b.add("isource", {1, 0}, {1e-3});
  b.add(type, {1, 0}, std::move(values), setting);
  b.start();
  return b.volts(1) / 1e-3;
}

// Output of a sensor with a supply.
double output(const char *type, double supply, double setting) {
  Bench b;
  b.add("vsource", {1, 0}, {supply});
  b.add(type, {1, 2, 0}, {}, setting);
  b.start();
  return b.volts(2);
}

} // namespace

TEST_CASE("sensors change their resistance") {
  // Light goes from 1 to 10,000 lx in equal ratios.
  CHECK_THAT(ohms("photoresistor", 0.25), WithinRel(10e3, 1e-6));
  CHECK_THAT(ohms("photoresistor", 0.75), WithinRel(10e3 * std::pow(100, -0.7), 1e-6));
  // 0 to 100 °C, with the equation of the B value.
  CHECK_THAT(ohms("ntc", 0.25), WithinRel(10e3, 1e-6));
  CHECK_THAT(ohms("ntc", 0.5), WithinRel(3588, 0.001));
  CHECK_THAT(ohms("ntc", 0), WithinRel(33.6e3, 0.005));
  CHECK_THAT(ohms("ptc", 0.6), WithinRel(100, 1e-6));
  CHECK_THAT(ohms("ptc", 0.8), WithinRel(10e3, 1e-6));
  CHECK_THAT(ohms("force", 1.0 / 3), WithinRel(10e3, 1e-6)); // 1 N
  CHECK(ohms("force", 1) < 200);
  CHECK_THAT(ohms("flex", 0), WithinRel(25e3, 1e-6));
  CHECK_THAT(ohms("flex", 0.5), WithinRel(62.5e3, 1e-6));
}

TEST_CASE("sensors with a supply give a voltage") {
  CHECK_THAT(output("lm35", 5, 0.25), WithinAbs(0.25, 1e-4)); // 10 mV for each degree
  CHECK_THAT(output("lm35", 5, 1), WithinAbs(1, 1e-4));
  CHECK_THAT(output("tmp36", 3.3, 0.65), WithinAbs(0.75, 1e-4)); // 25 °C
  CHECK_THAT(output("tmp36", 3.3, 0), WithinAbs(0.1, 1e-4));
  CHECK_THAT(output("moisture", 5, 0), WithinAbs(3, 1e-3));
  CHECK_THAT(output("moisture", 5, 1), WithinAbs(1.2, 1e-3));
  CHECK_THAT(output("waterlevel", 5, 0.5), WithinAbs(1.5, 1e-3));
  CHECK_THAT(output("rain", 5, 0), WithinRel(5 / 1.01, 1e-6));
  CHECK_THAT(output("rain", 5, 1), WithinRel(5.0 / 11, 1e-6));
  CHECK_THAT(output("gas", 5, 2.0 / 3), WithinRel(2.5, 1e-6)); // 1000 ppm
  CHECK(output("gas", 5, 1) > output("gas", 5, 0) + 2);
  CHECK_THAT(output("motion", 5, 1), WithinAbs(3.3, 1e-3));
  CHECK_THAT(output("motion", 5, 0), WithinAbs(0, 1e-3));
  CHECK(output("touch", 5, 1) > 4.99);
  CHECK(output("touch", 5, 0) < 0.01);
  for (const char *type : {"lm35", "tmp36", "moisture", "waterlevel", "motion"}) {
    CAPTURE(type);
    CHECK_THAT(output(type, 0, 1), WithinAbs(0, 0.01)); // nothing comes from nothing
  }

  // A load that the output can carry changes nothing.
  Bench b;
  b.add("vsource", {1, 0}, {5});
  const auto sensor = b.add("lm35", {1, 2, 0}, {}, 0.5);
  b.add("resistor", {2, 0}, {1000});
  b.start();
  CHECK_THAT(b.volts(2), WithinAbs(0.5, 1e-4));
  CHECK_THAT(b.amps(sensor, 1), WithinRel(-0.5e-3, 1e-3));
  CHECK_THAT(b.amps(sensor, 0) + b.amps(sensor, 1) + b.amps(sensor, 2), WithinAbs(0, 1e-9));
}

TEST_CASE("light drives a current") {
  for (const auto &[type, amperes] : {std::pair("phototransistor", 2e-3), std::pair("photodiode", 75e-6)}) {
    CAPTURE(type);
    Bench b;
    b.add("vsource", {1, 0}, {5});
    b.add("resistor", {1, 2}, {1000});
    const bool diode = type == std::string("photodiode"); // is used in reverse
    b.add(type, diode ? std::vector<std::uint32_t>{0, 2} : std::vector<std::uint32_t>{2, 0}, {}, 0.75);
    b.start();
    CHECK_THAT(b.volts(2), WithinAbs(5 - 1000 * amperes, 0.01));
  }
  Bench cell; // without a source, a photo diode is a small solar cell
  cell.add("photodiode", {1, 0}, {}, 0.75);
  cell.start();
  CHECK_THAT(cell.volts(1), WithinAbs(0.7 + 0.02585 * std::log(75e-6 / 0.01), 0.02));
}

TEST_CASE("a microphone gives the voltage of its data sheet") {
  Bench b;
  b.add("vsource", {1, 0}, {5});
  b.add("resistor", {1, 2}, {2200});
  b.add("microphone", {2, 0}, {1000}, (94.0 - 40) / 80);
  b.start();
  double low = 9, high = 0;
  b.run(0.01, [&](double) { low = std::min(low, b.volts(2)), high = std::max(high, b.volts(2)); });
  CHECK_THAT((high + low) / 2, WithinAbs(5 - 0.66, 0.02));
  CHECK_THAT((high - low) / 2, WithinRel(0.008 * std::sqrt(2.0), 0.03));
}

TEST_CASE("switching sensors, buttons and the changeover switch") {
  for (const char *type : {"reed", "tilt", "vibration", "pushcontact"}) {
    CAPTURE(type);
    for (const bool on : {false, true}) {
      Bench b;
      b.add("vsource", {1, 0}, {5});
      b.add("resistor", {1, 2}, {1000});
      b.add(type, {2, 0}, {}, on);
      b.start();
      CHECK_THAT(b.volts(2), WithinAbs(on ? 0 : 5, 1e-9));
    }
  }
  for (const bool on : {false, true}) {
    Bench hall;
    hall.add("vsource", {1, 0}, {5});
    hall.add("resistor", {1, 2}, {10e3});
    hall.add("hall", {1, 2, 0}, {}, on);
    hall.start();
    CHECK_THAT(hall.volts(2), WithinAbs(on ? 0 : 5, 0.01));

    Bench change;
    change.add("vsource", {1, 0}, {5});
    change.add("changeover", {1, 2, 3}, {}, on);
    change.add("resistor", {2, 0}, {1000});
    change.add("resistor", {3, 0}, {1000});
    change.start();
    CHECK_THAT(change.volts(2), WithinAbs(on ? 5 : 0, 1e-9));
    CHECK_THAT(change.volts(3), WithinAbs(on ? 0 : 5, 1e-9));
  }
}

TEST_CASE("an op-amp as follower, amplifier and adder") {
  const auto supply = [](Bench &b, double high, double low) {
    b.add("vsource", {8, 0}, {high});
    b.add("vsource", {9, 0}, {low});
  };
  for (const double in : {-8.0, -1.0, 0.0, 1e-3, 2.5, 7.0}) {
    CAPTURE(in);
    Bench b;
    supply(b, 12, -12);
    b.add("vsource", {1, 0}, {in});
    const auto chip = b.add("opamp", {1, 2, 2, 8, 9});
    b.add("resistor", {2, 0}, {2000});
    b.start();
    CHECK_THAT(b.volts(2), WithinAbs(in, 2e-4));
    double sum = 0;
    for (std::size_t pin = 0; pin < 5; ++pin) sum += b.amps(chip, pin);
    CHECK_THAT(sum, WithinAbs(0, 1e-9));
    CHECK(std::abs(b.amps(chip, 0)) < 1e-9);
  }
  for (const double in : {-0.5, 0.01, 0.8}) {
    Bench plus; // 1 + 90k / 10k
    supply(plus, 12, -12);
    plus.add("vsource", {1, 0}, {in});
    plus.add("opamp", {1, 2, 3, 8, 9});
    plus.add("resistor", {3, 2}, {90e3});
    plus.add("resistor", {2, 0}, {10e3});
    plus.start();
    CHECK_THAT(plus.volts(3), WithinAbs(10 * in, 2.5e-4)); // the gain is not endless

    Bench minus; // - (47k / 10k) * (in + 0.1 V)
    supply(minus, 12, -12);
    minus.add("vsource", {1, 0}, {in});
    minus.add("vsource", {4, 0}, {0.1});
    minus.add("opamp", {0, 2, 3, 8, 9});
    minus.add("resistor", {1, 2}, {10e3});
    minus.add("resistor", {4, 2}, {10e3});
    minus.add("resistor", {3, 2}, {47e3});
    minus.start();
    CHECK_THAT(minus.volts(3), WithinAbs(-4.7 * (in + 0.1), 2.5e-4));
  }
  Bench b; // with one supply it stops 1.5 V below it, and at ground
  b.add("vsource", {8, 0}, {5});
  b.add("vsource", {1, 0}, {1});
  b.add("opamp", {1, 0, 2, 8, 0});
  b.add("opamp", {0, 1, 3, 8, 0});
  b.add("resistor", {2, 0}, {10e3});
  b.add("resistor", {3, 0}, {10e3});
  b.start();
  CHECK_THAT(b.volts(2), WithinAbs(3.5, 0.2));
  CHECK_THAT(b.volts(3), WithinAbs(0, 0.1));
}

TEST_CASE("an integrator with an op-amp") {
  Bench b;
  b.add("vsource", {8, 0}, {12});
  b.add("vsource", {9, 0}, {-12});
  b.add("vsource", {1, 0}, {-1});
  b.add("resistor", {1, 2}, {10e3});
  b.add("capacitor", {3, 2}, {1e-6});
  b.add("opamp", {0, 2, 3, 8, 9});
  b.start(1e-3);
  b.run(0.05);
  CHECK_THAT(b.volts(3), WithinRel(b.sim.time() / 0.01, 2e-3)); // 1 V in R * C
}

TEST_CASE("a comparator switches, and keeps its state with feedback") {
  const auto out = [](double plus, double minus) {
    Bench b;
    b.add("vsource", {8, 0}, {5});
    b.add("vsource", {1, 0}, {plus});
    b.add("vsource", {2, 0}, {minus});
    b.add("comparator", {1, 2, 3, 8, 0});
    b.add("resistor", {8, 3}, {10e3});
    b.start();
    return b.volts(3);
  };
  CHECK_THAT(out(2.501, 2.5), WithinAbs(5, 0.01));
  CHECK(out(2.499, 2.5) < 0.1);
  CHECK(out(0, 3) < 0.1);

  // Schmitt trigger: 10k from the input to In+, 100k from the output.
  Bench b;
  b.add("vsource", {8, 0}, {5});
  b.add("vsource", {4, 0}, {2.5});
  const auto source = b.add("vsource", {1, 0}, {0});
  b.add("resistor", {1, 2}, {10e3});
  b.add("resistor", {2, 3}, {100e3});
  b.add("resistor", {8, 3}, {1e3});
  b.add("comparator", {2, 4, 3, 8, 0});
  b.start();
  double rises = 0, falls = 0;
  const auto sweep = [&](double from, double to, double &at) {
    const bool before = b.volts(3) > 2.5;
    for (int i = 0; i <= 500; ++i) {
      b.parts[source].values[0] = from + (to - from) * i / 500;
      b.sim.setCircuit(b.parts, b.nets);
      REQUIRE(b.sim.solution().faults.empty());
      if ((b.volts(3) > 2.5) != before && at == 0) at = b.parts[source].values[0];
    }
  };
  sweep(0, 5, rises);
  sweep(5, 0, falls);
  CHECK_THAT(rises, WithinAbs(2.5 * 1.1, 0.03)); // the output is at 0
  CHECK_THAT(falls, WithinAbs(2.5 * 1.1 - 0.5, 0.03)); // and at 5 V
}

TEST_CASE("an optocoupler passes the signal but no current between its sides") {
  for (const bool ownGround : {true, false}) {
    CAPTURE(ownGround);
    Bench b;
    b.add("vsource", {1, 0}, {5});
    b.add("resistor", {1, 2}, {1000});
    const auto chip = b.add("optocoupler", {2, 0, 4, 5});
    b.add("vsource", {6, 5}, {12});
    b.add("resistor", {6, 4}, {500});
    if (ownGround) b.add("ground", {5});
    b.start();
    const double led = b.amps(chip, 0);
    CHECK_THAT(led, WithinRel((5 - 1.15) / 1000, 0.03));
    CHECK_THAT(b.amps(chip, 2), WithinRel(led, 0.01)); // 100 %
    CHECK_THAT(b.amps(chip, 0), WithinRel(-b.amps(chip, 1), 1e-6));
    CHECK_THAT(b.volts(4) - b.volts(5), WithinAbs(12 - 500 * led, 0.05));
  }
}

TEST_CASE("a Darlington driver switches a coil and protects itself") {
  Bench b;
  b.add("vsource", {1, 0}, {5});
  b.add("vsource", {2, 0}, {12});
  const auto coil = b.add("inductor", {4, 3}, {0.05});
  b.add("resistor", {2, 4}, {60});
  std::vector<std::uint32_t> pins(16, kOpen);
  pins[0] = 1, pins[7] = 0, pins[8] = 2, pins[15] = 3;
  const auto chip = b.add("uln2003", pins);
  b.start(1e-3);
  b.run(0.01);
  CHECK_THAT(b.volts(3), WithinAbs(0.85, 0.2));
  CHECK_THAT(b.amps(coil), WithinRel(11.15 / 60, 0.03));
  CHECK_THAT(b.amps(chip, 0), WithinRel(1.35e-3, 0.1)); // the data sheet: 0.93 to 1.35 mA at 3.85 to 5 V
  b.parts[1].values[0] = 0;
  b.sim.setCircuit(b.parts, b.nets);
  double highest = 0;
  highest = b.volts(3);
  b.run(b.sim.time() + 0.01, [&](double) { highest = std::max(highest, b.volts(3)); });
  CHECK_THAT(highest, WithinAbs(12.8, 0.3)); // the diode
  CHECK(std::abs(b.amps(coil)) < 1e-3);
}

TEST_CASE("voltage regulators") {
  const auto run = [](const char *type, double in, double load) {
    Bench b;
    b.add("vsource", {1, 0}, {in});
    const auto chip = b.add(type, {1, 2, 0});
    b.add("resistor", {2, 0}, {load});
    b.start();
    CHECK(b.amps(chip, 1) <= 1e-9); // it never takes current in
    return b.volts(2);
  };
  CHECK_THAT(run("reg7805", 9, 10), WithinAbs(5, 0.001));
  CHECK_THAT(run("reg7805", 30, 1000), WithinAbs(5, 0.001));
  CHECK_THAT(run("reg7812", 15, 20), WithinAbs(12, 0.001));
  CHECK_THAT(run("reg1117", 5, 10), WithinAbs(3.3, 0.001));
  CHECK_THAT(run("reg7805", 6, 100), WithinAbs(4, 0.3)); // too little for it
  CHECK_THAT(run("reg7805", 0, 100), WithinAbs(0, 0.01));
  Bench b; // 1.25 V * (1 + R2 / R1)
  b.add("vsource", {1, 0}, {12});
  b.add("reg317", {1, 2, 3});
  b.add("resistor", {2, 3}, {240});
  b.add("resistor", {3, 0}, {720});
  b.add("resistor", {2, 0}, {50});
  b.start();
  CHECK_THAT(b.volts(2), WithinRel(5, 0.01));
}

TEST_CASE("a motor turns, slows down under load and drives back") {
  const auto rpm = [](const Bench &b, std::size_t motor) { return *b.parts[motor].type->reading(b.parts[motor], b.sim.solution().parts[motor]); };
  Bench b;
  b.add("vsource", {1, 0}, {6});
  const auto motor = b.add("motor", {1, 0});
  b.start(1e-2);
  CHECK_THAT(rpm(b, motor), WithinAbs(0, 1e-9));
  double most = 0;
  b.run(1, [&](double) { most = std::max(most, b.amps(motor)); });
  CHECK_THAT(rpm(b, motor), WithinRel(200, 0.001));
  CHECK_THAT(b.amps(motor), WithinRel(0.08, 0.001)); // a tenth
  CHECK_THAT(most, WithinRel(0.8, 0.05));            // at the start, as if held
  b.parts[motor].setting = 1;
  b.sim.setCircuit(b.parts, b.nets);
  b.run(2);
  CHECK(rpm(b, motor) < 10);
  CHECK_THAT(b.amps(motor), WithinRel(0.8, 0.05));
  b.parts[1].values[0] = -6;
  b.parts[motor].setting = 0;
  b.sim.setCircuit(b.parts, b.nets);
  b.run(3);
  CHECK_THAT(rpm(b, motor), WithinRel(-200, 0.001));
}

TEST_CASE("a relay pulls, holds and lets go") {
  Bench b;
  b.add("vsource", {1, 0}, {0});
  const auto relay = b.add("relay", {1, 0, 2, 3, 4});
  b.add("vsource", {2, 0}, {12});
  b.add("resistor", {3, 0}, {100});
  b.add("resistor", {4, 0}, {100});
  b.start(1e-3);
  const auto at = [&](double volts) {
    b.parts[1].values[0] = volts;
    b.sim.setCircuit(b.parts, b.nets);
    b.run(b.sim.time() + 0.1);
    const bool on = b.sim.solution().parts[relay].moved;
    CHECK_THAT(b.volts(3), WithinAbs(on ? 12 : 0, 0.01));
    CHECK_THAT(b.volts(4), WithinAbs(on ? 0 : 12, 0.01));
    return on;
  };
  CHECK_FALSE(at(0));
  CHECK_FALSE(at(3.4));
  CHECK(at(3.6));
  CHECK(at(1.1));
  CHECK_FALSE(at(0.9));
  CHECK(at(-5)); // the direction does not matter

  // The current of the coil rises with L / R = 4 ms to 70 %.
  b.parts[1].values[0] = 0;
  b.sim.setCircuit(b.parts, b.nets);
  b.run(b.sim.time() + 0.1);
  const double start = b.sim.time();
  b.parts[1].values[0] = 5;
  b.sim.setCircuit(b.parts, b.nets);
  double pulled = 0;
  b.run(start + 0.1, [&](double time) {
    if (pulled == 0 && b.sim.solution().parts[relay].moved) pulled = time - start;
  });
  CHECK_THAT(pulled, WithinRel(-4e-3 * std::log(0.3), 0.01));
  b.sim.restart();
  CHECK_FALSE(b.sim.solution().parts[relay].moved);
}

TEST_CASE("a relay that switches itself off buzzes and does not hang") {
  Bench b;
  b.add("vsource", {1, 0}, {5});
  const auto relay = b.add("relay", {2, 0, 1, kOpen, 2});
  b.add("diode", {0, 2});
  b.start(1e-3);
  int changes = 0;
  bool last = false;
  const int steps = b.run(1, [&](double) {
    const bool now = b.sim.solution().parts[relay].moved;
    changes += now != last;
    last = now;
  });
  CHECK(changes > 50);
  CHECK(steps < 100'000);
}

TEST_CASE("a fuse melts with the square of the current") {
  const auto melts = [](double times, bool wave = false) {
    Bench b;
    b.add("fuse", {1, 2}, {0.5});
    wave ? b.add("sine", {1, 0}, {10 * times * std::sqrt(2.0), 50, 0}) : b.add("vsource", {1, 0}, {10 * times});
    b.add("resistor", {2, 0}, {20 - 0.2 - 0.002});
    b.start(1e-3);
    double at = 0;
    b.run(2, [&](double time) {
      if (at == 0 && b.sim.solution().parts[1].moved) at = time;
    });
    if (at > 0) CHECK(std::abs(b.volts(2)) < 1e-6);
    b.sim.restart();
    CHECK_FALSE(b.sim.solution().parts[1].moved); // a new one
    return at;
  };
  CHECK(melts(1) == 0);
  CHECK(melts(1.2) == 0);
  for (const double times : {1.5, 2.0, 5.0, 10.0}) {
    CAPTURE(times);
    // Heat rises to times^2 with a time constant of 0.1 s and melts it at 1.5.
    CHECK_THAT(melts(times), WithinRel(-0.1 * std::log(1 - 1.5 / (times * times)), 0.02));
  }
  CHECK(melts(1.1, true) == 0);
  CHECK_THAT(melts(3, true), WithinRel(-0.1 * std::log(1 - 1.5 / 9), 0.35)); // within half a wave
}

TEST_CASE("lamp, buzzer, solenoid and colors") {
  Bench b;
  b.add("vsource", {1, 0}, {12});
  const auto lamp = b.add("lamp", {1, 0});
  const auto coil = b.add("solenoid", {1, 0});
  b.add("vsource", {2, 0}, {5});
  const auto buzzer = b.add("buzzer", {2, 0});
  b.add("resistor", {2, 3}, {150});
  b.add("resistor", {2, 4}, {100});
  const auto rgb = b.add("rgbled", {3, 4, kOpen, 0});
  b.start(1e-3);
  b.run(0.1);
  CHECK_THAT(b.power(lamp), WithinRel(5, 1e-9));
  CHECK_THAT(b.amps(coil), WithinRel(0.5, 1e-3));
  CHECK_THAT(b.amps(buzzer), WithinRel(0.025, 1e-9));
  CHECK_THAT(b.amps(rgb, 0), WithinRel(0.02, 0.05));
  CHECK_THAT(b.amps(rgb, 1), WithinRel(0.02, 0.08));
  CHECK_THAT(b.amps(rgb, 2), WithinAbs(0, 1e-9));
}

TEST_CASE("a light sensor with a comparator switches a lamp through a relay") {
  Bench b;
  b.add("vsource", {1, 0}, {5});
  const auto sensor = b.add("photoresistor", {2, 0}, {}, 0.8); // bright
  b.add("resistor", {1, 2}, {10e3});
  b.add("resistor", {1, 3}, {10e3});
  b.add("resistor", {3, 0}, {10e3});
  b.add("comparator", {2, 3, 4, 1, 0});
  b.add("resistor", {1, 4}, {1e3});
  b.add("resistor", {4, 5}, {1e3});
  b.add("npn", {5, 6, 0});
  const auto relay = b.add("relay", {1, 6, 7, 8, kOpen});
  b.add("diode", {6, 1});
  b.add("vsource", {7, 0}, {12});
  const auto lamp = b.add("lamp", {8, 0});
  b.start(1e-3);
  b.run(0.1);
  CHECK(b.power(lamp) < 1e-9);
  b.parts[sensor].setting = 0.05; // dark
  b.sim.setCircuit(b.parts, b.nets);
  b.run(0.2);
  CHECK(b.sim.solution().parts[relay].moved);
  CHECK_THAT(b.power(lamp), WithinRel(5, 0.01));
  b.parts[sensor].setting = 0.8;
  b.sim.setCircuit(b.parts, b.nets);
  b.run(0.3);
  CHECK(b.power(lamp) < 1e-9);
}

TEST_CASE("a part alone or half connected is no fault") {
  for (const PartType &type : partTypes()) {
    if (!type.needsSupply && type.setting == Setting::None && type.pins < 3) continue;
    for (const double setting : {0.0, 0.5, 1.0})
      for (int wiring = 0; wiring < (type.pins == 0 ? 1 : 4); ++wiring) {
        CAPTURE(type.id, setting, wiring);
        Bench b;
        std::vector<std::uint32_t> pins(type.pins, kOpen);
        if (wiring >= 1) pins[0] = 1;
        if (wiring >= 2) pins.back() = 2;
        if (wiring == 3) pins[1] = 0;
        if (wiring >= 1) b.add("resistor", {1, 3}, {1000});
        b.nets = std::max(b.nets, 1u);
        std::vector<double> values;
        for (const Parameter &p : type.parameters) values.push_back(p.standard);
        b.parts.push_back({&type, values, setting, pins});
        for (const std::uint32_t net : pins)
          if (net != kOpen) b.nets = std::max(b.nets, net + 1);
        b.start(1e-3);
        for (int i = 0; i < 20 && b.sim.step(0.01); ++i) {}
        CHECK(b.sim.solution().faults.empty());
      }
  }
}

TEST_CASE("a regulator with its pins mixed up gives no voltage from nowhere") {
  // Found by the random circuits below: a hundred million volts at net 4.
  for (int percent = 0; percent <= 100; ++percent) {
    CAPTURE(percent);
    Bench b;
    b.add("vsource", {1, 0}, {5});
    b.add("vsource", {2, 0}, {12});
    b.add("bmp280", {5, 5, 3, 5});
    b.add("resistor", {0, 6}, {9300});
    b.add("force", {5, 2}, {}, percent / 100.0);
    b.add("resistor", {4, 6}, {5000});
    b.add("resistor", {1, 4}, {1000});
    b.add("nema17", {6, 5, 5, 3});
    b.add("resistor", {1, 4}, {2800});
    b.add("reg1117", {0, 4, 6});
    b.sim.setLongestStep(1e-3);
    b.sim.setCircuit(b.parts, b.nets);
    if (!b.sim.solution().faults.empty()) continue; // a message is right, too
    for (const std::uint32_t net : {4u, 5u, 6u}) CHECK(std::abs(b.volts(net)) < 12.1);
  }
}

TEST_CASE("Kirchhoff's laws hold in random circuits with these parts") {
  const std::map<std::string_view, std::vector<std::uint32_t>> kGrounds{
      {"esp32", {13, 28}}, {"esp32s3", {21, 22, 42, 43}}, {"esp32c3", {0, 5, 7, 11, 14, 15, 18, 21, 26, 29}}, {"esp32c3mini", {6}}, {"esp32c6", {14, 16, 27, 30}}, {"esp32s2", {20, 21}}};
  std::mt19937 random(11);
  std::vector<const PartType *> types;
  for (const PartType &type : partTypes())
    if (type.id != "ground" && type.id != "isource" && type.id != "ammeter" && type.id != "uln2003") types.push_back(&type);
  int solved = 0, circuits = 0;
  for (int round = 0; round < 400; ++round) {
    CAPTURE(round);
    Bench b;
    b.nets = 7;
    b.add("vsource", {1, 0}, {5});
    b.add("vsource", {2, 0}, {12});
    const auto pick = [&random](std::size_t count) { return static_cast<std::uint32_t>(random() % count); };
    for (int i = 0; i < 5; ++i) {
      const PartType *type = types[pick(types.size())];
      std::vector<double> values;
      for (const Parameter &p : type->parameters) values.push_back(p.standard);
      std::vector<std::uint32_t> pins;
      for (std::uint32_t pin = 0; pin < type->pins; ++pin) pins.push_back(pick(7));
      if (const auto grounds = kGrounds.find(type->id); grounds != kGrounds.end())
        for (const std::uint32_t pin : grounds->second) pins[pin] = 0; // they are like the ground symbol
      b.parts.push_back({type, std::move(values), pick(101) / 100.0, std::move(pins)});
      b.add("resistor", {pick(7), 3 + pick(4)}, {100.0 * (1 + pick(100))});
    }
    b.sim.setLongestStep(1e-3);
    b.sim.setCircuit(b.parts, b.nets);
    for (int step = 0; step < 40 && b.sim.step(0.02); ++step) {}
    const Solution &s = b.sim.solution();
    const bool shorted = std::any_of(s.faults.begin(), s.faults.end(), [](const Fault &f) { return f.kind != Fault::Kind::Unsolvable; });
    if (shorted) continue; // two sources together
    ++circuits;
    if (!s.faults.empty()) continue;
    ++solved;
    std::vector<double> sums(b.nets, 0.0), sizes(b.nets, 0.0);
    std::vector<bool> known(b.nets, true);
    known[0] = false; // the ground symbol does not tell its current
    for (std::size_t p = 1; p < b.parts.size(); ++p)
      for (std::size_t pin = 0; pin < b.parts[p].nets.size(); ++pin) {
        const std::uint32_t net = b.parts[p].nets[pin];
        if (s.parts[p].currents.empty()) known[net] = false;
        else sums[net] += s.parts[p].currents[pin], sizes[net] += std::abs(s.parts[p].currents[pin]);
      }
    for (std::uint32_t net = 0; net < b.nets; ++net) {
      CAPTURE(net, sizes[net]);
      if (known[net]) CHECK(std::abs(sums[net]) <= 1e-6 * sizes[net] + 1e-7);
    }
  }
  CAPTURE(solved, circuits);
  CHECK(circuits > 250);
  CHECK(solved >= circuits - 2);
}
