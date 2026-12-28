// SPDX-License-Identifier: GPL-3.0-or-later
// Programs that run in a circuit.
#include "core/components.h"
#include "io/bridge.h"
#include "mcu/program.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr std::uint32_t kOpen = io::Circuit::kOpen;

const core::Registry &registry() {
  static const core::Registry all = [] {
    core::Registry r;
    core::registerComponents(r);
    return r;
  }();
  return all;
}

struct Bench {
  io::Circuit circuit;
  std::optional<core::Simulator> digital;
  analog::Simulator analog;
  io::Bridge bridge;
  io::Boards boards;
  io::Boards::Programs programs;
  double longest = 8e-3;

  explicit Bench(std::uint32_t digitalNets = 0) { circuit.digitalNets = circuit.netCount = digitalNets; }
  std::size_t part(const char *type, std::vector<std::uint32_t> nets, std::vector<double> values = {}, double setting = 0) {
    const analog::PartType *found = analog::findPartType(type);
    REQUIRE(found);
    if (values.empty())
      for (const analog::Parameter &p : found->parameters) values.push_back(p.standard);
    for (const std::uint32_t net : nets)
      if (net != kOpen) circuit.netCount = std::max(circuit.netCount, net + 1);
    circuit.analogParts.push_back({found, std::move(values), setting, std::move(nets)});
    circuit.analogItems.push_back(static_cast<io::ItemId>(1000 + circuit.analogItems.size()));
    return circuit.analogParts.size() - 1;
  }
  // GPIO numbers with their nets; -1 is ground, -2 is 3V3, -3 is EN.
  io::ItemId board(const std::string &program, const std::vector<std::pair<int, std::uint32_t>> &wires) {
    const io::BoardType *type = io::findBoard("esp32");
    std::vector<std::uint32_t> nets(type->pins.size(), kOpen);
    for (const auto &[gpio, net] : wires)
      nets[gpio == -1 ? 13U : gpio == -2 ? 29U : gpio == -3 ? 0U : static_cast<std::size_t>(std::find(type->pins.begin(), type->pins.end(), gpio) - type->pins.begin())] = net;
    const io::ItemId id = circuit.analogItems.at(part("esp32", nets));
    const mcu::Compiled result = mcu::compile(program, type->board);
    if (!result.errors.empty()) FAIL(result.errors[0].line << ": " << result.errors[0].text);
    programs[id] = result.program;
    return id;
  }
  void apply() {
    std::vector<analog::Part> parts = circuit.analogParts;
    for (analog::Part &p : bridge.parts(*digital)) parts.push_back(std::move(p));
    boards.drive(parts);
    analog.setCircuit(std::move(parts), circuit.netCount);
    bridge.takeVoltages(*digital, analog);
    boards.takeLevels(analog.solution());
  }
  void start() {
    digital.emplace(io::buildNetlist(circuit, registry()));
    bridge = io::Bridge(circuit, registry());
    boards.set(circuit, programs, 0);
    analog.setLongestStep(longest);
    apply();
    bridge.restart(*digital, analog);
  }
  void run(double seconds, const std::function<void(double)> &observe = {}, const std::function<bool()> &goOn = {}) {
    bridge.run(*digital, analog, seconds, {1000, observe, goOn, &boards});
    REQUIRE(analog.solution().faults.empty());
  }
  void set(std::size_t p, double setting) {
    circuit.analogParts[p].setting = setting;
    apply();
  }
  std::string output(io::ItemId id) { return boards.machine(id)->takeOutput(); }
  double volts(std::uint32_t n) const { return analog.solution().voltages.at(n).value_or(std::numeric_limits<double>::quiet_NaN()); }
  double amps(std::size_t p, std::size_t pin = 0) const { return analog.solution().parts.at(p).currents.at(pin); }
};

const std::string kSerial = "Serial.begin(2000000); ";

} // namespace

TEST_CASE("blink: a program lights an LED", "[boards]") {
  Bench b;
  b.board("void setup() { pinMode(4, OUTPUT); }\nvoid loop() { digitalWrite(4, HIGH); delay(500); digitalWrite(4, LOW); delay(500); }", {{4, 1}, {-1, 0}});
  b.part("resistor", {1, 2}, {220});
  const auto led = b.part("lightdiode", {2, 0});
  b.start();
  double on = 0;
  for (int i = 0; i < 30; ++i) {
    b.run(0.1, [&](double seconds) {
      if (b.amps(led) > 1e-3) on += seconds;
    });
    INFO(i);
    if (i % 10 == 2) CHECK_THAT(b.amps(led), WithinRel((3.3 - 1.96) / 255, 0.05)); // 30 ohms are in the pin, 5 in the LED
    if (i % 10 == 7) CHECK(std::abs(b.amps(led)) < 1e-9);
  }
  CHECK_THAT(on, WithinAbs(1.5, 1e-4));
}

