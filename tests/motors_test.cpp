// SPDX-License-Identifier: GPL-3.0-or-later
// Servos, stepper motors and the drivers of motors, with programs and without.
#include "station.h"
#include "sketch.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace test;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

struct Yard : Bench {
  io::ItemId esp = 0;
  void program(const std::string &text, std::vector<std::pair<int, std::uint32_t>> wires) {
    wires.emplace_back(-1, 0);
    esp = board(text, wires);
  }
  double turn(std::size_t p) const { return boards.turn(circuit.analogItems[p], analog.time()).value_or(-1e9); }
  std::string trouble(std::size_t p) const { return std::string(boards.trouble(circuit.analogItems[p], analog.time())); }
  std::string problems() const {
    std::string text;
    if (const auto &error = boards.machine(esp)->error()) text = "line " + std::to_string(error->line) + ": " + error->text;
    for (const mcu::Message &n : boards.machine(esp)->notes()) text += "[" + n.text + "]";
    return text;
  }
  double load(std::size_t p) const { return circuit.analogParts[p].type->load(circuit.analogParts[p], analog.solution().parts.at(p)); }
  double speed(std::size_t p) const { return boards.speed(circuit.analogItems[p], analog.time()).value_or(-1e9); }
  double rpm(std::size_t p) const { return *circuit.analogParts[p].type->reading(circuit.analogParts[p], analog.solution().parts.at(p)); }
};

const std::string kServoSketch = "#include <ESP32Servo.h>\nServo s;\n";

} // namespace

TEST_CASE("the pulses for a servo have the right length", "[motors]") {
  Sketch s(kServoSketch + "void setup() { s.attach(13); s.write(0); delay(50); s.write(180); delay(100); s.writeMicroseconds(1234); delay(100); s.detach(); }\nvoid loop() { delay(1000); }");
  std::vector<double> widths, periods;
  mcu::Nanoseconds rose = -1;
  for (int i = 0; i < 40; ++i) {
    const mcu::Nanoseconds at = s.change();
    if (at < 0) break;
    if (s.high(13)) {
      if (rose >= 0) periods.push_back(static_cast<double>(at - rose) / 1000);
      rose = at;
    } else if (rose >= 0) {
      widths.push_back(static_cast<double>(at - rose) / 1000);
    }
  }
  REQUIRE(widths.size() >= 9);
  for (const double p : periods) CHECK_THAT(p, WithinAbs(20000, 1.5));
  for (const double w : widths) CHECK((std::abs(w - 544) < 1.5 || std::abs(w - 2400) < 1.5 || std::abs(w - 1234) < 1.5)); // none is cut
  CHECK_THAT(widths.front(), WithinAbs(544, 1.5));
  CHECK_THAT(widths[5], WithinAbs(2400, 1.5));
  CHECK_FALSE(s.high(13));
  CHECK(s.machine.notes().empty());
}

TEST_CASE("the servo library knows its functions", "[motors]") {
  CHECK(outputOf("ESP32PWM::allocateTimer(0); s.setPeriodHertz(50); Serial.print(s.attached()); Serial.print(s.attach(13, 500, 2400)); s.write(90); Serial.printf(\" %d %d %d\", s.read(), s.readMicroseconds(), s.attached()); s.write(700); Serial.printf(\" %d\", s.readMicroseconds()); s.write(181); Serial.printf(\" %d\", s.read()); s.detach(); Serial.print(s.attached());", kServoSketch) == "01 90 1450 1 700 1800");
  CHECK(outputOf("Serial.print(s.attach(34));", kServoSketch).starts_with("0[GPIO 34 can only be an input"));
  const auto error = [](const std::string &text) { return mcu::compile(text + "\nvoid setup() { }\nvoid loop() { }", mcu::esp32()).errors.at(0).text; };
  CHECK(error("#include <Servo.h>").find("ESP32Servo.h") != std::string::npos);
  CHECK(error("Servo s;").find("#include <ESP32Servo.h>") != std::string::npos);
}

