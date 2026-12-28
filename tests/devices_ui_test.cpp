// SPDX-License-Identifier: GPL-3.0-or-later
// Sensors, switches, lamps and motors in the real window.
#include "analog/part_type.h"
#include "examples.h"
#include "items.h"
#include "symbols.h"
#include "ui_window.h"

#include <cmath>
#include <set>

using namespace test_ui;
using core::Logic;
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
  double speed(ItemId id) { return std::stod("0" + sim.reading(id)); } // in rpm, forwards
  void run(double seconds) { // on the wall
    for (int frames = static_cast<int>(std::lround(seconds * 50)); frames > 0; --frames) sim.advance(0.02);
  }
};

} // namespace

TEST_CASE("the night light goes on in the dark", "[devices]") {
  Lab w;
  w.open("Night light");
  const ItemId eye = w.find("photoresistor", "Eye"), lamp = w.find("lamp", "Lamp"), relay = w.find("relay");
  const auto shines = [&](unsigned percent) {
    w.sim.chooseNumber(eye, percent);
    w.run(0.3);
    CHECK(w.sim.problem() == Problem::None);
    std::string chosen;
    bool moved = false;
    double turn = 0;
    std::vector<double> currents;
    w.sim.describe(relay, chosen, moved, turn, currents);
    CHECK(moved == (w.sim.load(lamp) > 0.4));
    return moved;
  };
  CHECK_FALSE(shines(75)); // 1000 lx
  w.screenshot("night_light_off");
  CHECK(shines(10));
  w.screenshot("night_light");
  CHECK(w.sim.details(eye).contains("Light = 2.51 lx"));
  CHECK_FALSE(shines(75));
}

TEST_CASE("a click on the slider of a sensor moves it, a click beside it selects", "[devices]") {
  Lab w;
  const ItemId sensor = w.drop("lm35", {0, 0});
  w.key(Qt::Key_Escape);
  CHECK(w.sim.number(sensor) == 25u);
  w.click({2, 1});
  CHECK(w.sim.number(sensor) == 100u);
  w.click({0, 1});
  CHECK(w.sim.number(sensor) == 50u);
  w.click({-2, -2});
  CHECK(w.sim.number(sensor) == 50u);
  CHECK(w.sim.details(sensor).contains("Temperature = 50 °C"));
}

TEST_CASE("the fan starts when it is warm", "[devices]") {
  Lab w;
  w.open("Fan that starts when it is warm");
  const ItemId heat = w.find("ntc", "Heat"), fan = w.find("fan");
  w.sim.chooseNumber(heat, 10);
  w.run(1);
  CHECK(w.speed(fan) < 5);
  w.sim.chooseNumber(heat, 60);
  w.run(1);
  CHECK(w.speed(fan) > 2300);
  CHECK(w.sim.problem() == Problem::None);
  w.screenshot("fan");
}

TEST_CASE("the alarm sounds for the door and for a person", "[devices]") {
  Lab w;
  w.open("Alarm");
  const ItemId door = w.find("reed", "Door"), room = w.find("motion", "Room"), armed = w.find("switch", "Armed"), sound = w.find("buzzer");
  if (w.sim.inputPosition(door) == Logic::Zero) w.sim.toggle(door); // the magnet is there
  const auto sounds = [&] {
    w.run(0.2);
    CHECK(w.sim.problem() == Problem::None);
    return w.sim.load(sound) * 1.6 > 0.6;
  };
  CHECK_FALSE(sounds());
  w.sim.toggle(armed);
  CHECK_FALSE(sounds());
  w.sim.toggle(room);
  CHECK(sounds());
  w.screenshot("alarm");
  w.sim.toggle(room);
  CHECK_FALSE(sounds());
  w.sim.toggle(door);
  CHECK(sounds());
}

TEST_CASE("the fuse melts while the button is held", "[devices]") {
  Lab w;
  w.open("Fuse");
  const ItemId more = w.find("pushcontact", "More"), lamp = w.find("lamp");
  w.run(1);
  CHECK(w.sim.load(lamp) > 0.4);
  w.sim.pressButton(more);
  w.run(0.3);
  CHECK(w.sim.load(lamp) == 0);
  w.sim.releaseButton(more);
  w.run(0.1);
  CHECK(w.sim.inputPosition(more) == Logic::Zero);
  CHECK(w.sim.load(lamp) == 0);
  w.screenshot("fuse_melted");
  w.trigger("Reset");
  w.run(0.1);
  CHECK(w.sim.load(lamp) > 0.4);
}

TEST_CASE("the other examples with sensors and outputs", "[devices]") {
  Lab w;
  w.open("5 V from an alternating voltage");
  w.run(8);
  CHECK(w.sim.reading(w.find("voltmeter", "After")).starts_with("5.00"));
  w.screenshot("five_volts");

  w.open("Color mixer");
  w.sim.chooseNumber(w.find("potentiometer", "Red"), 100);
  w.sim.chooseNumber(w.find("potentiometer", "Green"), 90);
  w.sim.chooseNumber(w.find("potentiometer", "Blue"), 0);
  w.run(0.2);
  CHECK(w.sim.problem() == Problem::None);
  CHECK(w.sim.load(w.find("rgbled")) > 0.5);
  w.screenshot("color_mixer");

  w.open("Motor with a transistor");
  const ItemId wheel = w.find("motor", "Wheel"), go = w.find("pushcontact", "Go");
  w.run(0.5);
  CHECK(w.speed(wheel) < 1);
  w.sim.pressButton(go);
  w.run(1);
  CHECK(w.speed(wheel) > 190);
  w.screenshot("motor");
  w.sim.chooseNumber(wheel, 50);
  w.run(1);
  CHECK(w.speed(wheel) < 120);
  w.sim.releaseButton(go);
  w.run(2);
  CHECK(w.speed(wheel) < 5);
  CHECK(w.sim.problem() == Problem::None);
}

// Not a test of the drawings themselves, but they can be looked at.
TEST_CASE("every device can be drawn in all rotations", "[devices]") {
  const std::set<std::string> groups{"Sensors", "Analog switches", "Analog chips", "Lamps, motors and sound"};
  for (int rotation = 0; rotation < 4; ++rotation) {
    Lab w;
    int count = 0;
    for (const Symbol &symbol : symbols()) {
      if (!groups.contains(symbol.category) || std::string(symbol.type) == "uln2003") continue;
      const ItemId id = w.drop(symbol.type, {(count % 8) * 14 - 50, (count / 8) * 13 - 25});
      for (int i = 0; i < rotation; ++i) w.trigger("Rotate");
      if (count % 2) w.sim.toggle(id);
      ++count;
    }
    CHECK(count == 39);
    CHECK(w.sim.problem() == Problem::None);
    w.trigger("Fit circuit");
    if (rotation == 3) w.trigger("Dark");
    w.screenshot(("devices_" + std::to_string(rotation)).c_str());
    w.trigger("Same as the system");
  }
}
