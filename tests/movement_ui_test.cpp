// SPDX-License-Identifier: GPL-3.0-or-later
// A scale, a compass, a knob with steps, wind, rain and new motors in the real window.
#include "analog/part_type.h"
#include "symbols.h"
#include "ui_lab.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace test_ui;
using Catch::Matchers::WithinAbs;
using Problem = Simulation::Problem;

namespace {

double shown(Lab &w, ItemId id) { return std::stod(w.sim.reading(id)); }
void checkQuiet(Lab &w) {
  CHECK(w.sim.problem() == Problem::None);
  CHECK(w.sim.programNotes(w.find("esp32")).empty());
}

} // namespace

TEST_CASE("the kitchen scale shows the weight on the load cell", "[movement-ui]") {
  Lab w;
  w.open("Kitchen scale");
  w.checkNoClashes();
  w.run(2.2);
  CHECK(w.monitor().contains("Ready\n0 g\n"));
  w.sim.chooseNumber(w.find("loadcell"), 25);
  w.run(0.8);
  CHECK(w.monitor().contains("\n1250 g\n"));
  CHECK(w.chosen(w.find("loadcell"))== "1250 g");
  checkQuiet(w);
  w.screenshot("movement_scale");
}

TEST_CASE("the laser sees what is closer than 30 cm", "[movement-ui]") {
  Lab w;
  w.open("Distance with a laser");
  w.checkNoClashes();
  const ItemId laser = w.find("vl53l0x"), board = w.find("esp32");
  w.run(0.5);
  CHECK(w.monitor().contains(" mm\n"));
  CHECK(w.sim.program(board)->light > 0.5); // 27 cm
  w.sim.chooseNumber(laser, 60);
  w.run(0.5);
  CHECK(w.sim.program(board)->light < 0.1);
  w.sim.chooseNumber(laser, 100);
  w.run(0.5);
  CHECK(w.monitor().contains("nothing within 1.2 m"));
  checkQuiet(w);
  w.screenshot("movement_laser");
}

TEST_CASE("the compass knows the direction", "[movement-ui]") {
  Lab w;
  w.open("Compass on an OLED");
  w.checkNoClashes();
  w.run(0.5);
  CHECK(w.monitor().contains("0 degrees, N\n"));
  w.sim.chooseNumber(w.find("hmc5883l"), 35);
  w.run(0.5);
  CHECK(w.monitor().contains("126 degrees, SE\n"));
  checkQuiet(w);
  w.screenshot("movement_compass");
}

TEST_CASE("each click at an arrow is one step of the knob", "[movement-ui]") {
  Lab w;
  w.open("Rotary encoder");
  w.checkNoClashes();
  const ItemId knob = w.find("encoder"), board = w.find("esp32");
  const Point at = w.doc().components.at(knob).position;
  w.run(0.2);
  CHECK(w.monitor().isEmpty());
  const double before = w.sim.program(board)->light;
  for (int i = 0; i < 3; ++i) w.click({at.x + 4, at.y + 4});
  w.run(0.3);
  CHECK(w.monitor().endsWith("65 %\n"));
  CHECK(w.sim.program(board)->light > before + 0.1);
  for (int i = 0; i < 5; ++i) w.click({at.x + 1, at.y + 4}), w.run(0.05);
  w.run(0.3);
  CHECK(w.monitor().endsWith("40 %\n"));
  w.click({at.x + 2, at.y - 1}); // the button
  w.run(0.2);
  CHECK(w.sim.program(board)->light < 0.01);
  w.screenshot("movement_knob");
  w.click({at.x + 2, at.y - 1});
  w.run(0.2);
  CHECK(w.sim.program(board)->light > 0.2);
  checkQuiet(w);
}

TEST_CASE("wind and rain are counted", "[movement-ui]") {
  Lab w;
  w.open("Wind and rain");
  w.checkNoClashes();
  w.run(2.1);
  CHECK(w.monitor().contains("wind 30 km/h"));
  w.sim.chooseNumber(w.find("anemometer"), 0);
  w.sim.chooseNumber(w.find("raingauge"), 100);
  w.run(4.1);
  CHECK(w.monitor().contains("wind 0 km/h"));
  CHECK_FALSE(w.monitor().trimmed().endsWith("rain 0.0 mm since the start"));
  checkQuiet(w);
  w.screenshot("movement_weather");
}

TEST_CASE("the robot arm moves its three servos", "[movement-ui]") {
  Lab w;
  w.open("Robot arm with a PCA9685");
  w.checkNoClashes();
  const ItemId base = w.find("sg90", "Base"), shoulder = w.find("sg90", "Shoulder"), hand = w.find("sg90", "Hand");
  w.run(1.2);
  CHECK_THAT(shown(w, base), WithinAbs(30, 1));
  CHECK_THAT(shown(w, shoulder), WithinAbs(60, 1));
  CHECK_THAT(shown(w, hand), WithinAbs(90, 1));
  w.run(2.4);
  CHECK_THAT(shown(w, base), WithinAbs(150, 1));
  CHECK_THAT(shown(w, shoulder), WithinAbs(120, 1));
  CHECK_THAT(shown(w, hand), WithinAbs(150, 1));
  checkQuiet(w);
  w.screenshot("movement_arm");
}

TEST_CASE("the robot turns in front of a wall", "[movement-ui]") {
  Lab w;
  w.open("Robot that avoids walls");
  w.checkNoClashes();
  const ItemId eye = w.find("sharpir"), left = w.find("fs90r", "Left"), right = w.find("fs90r", "Right");
  w.sim.chooseNumber(eye, 80);
  w.run(0.5);
  CHECK(shown(w, left) > 60); // 4.6 V are left of the 5 V of the board
  CHECK(shown(w, right) < -60);
  CHECK(w.sim.reading(left).ends_with(" rpm"));
  w.sim.chooseNumber(eye, 30);
  w.run(0.5);
  CHECK(shown(w, left) > 30);
  CHECK(shown(w, right) > 30); // both in the same direction: it turns
  CHECK(w.monitor().contains("a wall!"));
  checkQuiet(w);
  w.screenshot("movement_robot");
}

TEST_CASE("the brushless motor follows the knob", "[movement-ui]") {
  Lab w;
  w.open("Brushless motor with a knob");
  w.checkNoClashes();
  const ItemId motor = w.find("bldc"), knob = w.find("potentiometer", "Knob");
  w.sim.chooseNumber(knob, 50);
  w.run(1);
  CHECK(shown(w, motor) == 0);
  w.run(3);
  CHECK_THAT(shown(w, motor), WithinAbs(5500, 200));
  checkQuiet(w);
  w.screenshot("movement_brushless");
  w.trigger("Dark");
  w.screenshot("movement_brushless_dark");
  w.trigger("Same as the system");
}

TEST_CASE("every motor can be looked at", "[movement-ui]") {
  Lab w;
  int column = 0, row = 0;
  for (const Symbol &symbol : symbols()) {
    if (std::string(symbol.category) != "Motors and drivers") continue;
    CAPTURE(symbol.type);
    CHECK(symbol.pins({}).size() == analog::findPartType(symbol.type)->pins);
    w.drop(symbol.type, {18 * column, 22 * row});
    if (++column == 6) column = 0, ++row;
  }
  w.window.resize(1700, 900);
  QApplication::processEvents();
  w.trigger("Fit circuit");
  w.screenshot("movement_motors");
}