TEST_CASE("a servo goes to its angle and stays there", "[motors]") {
  Yard y;
  const std::size_t servo = y.part("sg90", {1, 0, 2});
  y.program(kServoSketch + "void setup() { s.attach(13); s.write(90); delay(1000); s.write(180); delay(1000); s.write(30); }\nvoid loop() { delay(1000); }", {{-4, 1}, {13, 2}});
  y.start();
  CHECK_THAT(y.turn(servo), WithinAbs(0, 1e-9));
  y.run(0.1);
  CHECK(y.turn(servo) > 20); // on its way
  CHECK(y.turn(servo) < 60);
  CHECK(y.amps(servo) > 0.2); // it works
  y.run(0.8);
  CHECK_THAT(y.turn(servo), WithinAbs(90, 0.3));
  CHECK(y.amps(servo) < 0.02);
  y.run(1);
  CHECK_THAT(y.turn(servo), WithinAbs(180, 0.3));
  y.run(1);
  CHECK_THAT(y.turn(servo), WithinAbs(30, 0.3));
  CHECK(y.trouble(servo).empty());
  CHECK(y.problems().empty());
}

TEST_CASE("the way of a servo does not depend on the slices", "[motors]") {
  const auto angles = [](double slice) {
    Yard y;
    const std::size_t servo = y.part("sg90", {1, 0, 2});
    y.program(kServoSketch + "void setup() { s.attach(13); }\nint a; void loop() { a = (a + 37) % 180; s.write(a); delay(70); }", {{-4, 1}, {13, 2}});
    y.start();
    std::vector<double> all;
    for (int i = 0; i < 10; ++i) {
      for (int k = 0; k < std::lround(0.1 / slice); ++k) y.run(slice);
      all.push_back(y.turn(servo));
    }
    return all;
  };
  const auto a = angles(0.1), b = angles(0.002);
  for (std::size_t i = 0; i < a.size(); ++i) CHECK_THAT(a[i], WithinAbs(b[i], 0.01));
}

TEST_CASE("a servo without power or pulses says so, and keeps its angle", "[motors]") {
  Yard y;
  const std::size_t key = y.part("contact", {1, 3}, {}, 1);
  const std::size_t servo = y.part("sg90", {3, 0, 2}), idle = y.part("sg90", {1, 0, kOpen}), dark = y.part("sg90", {4, 0, 2});
  y.program(kServoSketch + "void setup() { s.attach(13); s.write(120); }\nvoid loop() { delay(1000); }", {{-4, 1}, {-2, 4}, {13, 2}});
  y.start();
  y.run(1);
  CHECK_THAT(y.turn(servo), WithinAbs(120, 0.3));
  CHECK(y.trouble(idle) == "No pulses arrive at the signal pin");
  CHECK(y.boards.hasPower(y.circuit.analogItems[dark]) == false); // 3.3 V are not enough
  CHECK_THAT(y.turn(dark), WithinAbs(0, 1e-9));
  y.set(key, 0);
  y.run(0.5);
  CHECK(y.boards.hasPower(y.circuit.analogItems[servo]) == false);
  CHECK_THAT(y.turn(servo), WithinAbs(120, 0.3));
  y.set(key, 1);
  y.run(0.5);
  CHECK_THAT(y.turn(servo), WithinAbs(120, 0.3));
}

TEST_CASE("an L298N turns a motor in both directions, slower with PWM, and lets it stop", "[motors]") {
  for (const char *enable : {"pulses", "jumper"}) {
    CAPTURE(enable);
    const bool jumper = std::string(enable) == "jumper";
    Yard y;
    y.part("battery", {1, 0}, {12, 0.01});
    // 12V, GND, 5V, ENA, IN1, IN2, IN3, IN4, ENB, OUT1 to OUT4
    const std::size_t driver = y.part("l298n", {1, 0, 7, jumper ? kOpen : 2, 3, 4, kOpen, kOpen, kOpen, 5, 6, kOpen, kOpen});
    const std::size_t motor = y.part("motor", {5, 6}, {12, 200, 0.8});
    const std::string speed = jumper ? "" : "analogWrite(14, 128);", full = jumper ? "" : "analogWrite(14, 255);";
    y.program("void setup() { pinMode(26, OUTPUT); pinMode(27, OUTPUT); " + full + " digitalWrite(26, HIGH); delay(1000); digitalWrite(26, LOW); digitalWrite(27, HIGH); delay(1500); " + speed + " delay(1000); digitalWrite(27, LOW); }\nvoid loop() { delay(1000); }", {{14, 2}, {26, 3}, {27, 4}});
    y.start();
    CHECK_THAT(y.volts(7), WithinAbs(5, 0.05)); // its regulator
    y.run(0.95);
    const double forward = y.rpm(motor);
    CHECK(forward > 150); // about 1.5 V stay in the driver
    CHECK(forward < 185);
    y.run(1.5);
    CHECK_THAT(y.rpm(motor), WithinRel(-forward, 0.01));
    y.run(1);
    if (!jumper) {
      CHECK(y.rpm(motor) > -0.9 * forward);
      CHECK(y.rpm(motor) < -0.3 * forward);
    }
    y.run(1.5);
    CHECK_THAT(y.rpm(motor), WithinAbs(0, 20)); // at the end only friction brakes
    CHECK(y.trouble(driver).empty());
    CHECK(y.problems().empty());
  }
}