TEST_CASE("button: a program reads a button with its pull-up resistor", "[boards]") {
  Bench b;
  const auto id = b.board("void setup() { pinMode(4, INPUT_PULLUP); pinMode(2, OUTPUT); }\nvoid loop() { digitalWrite(2, !digitalRead(4)); }", {{4, 1}, {-1, 0}});
  const auto button = b.part("contact", {1, 0});
  b.start();
  b.run(0.01);
  CHECK_THAT(b.volts(1), WithinAbs(3.3, 1e-6));
  CHECK(b.boards.machine(id)->pin(2).volts == 0);
  b.set(button, 1);
  b.run(1e-4);
  CHECK(b.boards.machine(id)->pin(2).volts > 3);
  b.set(button, 0);
  b.run(1e-4);
  CHECK(b.boards.machine(id)->pin(2).volts == 0);
  CHECK(b.boards.machine(id)->notes().empty());
}

TEST_CASE("potentiometer: a program measures a voltage", "[boards]") {
  Bench b;
  const auto id = b.board("void setup() { " + kSerial + "}\nvoid loop() { Serial.println(analogRead(34)); delay(100); }", {{34, 1}, {-1, 0}, {-2, 2}});
  const auto pot = b.part("potentiometer", {2, 0, 1}, {10e3}, 0.5);
  b.start();
  b.run(0.05);
  CHECK(b.output(id) == "2047\r\n"); // the supply of the board has 0.1 ohms
  b.set(pot, 0.25);
  b.run(0.1);
  CHECK(b.output(id) == "3071\r\n");
  b.set(pot, 1);
  b.run(0.1);
  CHECK(b.output(id) == "0\r\n");
}

TEST_CASE("a level changes for the program at the right moment", "[boards]") {
  // GPIO 4 charges 1 µF over 10 kΩ. GPIO 5 becomes HIGH at three quarters of
  // 3.3 V, after R * C * ln(4).
  const double expected = 10'030 * 1e-6 * std::log(4) * 1e6;
  const auto measure = [](const std::string &wait, int slices) {
    Bench b;
    const auto id = b.board("volatile unsigned long t = 0;\nvoid up() { t = micros(); }\nvoid setup() { " + kSerial + "pinMode(5, INPUT); pinMode(4, OUTPUT); attachInterrupt(5, up, RISING); delay(3); unsigned long start = micros(); digitalWrite(4, HIGH); " + wait + " Serial.print(t - start); }\nvoid loop() { }", {{4, 1}, {5, 2}, {-1, 0}});
    b.part("resistor", {1, 2}, {10e3});
    b.part("capacitor", {2, 0}, {1e-6});
    b.start();
    for (int i = 0; i < slices; ++i) b.run(0.06 / slices);
    return b.output(id);
  };
  const std::string polled = measure("while (!digitalRead(5)) { } t = micros();", 1), interrupted = measure("delay(50);", 1);
  CHECK_THAT(std::stod(polled), WithinAbs(expected, 12));
  CHECK_THAT(std::stod(interrupted), WithinAbs(expected, 12));
  CHECK(measure("while (!digitalRead(5)) { } t = micros();", 37) == polled);
  CHECK(measure("delay(50);", 37) == interrupted);
}

TEST_CASE("the result does not depend on how a time is divided", "[boards]") {
  const auto record = [](int slices, bool interrupted) {
    Bench b;
    const auto id = b.board("void setup() { " + kSerial + "analogWrite(4, 90); }\nint n = 0;\nvoid loop() { Serial.println(analogRead(34)); digitalWrite(18, n++ % 3 == 0); pinMode(18, OUTPUT); if (n % 5 == 0) analogWrite(4, n); delayMicroseconds(700); }", {{4, 1}, {34, 2}, {18, 3}, {-1, 0}});
    b.part("resistor", {1, 2}, {1e3});
    b.part("capacitor", {2, 0}, {1e-6});
    b.part("resistor", {3, 2}, {4.7e3});
    b.start();
    int asked = 0;
    const std::function<bool()> goOn = interrupted ? std::function<bool()>([&asked] { return ++asked % 3 != 0; }) : nullptr;
    double left = 0.05;
    while (left > 1e-9) {
      const double before = b.analog.time();
      b.run(std::min(left, 0.05 / slices), {}, goOn);
      if (!interrupted) left -= 0.05 / slices;
      else left -= b.analog.time() - before + 1e-12;
    }
    return b.output(id);
  };
  const std::string once = record(1, false);
  CHECK(std::count(once.begin(), once.end(), '\n') > 55);
  CHECK(record(83, false) == once);
}

