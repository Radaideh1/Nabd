// SPDX-License-Identifier: GPL-3.0-or-later
// Sensors that talk to a program, in the real window.
#include "analog/part_type.h"
#include "board_panel.h"
#include "examples.h"
#include "items.h"
#include "symbols.h"
#include "ui_window.h"
#include "value_dialog.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <QPlainTextEdit>

#include <cmath>

using namespace test_ui;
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
  QString monitor() { return window.board().findChild<QPlainTextEdit *>()->toPlainText(); }
  std::string chosen(ItemId id) {
    std::string text;
    bool moved = false;
    double turn = 0;
    std::vector<double> currents;
    sim.describe(id, text, moved, turn, currents);
    return text;
  }
};

} // namespace

TEST_CASE("the weather station prints what its sensors feel", "[modules]") {
  Lab w;
  w.open("Weather station");
  w.checkNoClashes();
  const ItemId air = w.find("bme280"), light = w.find("bh1750");
  CHECK(w.sim.numbers(air) == std::vector<unsigned>{55, 50, 65});
  CHECK(w.chosen(air) == "24 \u00B0C\n50 %\n1015 hPa");
  w.run(1);
  CHECK(w.sim.problem() == Problem::None);
  CHECK(w.sim.hasPower(air) == true);
  CHECK(w.monitor().startsWith("Temperature  24.0 C\nHumidity     50 %\nPressure     1015 hPa\nLight        223 lx\n"));
  w.sim.chooseNumber(air, 25);
  w.sim.chooseNumber(air, 80, 1);
  w.sim.chooseNumber(air, 0, 2);
  w.sim.chooseNumber(light, 100);
  w.run(2.5);
  CHECK(w.monitor().contains("Temperature  0.0 C\nHumidity     80 %\nPressure     950 hPa\nLight        50000 lx\n"));
  CHECK(w.sim.details(air).contains("Humidity = 80 %"));
  CHECK((w.sim.withSwitchPositions(w.doc()).components.at(air).params.data == std::vector<std::uint8_t>{25, 80, 0}));
  w.screenshot("module_weather");
  w.trigger("Dark");
  w.screenshot("module_weather_dark");
  w.trigger("Light");
}

TEST_CASE("a click moves one slider of a sensor", "[modules]") {
  Lab w;
  const ItemId sensor = w.drop("bme280", {0, 0});
  w.key(Qt::Key_Escape);
  const std::vector<unsigned> before = w.sim.numbers(sensor);
  w.click({3, 2}); // the lowest one
  CHECK(w.sim.numbers(sensor) == std::vector<unsigned>{before[0], before[1], 90});
  w.click({0, -2});
  CHECK(w.sim.numbers(sensor) == std::vector<unsigned>{0, before[1], 90});
  w.click({-3, 1}); // the name of a pin
  CHECK(w.sim.numbers(sensor) == std::vector<unsigned>{0, before[1], 90});
  CHECK(w.sim.details(sensor).contains("No supply: it needs 3 to 5.5 V"));
  CHECK(w.sim.hasPower(sensor) == false);
}

TEST_CASE("the search finds the sensors at their addresses", "[modules]") {
  Lab w;
  w.open("Search the I\u00B2C bus");
  w.checkNoClashes();
  w.run(1);
  CHECK(w.monitor() == "Found a sensor at 0x23\nFound a sensor at 0x68\nFound a sensor at 0x76\n3 found\n\n");
  CHECK(ValueDialog::handles("bme280"));
  w.screenshot("module_bus");
}

TEST_CASE("the LED goes on when it is too warm", "[modules]") {
  Lab w;
  w.open("Warning when it is warm");
  w.checkNoClashes();
  const ItemId sensor = w.find("dht22"), board = w.find("esp32");
  w.run(2.2);
  CHECK(w.monitor() == "24.0 C, 50.0 %\n");
  CHECK(w.sim.program(board)->light < 0.01);
  w.sim.chooseNumber(sensor, 75);
  w.run(2.2);
  CHECK(w.monitor().endsWith("40.0 C, 50.0 %\n"));
  CHECK(w.sim.program(board)->light > 0.5);
  CHECK(w.sim.problem() == Problem::None);
  w.screenshot("module_warm");
}

TEST_CASE("two thermometers on one wire", "[modules]") {
  Lab w;
  w.open("Two thermometers on one wire");
  w.checkNoClashes();
  w.sim.chooseNumber(w.find("ds18b20", "Outside"), 10);
  w.run(1);
  CHECK(w.monitor().startsWith("2 thermometers\nNumber 1: "));
  CHECK(w.monitor().contains(": 0.00 C\n"));
  CHECK(w.monitor().contains(": 25.00 C\n"));
  w.screenshot("module_thermometers");
}

TEST_CASE("the parking aid measures and blinks", "[modules]") {
  Lab w;
  w.open("Parking aid");
  w.checkNoClashes();
  const ItemId sensor = w.find("hcsr04");
  w.run(1);
  CHECK(w.sim.problem() == Problem::None);
  CHECK(w.monitor().startsWith("28.3 cm\n"));
  w.screenshot("module_parking");
  w.sim.chooseNumber(sensor, 100);
  w.run(1.5);
  CHECK((w.monitor().endsWith("400.0 cm\n") || w.monitor().endsWith("399.9 cm\n")));
}

TEST_CASE("the spirit level finds both angles", "[modules]") {
  Lab w;
  w.open("Spirit level");
  w.checkNoClashes();
  const ItemId sensor = w.find("mpu6050");
  CHECK(w.chosen(sensor) == "Roll 0\u00B0\nPitch 0\u00B0\nTurn 0 \u00B0/s");
  w.sim.chooseNumber(sensor, 75);
  w.sim.chooseNumber(sensor, 40, 1);
  w.sim.chooseNumber(sensor, 60, 2);
  w.run(1.5);
  CHECK(w.monitor().endsWith("roll 45  pitch -18  turn 50 per second\n"));
  w.screenshot("module_level");
}

TEST_CASE("the energy meter measures the lamp", "[modules]") {
  Lab w;
  w.open("Energy meter");
  w.checkNoClashes();
  w.run(0.5);
  CHECK(w.monitor().contains("V  0 mA"));
  w.sim.toggle(w.find("contact", "Lamp"));
  w.run(2);
  const QString last = w.monitor().trimmed().section('\n', -1);
  CHECK_THAT(last.section(" V", 0, 0).toDouble(), WithinAbs(8.88, 0.05));
  CHECK_THAT(last.section("  ", 1, 1).section(' ', 0, 0).toDouble(), WithinAbs(222, 8));
  CHECK(w.sim.problem() == Problem::None);
  w.screenshot("module_energy");
}