TEST_CASE("TB6612, DRV8833 and L293D follow their truth tables", "[motors]") {
  // Levels of the two inputs with the wanted voltage between the outputs; 9 is off.
  struct Row {
    int one, two;
    double volts;
  };
  const auto check = [](const char *type, double supply, std::vector<std::uint32_t> nets, const std::vector<Row> &rows, double within) {
    CAPTURE(type);
    for (const Row &row : rows) {
      CAPTURE(row.one, row.two);
      Yard y;
      y.part("ground", {0});
      y.part("battery", {1, 0}, {supply, 0.01});
      y.part("battery", {2, 0}, {5, 0.01});
      y.part("resistor", {5, 6}, {100});
      y.part("battery", {3, 0}, {row.one ? 3.3 : 0.1, 0.01});
      y.part("battery", {4, 0}, {row.two ? 3.3 : 0.1, 0.01});
      const std::size_t driver = y.part(type, nets);
      y.start();
      y.run(0.01);
      CHECK_THAT(y.volts(5) - y.volts(6), WithinAbs(row.volts == 9 ? 0 : row.volts * supply, within));
      if (row.volts == 9) CHECK(std::abs(y.volts(5)) < 0.1);
      CHECK(y.trouble(driver).empty());
    }
  };
  // VM, VCC, GND, STBY, PWMA, AIN1, AIN2, PWMB, BIN1, BIN2, AO1, AO2, BO1, BO2
  check("tb6612", 9, {1, 2, 0, 2, 2, 3, 4, kOpen, kOpen, kOpen, 5, 6, kOpen, kOpen}, {{0, 0, 9}, {1, 0, 1}, {0, 1, -1}, {1, 1, 0}}, 0.06);
  check("tb6612", 9, {1, 2, 0, 2, kOpen, 3, 4, kOpen, kOpen, kOpen, 5, 6, kOpen, kOpen}, {{1, 0, 0}, {0, 1, 0}}, 0.06); // PWMA LOW brakes
  // VM, GND, EEP, IN1 to IN4, OUT1 to OUT4
  check("drv8833", 6, {1, 0, kOpen, 3, 4, kOpen, kOpen, 5, 6, kOpen, kOpen}, {{0, 0, 9}, {1, 0, 1}, {0, 1, -1}, {1, 1, 0}}, 0.06);
  std::vector<std::uint32_t> chip(16, kOpen); // the second half of an L293D
  chip[8] = 2, chip[9] = 3, chip[14] = 4, chip[10] = 5, chip[13] = 6, chip[7] = 1, chip[15] = 2, chip[12] = 0;
  check("l293d", 12, chip, {{0, 0, 0}, {1, 0, 1}, {0, 1, -1}, {1, 1, 0}}, 1.9); // it keeps nearly 2 V
}

