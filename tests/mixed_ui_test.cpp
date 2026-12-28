// SPDX-License-Identifier: GPL-3.0-or-later
// Digital and analog parts wired together in the real window.
#include "examples.h"
#include "items.h"
#include "ui_window.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using namespace test_ui;
using core::Logic;
using Catch::Matchers::WithinAbs;
using Problem = Simulation::Problem;

namespace {

struct Lab : Window {
  Simulation &sim = window.simulation();

  Lab() { sim.setRunning(false); } // the tests move time themselves
  void open(const char *name) {
    for (const Example &example : examples())
      if (std::string(example.name) == name) {
        window.openExample(example);
        QApplication::processEvents();
        sim.setRunning(false);
        return;
      }
    FAIL("no example " << name);
  }
  ItemId find(const std::string &type, const std::string &label = "") {
    for (const auto &[id, c] : doc().components)
      if (c.type == type && c.label == label) return id;
    throw std::runtime_error("no " + type);
  }
  void run(double seconds) { // on the wall
    for (int frames = static_cast<int>(std::lround(seconds * 50)); frames > 0; --frames) sim.advance(0.02);
  }
};

} // namespace

TEST_CASE("a gate drives a strong LED through a transistor in the window", "[mixed]") {
  Lab w;
  w.open("Gate drives an LED");
  const ItemId led = w.find("lightdiode"), a = w.find("switch", "A"), b = w.find("switch", "B");
  w.run(0.2);
  CHECK(w.sim.problem() == Problem::None);
  CHECK(w.sim.load(led) < 1e-3);
  w.sim.toggle(a);
  w.run(0.2);
  CHECK(w.sim.load(led) < 1e-3);
  w.sim.toggle(b);
  w.run(0.2);
  CHECK_THAT(w.sim.load(led), WithinAbs(0.7, 0.03));

  // The wire between the gate and the resistor has a level and a voltage.
  const ItemId gate = w.find("and");
  int shared = 0;
  for (const auto &[id, wire] : w.doc().wires)
    if (const auto volts = w.sim.wireVoltage(id); volts && w.sim.wireValue(id)) {
      ++shared;
      CHECK(w.sim.wireValue(id) == Logic::One);
      CHECK_THAT(*volts, WithinAbs(4.98, 0.05));
    }
  CHECK(shared == 1);
  CHECK(w.sim.pinValue(gate, 2) == Logic::One);
  w.screenshot("mixed_gate");

  w.trigger("Reset");
  CHECK(w.sim.load(led) < 1e-3); // the gate starts with X, which drives nothing
  w.run(0.2);
  CHECK(w.sim.load(led) > 0.6);
}

TEST_CASE("a voltage switches a gate in the window", "[mixed]") {
  Lab w;
  w.open("Voltage becomes a level");
  const ItemId knob = w.find("potentiometer"), low = w.find("led", "Low"), high = w.find("led", "High");
  const auto at = [&](unsigned position) {
    w.sim.chooseNumber(knob, position);
    w.run(0.1);
    CHECK(w.sim.problem() == Problem::None);
    CHECK(w.sim.pinValue(low, 0) != w.sim.pinValue(high, 0));
    return w.sim.pinValue(high, 0) == Logic::One;
  };
  CHECK_FALSE(at(0));
  CHECK_FALSE(at(50)); // keeps its level between 2 V and 3 V
  CHECK(at(70));
  CHECK(at(50));
  w.screenshot("mixed_level");
  CHECK_FALSE(at(30));
}

TEST_CASE("an oscillator of a gate and a capacitor runs in the window", "[mixed]") {
  Lab w;
  w.open("Oscillator with one gate");
  const ItemId out = w.find("led", "Out");
  int changes = 0;
  std::optional<Logic> last;
  for (int i = 0; i < 500; ++i) { // ten seconds
    w.sim.advance(0.02);
    const auto now = w.sim.pinValue(out, 0);
    changes += last && now != last;
    last = now;
  }
  CHECK(w.sim.problem() == Problem::None);
  CHECK_FALSE(w.sim.unstable());
  // One change every R * C * ln(1.5) and a little for the delay.
  const double each = 1e5 * 1e-5 * std::log(1.5);
  CHECK_THAT(changes, WithinAbs(10 / each, 2));
  w.screenshot("mixed_oscillator");
}
