// SPDX-License-Identifier: GPL-3.0-or-later
// Transistors in the real window.
#include "curves.h"
#include "examples.h"
#include "items.h"
#include "ui_window.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <QLabel>

#include <algorithm>
#include <cmath>

using namespace test_ui;
using Catch::Matchers::WithinAbs;
using Problem = Simulation::Problem;

namespace {

struct Lab : Window {
  Simulation &sim = window.simulation();
  CurvesView &curves = window.curves().view();

  Lab() { sim.setRunning(false); } // the tests move time themselves
  void open(const char *name) {
    for (const Example &example : examples())
      if (std::string(example.name) == name) {
        window.openExample(example);
        QApplication::processEvents();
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
  bool shown(const QString &text) {
    for (const QLabel *label : window.findChildren<QLabel *>())
      if (label->isVisible() && label->text().contains(text)) return true;
    return false;
  }
  // Lowest and highest value of the curve with this name, after a time.
  std::pair<double, double> range(const QString &name, double from) {
    for (std::size_t c = 0; c < curves.curves().size(); ++c) {
      if (curves.curves()[c].name != name) continue;
      double low = 1e9, high = -1e9;
      for (std::size_t row = sim.curves().rowAfter(from); row < sim.curves().size(); ++row) low = std::min(low, sim.curves().value(row, c)), high = std::max(high, sim.curves().value(row, c));
      return {low, high};
    }
    throw std::runtime_error("no such curve");
  }
};

} // namespace

TEST_CASE("a transistor as a switch in the window", "[transistors]") {
  Lab w;
  w.open("Transistor as a switch");
  const ItemId led = w.find("lightdiode"), t = w.find("npn");
  CHECK(w.sim.load(led) < 1e-3);
  w.sim.toggle(w.find("contact", "Switch"));
  CHECK_THAT(w.sim.load(led), WithinAbs(0.7, 0.02));
  CHECK(w.sim.reading(w.find("ammeter", "Base")).starts_with("8"));
  CHECK(w.sim.reading(w.find("ammeter", "Collector")).starts_with("2"));
  const QString details = w.sim.details(t);
  for (const char *part : {"VBE = 7", "VCE = ", "IB = 8", "IC = 2"}) {
    CAPTURE(part, details.toStdString());
    CHECK(details.contains(part));
  }
  w.screenshot("transistors_switch");
  w.trigger("Dark");
  w.screenshot("transistors_switch_dark");
  w.trigger("Same as the system");
  w.window.scene().setValues(w.find("resistor", "RB"), {1e6});
  CHECK(w.sim.load(led) < 0.05);
  // Without resistors a real one would break.
  w.window.scene().setValues(w.find("resistor", "RB"), {1});
  CHECK(w.sim.problem() == Problem::Overload);
  CHECK(w.sim.faulty(t));
}

TEST_CASE("an amplifier in the window", "[transistors]") {
  Lab w;
  w.open("Transistor amplifier");
  CHECK(w.curves.isVisible());
  w.run(20);
  const double from = w.sim.analogTime() - 0.002;
  REQUIRE(from > 0.005);
  const auto [inLow, inHigh] = w.range("In", from);
  const auto [low, high] = w.range("Out", from);
  CHECK_THAT((high - low) / (inHigh - inLow), WithinAbs(4.5, 0.1));
  CHECK(w.sim.problem() == Problem::None);
  w.screenshot("transistors_amplifier");
}

TEST_CASE("a CMOS inverter in the window", "[transistors]") {
  Lab w;
  w.open("CMOS inverter");
  const ItemId slider = w.find("potentiometer");
  const auto reads = [&](unsigned percent) {
    w.sim.chooseNumber(slider, percent);
    return std::pair(w.sim.reading(w.find("voltmeter", "Out")), w.sim.reading(w.find("ammeter", "Current")));
  };
  CHECK(reads(0).first.starts_with("5.000 V"));
  CHECK(reads(100).first.starts_with("0"));
  CHECK(reads(50).first.starts_with("2.5"));
  w.screenshot("transistors_cmos");
  w.trigger("Dark");
  w.screenshot("transistors_cmos_dark");
  w.trigger("Same as the system");
}

TEST_CASE("two transistors blink in the window", "[transistors]") {
  Lab w;
  w.open("Blinker with two transistors");
  std::vector<ItemId> leds;
  for (const auto &[id, c] : w.doc().components)
    if (c.type == "lightdiode") leds.push_back(id);
  REQUIRE(leds.size() == 2);
  int changes = 0, both = 0, last = -1;
  for (int frame = 0; frame < 500; ++frame) {
    w.sim.advance(0.02 / w.sim.analogSpeed());
    const bool first = w.sim.load(leds[0]) > 0.15, second = w.sim.load(leds[1]) > 0.15;
    if (first && second) ++both;
    if (first != second && last != static_cast<int>(first)) ++changes, last = first;
  }
  CHECK(changes > 20);
  CHECK(both < 100);
  w.screenshot("transistors_blinker");
}

TEST_CASE("the four transistors in all rotations", "[transistors]") {
  Lab w;
  int x = -18;
  for (const char *type : {"npn", "pnp", "nmos", "pmos"}) {
    for (int turn = 0; turn < 4; ++turn) {
      w.drop(type, {x, turn * 9 - 14});
      for (int i = 0; i < turn; ++i) w.key(Qt::Key_R);
    }
    x += 12;
  }
  w.screenshot("transistors_symbols");
}