TEST_CASE("drivers say why they do nothing", "[motors]") {
  Yard y;
  y.part("ground", {0});
  y.part("battery", {1, 0}, {9, 0.01});
  y.part("battery", {2, 0}, {3.3, 0.01});
  const std::size_t standby = y.part("tb6612", {1, 2, 0, kOpen, 2, 2, 0, kOpen, kOpen, kOpen, 5, 6, kOpen, kOpen});
  const std::size_t dark = y.part("tb6612", {1, kOpen, 0, 2, 2, 2, 0, kOpen, kOpen, kOpen, 7, 8, kOpen, kOpen});
  const std::size_t asleep = y.part("drv8833", {1, 0, 0, 2, 0, kOpen, kOpen, 9, 10, kOpen, kOpen});
  const std::size_t off = y.part("l298n", {1, 0, kOpen, 0, 2, 0, kOpen, kOpen, 0, 11, 12, kOpen, kOpen});
  const std::size_t reset = y.part("a4988", {kOpen, kOpen, kOpen, kOpen, kOpen, kOpen, 2, 2, 1, 0, 13, 14, 15, 16, 2, 0});
  const std::size_t fast = y.part("drv8825", {kOpen, kOpen, kOpen, kOpen, kOpen, kOpen, 2, 2, 1, 0, 17, 18, 19, 20, kOpen, kOpen});
  for (std::uint32_t n = 5; n <= 19; n += 2) y.part("resistor", {n, n + 1}, {100});
  y.start();
  y.run(0.01);
  CHECK(y.trouble(standby).starts_with("STBY is LOW"));
  CHECK(y.trouble(dark).starts_with("VCC needs"));
  CHECK(y.trouble(asleep).starts_with("EEP is LOW"));
  CHECK(y.trouble(off).starts_with("ENA and ENB"));
  CHECK(y.trouble(reset).starts_with("RESET is LOW"));
  CHECK(y.trouble(fast).starts_with("RESET and SLEEP"));
  for (std::uint32_t n = 5; n <= 20; ++n) CHECK_THAT(y.volts(n), WithinAbs(0, 0.05));
}

namespace {

// ESP32 at 19, 18, 5 and 17 with an ULN2003 and a 28BYJ-48 of 5 V.
struct Geared : Yard {
  std::size_t motor, chip;
  explicit Geared(const std::string &text) {
    part("battery", {1, 0}, {5, 0.01});
    std::vector<std::uint32_t> nets(16, kOpen);
    for (std::uint32_t i = 0; i < 4; ++i) nets[i] = 2 + i, nets[15 - i] = 6 + i;
    nets[7] = 0, nets[8] = 1;
    chip = part("uln2003", nets);
    motor = part("byj48", {6, 7, 8, 9, 1});
    program(text, {{19, 2}, {18, 3}, {5, 4}, {17, 5}});
    start();
  }
};

} // namespace

TEST_CASE("Stepper turns a 28BYJ-48 by the steps that were asked", "[motors]") {
  Geared g("#include <Stepper.h>\nStepper m(2048, 19, 5, 18, 17);\nvoid setup() { m.setSpeed(12); m.step(512); delay(100); m.step(-256); }\nvoid loop() { delay(1000); }");
  const double start = g.turn(g.motor);
  g.run(1.35); // 512 steps with 409.6 in a second
  CHECK_THAT(g.turn(g.motor) - start, WithinAbs(90, 0.4));
  g.run(1);
  CHECK_THAT(g.turn(g.motor) - start, WithinAbs(45, 0.4));
  CHECK(g.amps(g.motor, 4) > 0.12); // two coils hold it
  CHECK(g.problems().empty());
}

TEST_CASE("a 28BYJ-48 loses steps that come too fast, or with too much load", "[motors]") {
  const auto turned = [](int rpm, double load, const char *pins) {
    Geared g("#include <Stepper.h>\nStepper m(2048, " + std::string(pins) + ");\nvoid setup() { m.setSpeed(" + std::to_string(rpm) + "); m.step(512); }\nvoid loop() { delay(1000); }");
    g.feel(g.motor, 0, load);
    g.run(512 * 60.0 / 2048 / rpm + 0.3);
    return g.turn(g.motor);
  };
  CHECK_THAT(turned(15, 0, "19, 5, 18, 17"), WithinAbs(90, 0.5));
  CHECK(std::abs(turned(30, 0, "19, 5, 18, 17")) < 45);
  CHECK(std::abs(turned(15, 100, "19, 5, 18, 17")) < 45);
  CHECK_THAT(turned(5, 40, "19, 5, 18, 17"), WithinAbs(90, 0.5));
  CHECK(std::abs(turned(10, 0, "19, 18, 5, 17")) < 2); // the usual mistake with the order
}

TEST_CASE("AccelStepper starts and stops softly at the right place", "[motors]") {
  Geared g("#include <AccelStepper.h>\nAccelStepper m(AccelStepper::HALF4WIRE, 19, 5, 18, 17);\nvoid setup() { Serial.begin(115200); m.setMaxSpeed(800); m.setAcceleration(800); m.moveTo(2048); }\n"
           "bool told; void loop() { m.run(); if (!told && m.distanceToGo() == 0) { told = true; Serial.println(millis()); } }");
  const double start = g.turn(g.motor);
  g.run(0.5);
  CHECK_THAT(g.turn(g.motor) - start, WithinAbs(100 * 360 / 4096.0, 1)); // a t^2 / 2
  g.run(3.5);
  CHECK_THAT(g.turn(g.motor) - start, WithinAbs(180, 0.4));
  CHECK_THAT(std::stod(g.output(g.esp)), WithinAbs(3560, 80)); // 2048 / 800 + 1 s
  CHECK(g.problems().empty());
}

