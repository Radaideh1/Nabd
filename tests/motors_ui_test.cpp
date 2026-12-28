// SPDX-License-Identifier: GPL-3.0-or-later
// Servos, stepper motors and drivers in the real window.
#include "items.h"
#include "ui_lab.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace test_ui;
using Catch::Matchers::WithinAbs;
using Problem = Simulation::Problem;

namespace {

// Degrees or turns in a minute, as they are shown.
double shown(Lab &w, ItemId id) { return std::stod(w.sim.reading(id)); }

} // namespace

TEST_CASE("a servo follows the knob", "[motors-ui]") {
  Lab w;
  w.open("Servo follows a knob");
  w.checkNoClashes();
  const ItemId servo = w.find("sg90"), knob = w.find("potentiometer", "Knob");
  w.sim.chooseNumber(knob, 50);
  w.run(1);
  CHECK(w.sim.problem() == Problem::None);
  CHECK_THAT(shown(w, servo), WithinAbs(90, 2));
  CHECK(w.sim.reading(servo).ends_with("\u00B0"));
  w.screenshot("motor_servo");
  w.sim.chooseNumber(knob, 100);
  w.run(1);
  const double end = shown(w, servo);
  CHECK((end < 1 || end > 179));
  w.sim.chooseNumber(knob, 0);
  w.run(0.1);
  const double between = shown(w, servo); // it needs time
  CHECK(between > 10);
  CHECK(between < 170);
  w.run(1);
  CHECK_THAT(shown(w, servo), WithinAbs(180 - end, 1));
  w.trigger("Dark");
  w.screenshot("motor_servo_dark");
  w.trigger("Same as the system");
}

TEST_CASE("a servo shows the measured distance", "[motors-ui]") {
  Lab w;
  w.open("Servo shows a distance");
  w.checkNoClashes();
  w.run(1.5);
  CHECK(w.sim.problem() == Problem::None);
  const ItemId servo = w.find("sg90");
  CHECK_THAT(shown(w, servo), WithinAbs(28.3 * 180 / 200, 2)); // the middle of the slider
  w.sim.chooseNumber(w.find("hcsr04"), 80);
  w.run(1.5);
  CHECK_THAT(shown(w, servo), WithinAbs(138.6 * 180 / 200, 2));
  w.screenshot("motor_distance");
}

TEST_CASE("a knob turns a motor in both directions", "[motors-ui]") {
  Lab w;
  w.open("Motor forwards and backwards");
  w.checkNoClashes();
  const ItemId motor = w.find("motor", "Wheel"), knob = w.find("potentiometer", "Knob");
  w.sim.chooseNumber(knob, 50);
  w.run(1);
  CHECK(w.sim.problem() == Problem::None);
  CHECK_THAT(shown(w, motor), WithinAbs(0, 1));
  w.sim.chooseNumber(knob, 100);
  w.run(1.5);
  const double one = shown(w, motor);
  w.screenshot("motor_driver");
  w.sim.chooseNumber(knob, 0);
  w.run(2);
  const double other = shown(w, motor);
  CHECK(std::abs(one) > 140);
  CHECK_THAT(one + other, WithinAbs(0, 5));
}

TEST_CASE("a stepper motor makes a quarter turn and loses steps under load", "[motors-ui]") {
  Lab w;
  w.open("Stepper motor 28BYJ-48");
  w.checkNoClashes();
  const ItemId motor = w.find("byj48");
  w.run(1.5);
  CHECK(w.sim.problem() == Problem::None);
  CHECK_THAT(shown(w, motor), WithinAbs(90, 0.4));
  w.screenshot("motor_stepper");
  w.sim.chooseNumber(motor, 100);
  w.run(1.5);
  CHECK(shown(w, motor) > 45); // it should be back at 0
}

TEST_CASE("an A4988 turns a motor and says what is missing", "[motors-ui]") {
  Lab w;
  w.open("Stepper motor with an A4988");
  w.checkNoClashes();
  const ItemId motor = w.find("nema17"), driver = w.find("a4988");
  w.run(2.6); // 0.5 s wait, 2 s of the way
  CHECK(w.sim.problem() == Problem::None);
  CHECK_THAT(shown(w, motor), WithinAbs(720, 2));
  w.screenshot("motor_a4988");
  // Without the wire between RESET and SLEEP.
  for (const auto &[id, wire] : w.doc().wires)
    if (wire.a.item == driver && wire.b.item == driver) {
      w.window.scene().select({id});
      break;
    }
  w.trigger("Delete");
  w.run(0.2);
  CHECK(w.sim.details(driver).startsWith("RESET is LOW"));
}