TEST_CASE("a program and digital chips work together", "[boards]") {
  // GPIO 4 -> inverter -> GPIO 5 (5 V would be too much, but the level is right).
  Bench b(2);
  b.circuit.parts.push_back({1, "not", {}, {0, 1}});
  const auto id = b.board("void setup() { " + kSerial + "pinMode(4, OUTPUT); pinMode(5, INPUT); for (int i = 0; i < 4; i++) { digitalWrite(4, i % 2); delay(5); Serial.print(digitalRead(5)); } }\nvoid loop() { }", {{4, 0}, {5, 1}, {-1, 2}});
  b.start();
  b.run(0.05);
  CHECK(b.output(id) == "1010");
}

TEST_CASE("two boards talk over a wire", "[boards]") {
  Bench b;
  b.board("void setup() { pinMode(4, OUTPUT); }\nvoid loop() { delay(2); digitalWrite(4, HIGH); delayMicroseconds(300); digitalWrite(4, LOW); }", {{4, 1}, {-1, 0}});
  const auto listener = b.board("void setup() { " + kSerial + "pinMode(5, INPUT); }\nvoid loop() { Serial.println(pulseIn(5, HIGH)); }", {{5, 1}, {-1, 0}});
  b.start();
  b.run(0.0095);
  std::string text = b.output(listener);
  CHECK(std::count(text.begin(), text.end(), '\n') >= 3);
  for (std::size_t at = 0; at < text.size(); at = text.find('\n', at) + 1) CHECK_THAT(std::stod(text.substr(at)), WithinAbs(300, 10));
}

TEST_CASE("the enable pin starts a program again", "[boards]") {
  Bench b;
  const auto id = b.board("void setup() { " + kSerial + "Serial.print(millis()); pinMode(4, OUTPUT); digitalWrite(4, HIGH); }\nvoid loop() { }", {{-3, 1}, {4, 2}, {-1, 0}});
  const auto button = b.part("contact", {1, 0});
  b.part("resistor", {2, 0}, {1000});
  b.start();
  b.run(0.01);
  CHECK(b.volts(2) > 3);
  b.set(button, 1);
  b.run(0.01);
  CHECK(b.volts(2) < 0.1);
  b.output(id);
  b.set(button, 0);
  b.run(0.01);
  CHECK(b.volts(2) > 3);
  CHECK(b.output(id) == "0");
}

TEST_CASE("a program with a mistake stops alone, and one that never waits does not block", "[boards]") {
  Bench b;
  const auto id = b.board("int a[2];\nvoid setup() { pinMode(4, OUTPUT); digitalWrite(4, HIGH); delay(5); }\nvoid loop() { for (int i = 0; ; i++) a[i] = i; }", {{4, 1}, {-1, 0}});
  b.part("resistor", {1, 0}, {1000});
  b.start();
  b.run(0.004);
  CHECK(b.volts(1) > 3);
  b.run(0.01);
  REQUIRE(b.boards.machine(id)->error());
  CHECK(b.boards.machine(id)->error()->line == 3);
  CHECK_THAT(b.analog.time(), WithinAbs(0.014, 1e-9));

  Bench busy;
  busy.board("void setup() { while (true) { } }\nvoid loop() { }", {{-1, 0}});
  busy.start();
  int asked = 0;
  busy.run(10, {}, [&asked] { return ++asked < 5; });
  CHECK(asked < 10);
  CHECK(busy.analog.time() < 0.1);
}

TEST_CASE("inputs that nothing decides are explained", "[boards]") {
  Bench b;
  const auto id = b.board("void setup() { " + kSerial + "pinMode(4, INPUT); digitalRead(4); Serial.print(analogRead(34)); pinMode(5, INPUT_PULLUP); Serial.print(digitalRead(5)); }\nvoid loop() { }", {{4, 1}, {-1, 0}});
  b.part("contact", {1, 0});
  b.start();
  b.run(0.01);
  CHECK(b.output(id) == "01");
  REQUIRE(b.boards.machine(id)->notes().size() == 2);
  CHECK(b.boards.machine(id)->notes()[0].text.starts_with("Nothing decides the level of GPIO 4"));
  CHECK(b.boards.machine(id)->notes()[1].text.starts_with("Nothing decides the voltage at GPIO 34"));
}