TEST_CASE("AccelStepper with its other functions", "[motors]") {
  CHECK(outputOf("m.setMaxSpeed(1000); m.setAcceleration(5000); m.runToNewPosition(-300); Serial.print(m.currentPosition()); m.move(100); Serial.printf(\" %d %d\", m.targetPosition(), m.distanceToGo()); m.runToPosition(); Serial.printf(\" %d %d\", m.currentPosition(), m.isRunning()); m.setCurrentPosition(0); m.setSpeed(500); unsigned long t = millis(); while (millis() - t < 1001) m.runSpeed(); Serial.printf(\" %d\", m.currentPosition()); m.moveTo(5000); t = millis(); while (millis() - t < 300) m.run(); m.stop(); m.runToPosition(); Serial.print(m.currentPosition() < 1500 ? \" stopped\" : \" late\"); m.disableOutputs();",
                 "#include <AccelStepper.h>\nAccelStepper m(AccelStepper::DRIVER, 4, 5);") == "-300 -200 100 -200 0 500 stopped");
}

namespace {

struct Precise : Yard {
  std::size_t driver, motor;
  // GPIO 4 at STEP and 5 at DIR; net 2 has 3.3 V, 1 has 12 V.
  Precise(const char *type, const std::string &text, std::vector<bool> size = {false, false, false}, double limit = 1) {
    part("battery", {1, 0}, {12, 0.01});
    std::vector<std::uint32_t> nets{kOpen, size[0] ? 2u : kOpen, size[1] ? 2u : kOpen, size[2] ? 2u : kOpen, 9, 9, 3, 4, 1, 0, 5, 6, 7, 8, 2, 0};
    if (std::string(type) == "drv8825") nets[4] = nets[5] = 2, nets[14] = kOpen;
    driver = part(type, nets, {limit});
    motor = part("nema17", {7, 8, 6, 5}); // 1A 1B and 2A 2B
    program(text, {{-2, 2}, {4, 3}, {5, 4}});
    start();
  }
};
std::string steps(int number, int microseconds, bool back = false) {
  return "void setup() { pinMode(4, OUTPUT); pinMode(5, OUTPUT); digitalWrite(5, " + std::string(back ? "LOW" : "HIGH") + "); delay(20); for (int i = 0; i < " + std::to_string(number) + "; i++) { digitalWrite(4, HIGH); delayMicroseconds(" + std::to_string(microseconds) + "); digitalWrite(4, LOW); delayMicroseconds(" + std::to_string(microseconds) + "); } }\nvoid loop() { delay(1000); }";
}

} // namespace

TEST_CASE("an A4988 turns a NEMA 17 by whole steps and by parts of them", "[motors]") {
  const auto turned = [](const char *type, std::vector<bool> size, int number, bool back) {
    Precise p(type, steps(number, 500, back), std::move(size));
    p.run(0.015);
    const double start = p.turn(p.motor);
    p.run(number * 1e-3 + 0.05);
    CHECK(p.trouble(p.driver).empty());
    CHECK(p.problems().empty());
    return p.turn(p.motor) - start;
  };
  CHECK_THAT(turned("a4988", {false, false, false}, 200, false), WithinAbs(360, 0.1));
  CHECK_THAT(turned("a4988", {false, false, false}, 50, true), WithinAbs(-90, 0.1));
  CHECK_THAT(turned("a4988", {true, false, false}, 200, false), WithinAbs(180, 0.1));
  CHECK_THAT(turned("a4988", {false, true, false}, 200, false), WithinAbs(90, 0.1));
  CHECK_THAT(turned("a4988", {true, true, false}, 160, true), WithinAbs(-36, 0.1));
  CHECK_THAT(turned("a4988", {true, true, true}, 320, false), WithinAbs(36, 0.1));
  CHECK_THAT(turned("drv8825", {false, false, false}, 100, false), WithinAbs(180, 0.1));
  CHECK_THAT(turned("drv8825", {true, false, true}, 320, false), WithinAbs(18, 0.1));
}

