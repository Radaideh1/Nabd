// SPDX-License-Identifier: GPL-3.0-or-later
// Diodes, LEDs and rectifiers in the real window.
#include "curves.h"
#include "examples.h"
#include "items.h"
#include "ui_window.h"
#include "value_dialog.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <QLabel>
#include <QLineEdit>

#include <algorithm>
#include <cmath>
#include <set>
#include <tuple>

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

TEST_CASE("an LED shines, and too much current is reported", "[diodes]") {
  Lab w;
  w.open("LED and resistor");
  const ItemId led = w.find("lightdiode"), r = w.find("resistor", "R");
  CHECK(w.sim.problem() == Problem::None);
  CHECK_THAT(w.sim.load(led), WithinAbs(0.5, 0.02));
  CHECK(w.sim.reading(w.find("ammeter")).starts_with("14.8"));
  w.screenshot("diodes_led");
  w.trigger("Dark");
  w.screenshot("diodes_led_dark");
  w.trigger("Same as the system");
  const auto setR = [&](double ohms) { w.window.scene().setValues(r, {ohms}); };
  setR(2000);
  CHECK(w.sim.load(led) < 0.13);
  CHECK(w.sim.load(led) > 0.1);
  setR(100);
  CHECK(w.sim.load(led) > 2);
  CHECK(w.sim.problem() == Problem::Overload);
  CHECK(w.sim.faulty(led));
  CHECK_FALSE(w.sim.faulty(r));
  CHECK(w.shown("Too much for the marked part"));
  CHECK_FALSE(w.sim.details(led).isEmpty()); // the values stay
  w.screenshot("diodes_led_overload");
  setR(470);
  CHECK(w.sim.problem() == Problem::None);
  CHECK_FALSE(w.shown("Too much for the marked part"));
  w.window.scene().setValues(w.find("battery"), {0, 0});
  CHECK(w.sim.load(led) == 0);
}

TEST_CASE("the dialog of an LED tells about its colors", "[diodes]") {
  Lab w;
  w.open("LED and resistor");
  ValueDialog dialog(w.doc().components.at(w.find("lightdiode")));
  CHECK(dialog.findChildren<QLineEdit *>().size() == 2);
  bool told = false;
  for (const QLabel *label : dialog.findChildren<QLabel *>()) told = told || label->text().contains("3 V blue");
  CHECK(told);
}

TEST_CASE("rectifiers with and without a smoothing capacitor", "[diodes]") {
  double halfRipple = 0;
  for (const bool bridge : {false, true}) {
    CAPTURE(bridge);
    Lab w;
    w.open(bridge ? "Bridge rectifier" : "Half-wave rectifier");
    CHECK(w.curves.isVisible());
    CHECK_THAT(w.sim.analogSpeed(), WithinAbs(0.02, 1e-12));
    w.run(4);
    auto [low, high] = w.range("Out", 0.02);
    CHECK_THAT(low, WithinAbs(0, 0.001));
    CHECK_THAT(high, WithinAbs(bridge ? 8.6 : 9.3, 0.05));
    w.screenshot(bridge ? "diodes_bridge" : "diodes_half_wave");
    w.sim.toggle(w.find("contact", "Smooth"));
    w.run(8);
    std::tie(low, high) = w.range("Out", w.sim.analogTime() - 0.04);
    CHECK(low > (bridge ? 7.3 : 6.5));
    CHECK(high < (bridge ? 8.6 : 9.3));
    if (bridge) CHECK(high - low < 0.6 * halfRipple);
    halfRipple = high - low;
    CHECK(w.sim.problem() == Problem::None);
    w.screenshot(bridge ? "diodes_bridge_smooth" : "diodes_half_wave_smooth");
  }
}

TEST_CASE("a Zener diode holds the voltage in the window", "[diodes]") {
  Lab w;
  w.open("Zener regulator");
  w.run(4);
  const auto [inLow, inHigh] = w.range("In", 0.01);
  CHECK_THAT(inLow, WithinAbs(9, 0.01));
  CHECK_THAT(inHigh, WithinAbs(15, 0.01));
  const auto [low, high] = w.range("Out", 0.01);
  CHECK(low > 5.05);
  CHECK(high < 5.4);
  w.screenshot("diodes_zener");
  w.window.scene().setValues(w.find("resistor", "Load"), {100});
  w.run(2);
  CHECK(w.range("Out", w.sim.analogTime() - 0.02).first < 3);
  CHECK(w.sim.problem() == Problem::None);
}

TEST_CASE("the light of an LED is the average of a frame", "[diodes]") {
  Lab w;
  w.open("LED and resistor");
  const ItemId battery = w.find("battery"), led = w.find("lightdiode");
  const Point place = w.doc().components.at(battery).position;
  w.window.scene().select({battery});
  w.trigger("Delete");
  const ItemId wave = w.drop("square", place);
  w.key(Qt::Key_Escape);
  w.drag(w.pinAt(wave, 0), w.pinAt(w.find("resistor", "R"), 0));
  w.drag(w.pinAt(wave, 1), w.pinAt(w.find("ground"), 0));
  w.window.scene().setValues(wave, {9, 0, 1000});
  w.sim.setAnalogSpeed(0.1); // two periods in a frame: half the light, and no flicker
  w.run(1);
  double low = 1, high = 0;
  for (int i = 0; i < 20; ++i) w.sim.advance(0.02), low = std::min(low, w.sim.load(led)), high = std::max(high, w.sim.load(led));
  CHECK_THAT(low, WithinAbs(0.25, 0.03));
  CHECK_THAT(high, WithinAbs(0.25, 0.03));
  w.sim.setAnalogSpeed(1e-3); // slow enough to see it blink
  low = 1, high = 0;
  for (int i = 0; i < 100; ++i) w.sim.advance(0.02), low = std::min(low, w.sim.load(led)), high = std::max(high, w.sim.load(led));
  CHECK(low == 0);
  CHECK_THAT(high, WithinAbs(0.5, 0.02));
}

TEST_CASE("the symbols of the diodes", "[diodes]") {
  Lab w;
  const char *const types[] = {"diode", "schottky", "zener", "lightdiode", "bridge"};
  for (int row = 0; row < 4; ++row)
    for (int i = 0; i < 5; ++i) {
      w.drop(types[i], {-24 + 12 * i, -15 + 11 * row});
      for (int turn = 0; turn < row; ++turn) w.key(Qt::Key_R);
    }
  w.key(Qt::Key_Escape);
  w.trigger("Fit circuit");
  w.screenshot("diodes_symbols");
  w.trigger("Dark");
  w.screenshot("diodes_symbols_dark");
  w.trigger("Same as the system");
}

TEST_CASE("the forward voltage of an LED decides its color", "[diodes]") {
  Lab w;
  w.open("LED and resistor");
  const ItemId led = w.find("lightdiode");
  std::set<QRgb> colors;
  for (const double volts : {2.0, 2.1, 2.4, 3.0}) {
    w.window.scene().setValues(led, {volts, 0.03});
    const QImage image = w.canvas->grab().toImage();
    // The triangle is the most colorful place of the drawing.
    QColor best;
    for (int y = 0; y < image.height(); y += 2)
      for (int x = 0; x < image.width(); x += 2)
        if (const QColor c = image.pixelColor(x, y); c.hsvSaturation() * c.value() > (best.isValid() ? best.hsvSaturation() * best.value() : 0)) best = c;
    colors.insert(best.rgb());
    w.screenshot(("diodes_color_" + std::to_string(static_cast<int>(volts * 10))).c_str());
  }
  CHECK(colors.size() == 4);
}