TEST_CASE("an A4988 holds the current that was set, and takes only the power from the supply", "[motors]") {
  Precise p("a4988", "void setup() { }\nvoid loop() { delay(1000); }");
  p.run(0.1);
  const double share = std::sqrt(0.5);
  CHECK_THAT(std::abs(p.amps(p.motor, 0)), WithinRel(share, 0.001));
  CHECK_THAT(std::abs(p.amps(p.motor, 2)), WithinRel(share, 0.001));
  // Power in both coils and in the transistor below them, from 12 V, and what the chip itself needs.
  CHECK_THAT(p.amps(p.driver, 8), WithinRel(2 * 0.5 * 2.5 / 12 + 12 / 5e3, 0.02));
  CHECK(p.load(p.motor) < 1);

  Precise strong("a4988", "void setup() { }\nvoid loop() { delay(1000); }", {false, false, false}, 2);
  strong.run(0.1);
  CHECK(strong.load(strong.motor) < 1); // 1.4 A in each
  strong.circuit.analogParts[strong.motor].values = {1.2, 30}; // more than 12 V can do
  strong.apply();
  strong.run(0.1);
  CHECK_THAT(std::abs(strong.amps(strong.motor, 0)), WithinRel(12.0 / 30, 0.03));
  CHECK_THAT(strong.amps(strong.driver, 8), WithinRel(2 * 12.0 / 30, 0.05));
}

TEST_CASE("a NEMA 17 stands still when steps come too fast", "[motors]") {
  Precise p("a4988", steps(2000, 60));
  p.run(0.5);
  CHECK(std::abs(p.turn(p.motor)) < 180); // not ten turns
}

TEST_CASE("Stepper turns a NEMA 17 through an L298N", "[motors]") {
  Yard y;
  y.part("battery", {1, 0}, {12, 0.01});
  y.part("l298n", {1, 0, kOpen, kOpen, 2, 3, 4, 5, kOpen, 6, 7, 8, 9});
  const std::size_t motor = y.part("nema17", {6, 7, 8, 9}, {0.4, 30});
  y.program("#include <Stepper.h>\nStepper m(200, 26, 27, 14, 12);\nvoid setup() { m.setSpeed(60); m.step(100); }\nvoid loop() { delay(1000); }", {{26, 2}, {27, 3}, {14, 4}, {12, 5}});
  y.start();
  y.run(0.02);
  const double start = y.turn(motor);
  y.run(0.8);
  CHECK_THAT(std::abs(y.turn(motor) - start), WithinAbs(180, 8));
  CHECK(y.load(motor) < 1);
  CHECK(y.problems().empty());
}

// --- A servo without an end ---

TEST_CASE("the pulse for a servo without an end is its speed", "[motors]") {
  Yard y;
  const std::size_t servo = y.part("fs90r", {1, 0, 2});
  y.program(kServoSketch + "void setup() { s.attach(13); s.writeMicroseconds(1500); delay(500); s.writeMicroseconds(2000); delay(500); s.writeMicroseconds(1750); delay(500); s.write(0); delay(500); s.write(90); delay(500); s.write(180); delay(500); s.detach(); }\nvoid loop() { delay(1000); }", {{-4, 1}, {13, 2}});
  y.start();
  const auto after = [&](double seconds) {
    y.run(seconds);
    return y.speed(servo);
  };
  CHECK(after(0.4) == 0);
  CHECK(y.amps(servo) < 0.02);
  const double full = after(0.5);
  CHECK_THAT(full, WithinRel(80 + (y.volts(1) - 4.8) / 1.2 * 50, 0.01)); // 80 with 4.8 V, 130 with 6 V
  CHECK(y.amps(servo) > 0.05);
  const double half = after(0.5);
  CHECK((half > 0.3 * full && half < 0.7 * full));
  CHECK_THAT(after(0.5), WithinRel(-full, 0.02)); // write(0) is the other direction
  CHECK(after(0.5) == 0);                         // write(90) is not quite 1500 µs, but near enough
  CHECK_THAT(after(0.5), WithinRel(full, 0.02));
  CHECK(y.trouble(servo).empty());
  CHECK(after(0.8) == 0);
  CHECK(y.trouble(servo) == "No pulses arrive at the signal pin");
}

// --- Brushless motor ---

namespace {

const std::string kEsc = "#include <ESP32Servo.h>\nServo esc;\n";
struct Drone : Yard {
  std::size_t motor;
  Drone(const std::string &setup, const std::string &loop = "delay(1000);") {
    part("battery", {1, 0}, {11.1, 0.02});
    motor = part("bldc", {1, 0, 2, 3});
    program(kEsc + "void setup() { esc.attach(13, 1000, 2000); " + setup + " }\nvoid loop() { " + loop + " }", {{13, 2}});
    start();
  }
};

} // namespace

TEST_CASE("a brushless motor starts after two seconds at standstill, then follows the pulse", "[motors]") {
  Drone d("esc.writeMicroseconds(1000); delay(2500); esc.writeMicroseconds(1500); delay(1500); esc.writeMicroseconds(2000); delay(1500); esc.writeMicroseconds(1000);");
  d.run(2.4);
  CHECK(d.speed(d.motor) == 0);
  CHECK(d.trouble(d.motor).empty());
  CHECK_THAT(d.volts(3), WithinAbs(5, 0.05)); // it supplies the board, too
  d.run(1.5);
  CHECK_THAT(d.speed(d.motor), WithinRel(0.5 * 1000 * d.volts(1), 0.02)); // 1000 turns in a minute for each volt
  const double half = d.amps(d.motor);
  d.run(1.5);
  CHECK_THAT(d.speed(d.motor), WithinRel(1000 * d.volts(1), 0.02));
  CHECK_THAT(d.amps(d.motor), WithinAbs(8, 0.6));
  CHECK(d.amps(d.motor) > 5 * half); // a propeller needs much more for a little more speed
  d.run(2);
  CHECK(d.speed(d.motor) < 50);
}

TEST_CASE("a brushless motor that does not start says why", "[motors]") {
  Drone early("esc.writeMicroseconds(1600);");
  early.run(3);
  CHECK(early.speed(early.motor) == 0);
  CHECK(early.trouble(early.motor) == "It waits for the pulse of standstill: writeMicroseconds(1000) for two seconds");
  Drone silent("esc.detach();");
  silent.run(0.5);
  CHECK(silent.trouble(silent.motor) == "No pulses arrive at the signal pin");
  // Without pulses it stops, and wants to be started again.
  Drone lost("esc.writeMicroseconds(1000); delay(2500); esc.writeMicroseconds(1500); delay(1000); esc.detach(); delay(1000); esc.attach(13, 1000, 2000); esc.writeMicroseconds(1500);");
  lost.run(3.4);
  CHECK(lost.speed(lost.motor) > 5000);
  lost.run(1);
  CHECK(lost.speed(lost.motor) < 100);
  lost.run(2);
  CHECK(lost.speed(lost.motor) < 100);
  CHECK(lost.trouble(lost.motor).starts_with("It waits for the pulse"));
}

// --- Sixteen outputs for servos ---

namespace {

constexpr std::uint32_t kOut = 60;
struct Sixteen : Station {
  std::size_t chip;
  Sixteen(const std::string &setup, const std::string &loop, std::uint32_t enable = kOpen, std::vector<std::pair<int, std::uint32_t>> more = {}) {
    std::vector<std::uint32_t> nets{kPlus, 0, kScl, kSda, enable};
    for (std::uint32_t i = 0; i < 16; ++i) nets.push_back(kOut + i);
    chip = add("pca9685", nets);
    more.insert(more.end(), kBus.begin(), kBus.end());
    program("#include <Wire.h>\n#include <Adafruit_PWMServoDriver.h>\nAdafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver();", setup, loop, more);
  }
  bool isHigh(std::uint32_t channel) const { return volts(kOut + channel) > 1.6; }
};

} // namespace

TEST_CASE("a PCA9685 moves servos by itself", "[motors]") {
  Sixteen s("pwm.begin(); pwm.setOscillatorFrequency(25000000); pwm.setPWMFreq(50); pwm.setPWM(0, 0, 307); pwm.writeMicroseconds(15, 2000);", "delay(1000);", kOpen, {{-4, 5}});
  const std::size_t a = s.part("sg90", {5, 0, kOut}), b = s.part("sg90", {5, 0, kOut + 15});
  s.start();
  s.run(1.2);
  const auto turn = [&](std::size_t p) { return s.boards.turn(s.circuit.analogItems[p], s.analog.time()).value_or(-1); };
  const double tick = 122 * 0.04; // microseconds; 25 MHz divided by 122 is what comes closest to 50 Hz
  CHECK_THAT(turn(a), WithinAbs((307 * tick - 544) / (2400 - 544) * 180, 0.3));
  CHECK_THAT(turn(b), WithinAbs((std::floor(2000 / tick) * tick - 544) / (2400 - 544) * 180, 0.3));
  CHECK(s.notes() == "");
}

TEST_CASE("the pulses of a PCA9685 have the right length and place", "[motors]") {
  Sixteen s("pinMode(34, INPUT); pinMode(35, INPUT); Serial.print(pwm.begin()); pwm.setPWMFreq(200); Serial.println(pwm.readPrescale()); pwm.setPWM(1, 0, 1024); pwm.setPWM(2, 1024, 3072);",
            "long one = pulseIn(34, HIGH), gap = pulseIn(34, LOW); while (digitalRead(34)); while (!digitalRead(34)); unsigned long t = micros(); while (!digitalRead(35)); long later = micros() - t; long two = pulseIn(35, HIGH);"
            " Serial.printf(\"%ld %ld %ld %ld %d\\n\", one, gap, later, two, pwm.getPWM(2, true));", kOpen, {{34, kOut + 1}, {35, kOut + 2}});
  const auto got = s.numbers();
  CHECK(s.first.starts_with("130\r\n")); // begin() is 1, the divider 30
  const double tick = 31 * 0.04;
  REQUIRE(got.size() == 5);
  CHECK_THAT(got[0], WithinAbs(1024 * tick, 5));
  CHECK_THAT(got[1], WithinAbs(3072 * tick, 5));
  CHECK_THAT(got[2], WithinAbs(1024 * tick, 5));
  CHECK_THAT(got[3], WithinAbs(2048 * tick, 5));
  CHECK(got[4] == 3072);
}

TEST_CASE("outputs of a PCA9685 can be on or off all the time", "[motors]") {
  Sixteen s("pwm.begin(); pwm.setPin(0, 4095); pwm.setPin(1, 0); pwm.setPin(2, 0, true); pwm.setPin(3, 4095, true); pwm.setPWM(4, 4096, 0); pwm.setPWM(5, 0, 4096);", "delay(500); pwm.sleep(); delay(500); pwm.wakeup();");
  s.run(0.3);
  for (const std::uint32_t on : {0u, 2u, 4u}) CHECK(s.isHigh(on));
  for (const std::uint32_t off : {1u, 3u, 5u, 6u, 15u}) CHECK_FALSE(s.isHigh(off));
  s.run(0.5);
  CHECK_FALSE(s.isHigh(0)); // it sleeps
  s.run(0.5);
  CHECK(s.isHigh(0));
}

TEST_CASE("OE of a PCA9685 switches all outputs off", "[motors]") {
  Sixteen s("pinMode(4, OUTPUT); digitalWrite(4, LOW); pwm.begin(); pwm.setPin(7, 4095);", "delay(200); digitalWrite(4, HIGH); delay(200); digitalWrite(4, LOW);", 5, {{4, 5}});
  const auto trouble = [&] { return s.boards.trouble(s.circuit.analogItems[s.chip], s.analog.time()); };
  s.run(0.15);
  CHECK(s.isHigh(7));
  CHECK(trouble() == "");
  s.run(0.2);
  CHECK_FALSE(s.isHigh(7));
  CHECK(trouble() == "OE is HIGH, so all outputs are off");
  s.run(0.2);
  CHECK(s.isHigh(7));
}

TEST_CASE("two PCA9685 have different addresses", "[motors]") {
  Station s;
  std::vector<std::uint32_t> nets{kPlus, 0, kScl, kSda, kOpen};
  nets.resize(21, kOpen);
  nets[5] = kOut;
  s.add("pca9685", nets, {0});
  nets[5] = kOut + 1;
  s.add("pca9685", nets, {1});
  s.program("#include <Adafruit_PWMServoDriver.h>\nAdafruit_PWMServoDriver a(0x40), b(0x41, Wire);", "a.begin(); b.begin(); a.setPin(0, 4095); b.setPin(0, 0);", "Serial.println(1); delay(100);", kBus);
  s.numbers();
  CHECK(s.volts(kOut) > 3);
  CHECK(s.volts(kOut + 1) < 0.1);
  CHECK(s.notes() == "");
}
