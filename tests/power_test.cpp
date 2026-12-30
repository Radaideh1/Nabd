// SPDX-License-Identifier: GPL-3.0-or-later
// Sleep, batteries and what a node needs.
#include "station.h"
#include "io/power.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using Catch::Matchers::WithinAbs;

TEST_CASE("a deep sleep starts the program again and keeps RTC variables", "[power]") {
  test::Bench b;
  const io::ItemId a = b.board(
      "RTC_DATA_ATTR int boots = 0;\nint other = 0;\n"
      "void setup() { Serial.begin(2000000); boots++; other++; Serial.printf(\"%d %d %d\\n\", boots, other, esp_sleep_get_wakeup_cause());\n"
      "esp_sleep_enable_timer_wakeup(100000ULL); Serial.flush(); esp_deep_sleep_start(); }\nvoid loop() {}",
      {});
  b.start();
  b.run(0.25);
  if (const auto &error = b.boards.machine(a)->error()) FAIL("line " << error->line << ": " << error->text);
  CHECK(b.output(a) == "1 1 0\n2 1 4\n3 1 4\n"); // other starts again, boots goes on
  CHECK(b.boards.machine(a)->sleeping() == 2);
}

TEST_CASE("a pin wakes a board out of a light sleep", "[power]") {
  test::Bench b;
  // A push button from GPIO 4 to 3.3 V.
  const std::size_t key = b.part("pushcontact", {10, 2}, {}, 0);
  const io::ItemId a = b.board(
      "void setup() { Serial.begin(2000000); pinMode(4, INPUT_PULLDOWN); esp_sleep_enable_ext0_wakeup(GPIO_NUM_4, 1);\n"
      "Serial.println(\"sleep\"); esp_light_sleep_start(); Serial.println(esp_sleep_get_wakeup_cause()); }\nvoid loop() { delay(1000); }",
      {{4, 10}, {-2, 2}});
  b.start();
  b.run(0.1);
  CHECK(b.output(a) == "sleep\r\n");
  CHECK(b.boards.machine(a)->sleeping() == 1);
  b.set(key, 1);
  b.run(0.1);
  CHECK(b.output(a) == "2\r\n"); // what came since the last look
}

TEST_CASE("without USB a board takes its current from the battery", "[power]") {
  test::Bench b;
  const std::size_t supply = b.part("vsource", {10, 0}, {3.3});
  const io::ItemId a = b.board("void setup() { pinMode(4, OUTPUT); digitalWrite(4, HIGH); delay(100); digitalWrite(4, LOW); delay(100); esp_light_sleep_start(); }\nvoid loop() {}",
                               {{-1, 0}, {-2, 10}, {4, 11}});
  b.part("resistor", {11, 0}, {330});
  for (std::size_t i = 0; i < b.circuit.analogParts.size(); ++i)
    if (b.circuit.analogItems[i] == a) b.circuit.analogParts[i].values = {0};
  b.start();
  const auto taken = [&] { return std::abs(b.analog.solution().parts.at(supply).currents.at(0)); };
  b.run(0.05);
  CHECK_THAT(taken(), WithinAbs(0.045 + 3.3 / 360, 0.001)); // the processor and the pin with 330 Ω behind 30 Ω
  b.run(0.1);
  CHECK_THAT(taken(), WithinAbs(0.045, 0.001));
  b.run(0.1);
  CHECK_THAT(taken(), WithinAbs(0.0008, 0.0001)); // light sleep
}

TEST_CASE("a board stops when its supply is too low", "[power]") {
  test::Bench b;
  const std::size_t supply = b.part("vsource", {10, 0}, {2.0});
  const io::ItemId a = b.board("void setup() { Serial.begin(2000000); Serial.println(\"up\"); }\nvoid loop() {}", {{-1, 0}, {-2, 10}});
  for (std::size_t i = 0; i < b.circuit.analogParts.size(); ++i)
    if (b.circuit.analogItems[i] == a) b.circuit.analogParts[i].values = {0};
  b.start();
  b.run(0.05);
  CHECK(b.output(a).empty());
  CHECK(b.boards.current(a) == 0);
  b.circuit.analogParts[supply].values = {3.3};
  b.apply();
  b.run(0.05);
  CHECK(b.output(a) == "up\r\n");
}

TEST_CASE("a battery runs empty as its charge is taken", "[power]") {
  test::Bench b;
  const std::size_t cell = b.part("lipo", {1, 0}, {0.001, 100}); // 1 mAh, full
  b.part("resistor", {1, 0}, {420});
  b.part("ground", {0});
  b.start();
  const analog::PartType &type = *analog::findPartType("lipo");
  const auto percent = [&] { return *type.reading(b.circuit.analogParts[cell], b.analog.solution().parts.at(cell)); };
  b.run(0.001);
  CHECK_THAT(b.volts(1), WithinAbs(4.2, 0.01));
  // 3.6 coulombs at 4.2 V / 420 ohm = 10 mA, falling with the voltage: after
  // 100 s, U = 4.2 V * exp(-t / (R C)) with C = 3 F.
  b.run(100);
  CHECK_THAT(b.volts(1), WithinAbs(4.2 * std::exp(-100 / (420.1 * 3)), 0.01));
  CHECK(percent() < 80);
  CHECK(percent() > 60);
}

TEST_CASE("a charger fills a battery with its current and stops at 4.2 V", "[power]") {
  test::Bench b;
  b.part("vsource", {1, 0}, {5});
  b.part("tp4056", {1, 0, 2, 0}, {0.5});
  const std::size_t cell = b.part("lipo", {2, 0}, {0.001, 20});
  b.part("ground", {0});
  b.start();
  b.run(0.01);
  CHECK_THAT(std::abs(b.analog.solution().parts.at(cell).currents.at(0)), WithinAbs(0.5, 0.03));
  b.run(20);
  CHECK_THAT(b.volts(2), WithinAbs(4.2, 0.06));
  CHECK(std::abs(b.analog.solution().parts.at(cell).currents.at(0)) < 0.02);
}

TEST_CASE("a solar cell gives current with light, a supervisor tells a low supply", "[power]") {
  test::Bench b;
  const std::size_t sun = b.part("solar", {1, 0}, {}, 1);
  const std::size_t load = b.part("resistor", {1, 0}, {10});
  b.part("supervisor", {3, 0, 2}, {});
  const std::size_t source = b.part("vsource", {3, 0}, {3.3});
  b.part("resistor", {3, 2}, {10000});
  b.part("ground", {0});
  b.start();
  b.run(0.01);
  CHECK_THAT(b.volts(1), WithinAbs(2.0, 0.05)); // 200 mA into 10 ohm
  CHECK(b.volts(2) > 3.2);
  b.set(sun, 0.5);
  b.circuit.analogParts[source].values = {2.5};
  b.apply();
  b.run(0.01);
  CHECK_THAT(b.volts(1), WithinAbs(1.0, 0.05));
  CHECK(b.volts(2) < 0.1);
  CHECK(load > 0);
}

TEST_CASE("a fuse that recovers opens with too much current and closes again", "[power]") {
  test::Bench b;
  b.part("vsource", {1, 0}, {5});
  b.part("polyfuse", {1, 2}, {0.5});
  const std::size_t load = b.part("resistor", {2, 0}, {2}); // 2.2 A
  b.part("ground", {0});
  b.start();
  b.run(0.01);
  CHECK(b.volts(2) > 4);
  b.run(2);
  CHECK(b.volts(2) < 0.1);
  b.circuit.analogParts[load].values = {1000};
  b.apply();
  b.run(10);
  CHECK(b.volts(2) > 4.9);
}

TEST_CASE("a suppressor cuts off a voltage that is too high", "[power]") {
  test::Bench b;
  b.part("vsource", {1, 0}, {12});
  b.part("resistor", {1, 2}, {100});
  b.part("tvs", {2, 0}, {6});
  b.part("ground", {0});
  b.start();
  b.run(0.01);
  CHECK_THAT(b.volts(2), WithinAbs(6.0, 0.15));
}

TEST_CASE("a converter takes from its input what its output needs", "[power]") {
  test::Bench b;
  const std::size_t source = b.part("vsource", {1, 0}, {3.7});
  b.part("mt3608", {1, 0, 2, 0}, {5});
  b.part("resistor", {2, 0}, {50}); // 100 mA, 0.5 W
  b.part("ground", {0});
  b.start();
  b.run(0.01);
  b.run(0.01);
  CHECK_THAT(b.volts(2), WithinAbs(5.0, 0.05));
  CHECK_THAT(std::abs(b.analog.solution().parts.at(source).currents.at(0)), WithinAbs(0.5 / 0.85 / 3.7 + 0.002, 0.003));
}

TEST_CASE("a program reads the voltage and the charge of its battery", "[power]") {
  test::Bench b;
  b.part("lipo", {10, 0}, {2, 50});
  b.part("max17048", {10, 0, 11, 12}, {});
  const io::ItemId a = b.board(
      "#include <Adafruit_MAX1704X.h>\nAdafruit_MAX17048 gauge;\n"
      "void setup() { Serial.begin(2000000); if (!gauge.begin()) Serial.println(\"none\"); Serial.printf(\"%.2f %.0f\\n\", gauge.cellVoltage(), gauge.cellPercent()); }\nvoid loop() {}",
      {{-1, 0}, {22, 11}, {21, 12}});
  b.start();
  b.run(0.05);
  if (const auto &error = b.boards.machine(a)->error()) FAIL("line " << error->line << ": " << error->text);
  CHECK(b.output(a) == "3.60 50\n");
}

// The test that says the step is done: the reported life of a node agrees with
// the calculation by hand.
TEST_CASE("the report tells how long a node runs on its battery", "[power]") {
  test::Bench b;
  b.part("lipo", {10, 0}, {2, 100});
  // It works for a tenth of a second and then sleeps for 0.9 s.
  const io::ItemId a = b.board(
      "void setup() { delay(100); esp_sleep_enable_timer_wakeup(900000ULL); esp_deep_sleep_start(); }\nvoid loop() {}",
      {{-1, 0}, {-2, 10}});
  for (std::size_t i = 0; i < b.circuit.analogParts.size(); ++i)
    if (b.circuit.analogItems[i] == a) b.circuit.analogParts[i].values = {0};
  b.start();
  io::PowerMeter meter;
  double before = 0;
  for (int i = 0; i < 1000; ++i) {
    b.run(0.01);
    meter.observe(b.circuit, b.analog, b.boards, b.analog.time() - before);
    before = b.analog.time();
  }
  // By hand: (0.1 s at 45 mA + 0.9 s at 10 uA) / 1 s = 4.509 mA.
  const auto batteries = meter.batteries();
  REQUIRE(batteries.size() == 1);
  CHECK_THAT(batteries[0].amperes, WithinAbs(0.004509, 0.0002));
  CHECK_THAT(batteries[0].hoursFull, WithinAbs(2 / 0.004509, 25)); // about 18 days
  REQUIRE_FALSE(meter.uses().empty());
  CHECK(meter.uses().front().item == a);
}

TEST_CASE("a solar cell charges a battery through a charger", "[power]") {
  test::Bench b;
  b.part("solar", {1, 0}, {}, 1);
  b.part("tp4056", {1, 0, 2, 0}, {});
  const std::size_t cell = b.part("lipo", {2, 0}, {0.05, 20});
  b.part("voltmeter", {2, 0});
  b.part("ground", {0});
  b.start();
  for (const analog::Fault &f : b.analog.solution().faults) WARN("fault " << static_cast<int>(f.kind));
  b.run(1);
  INFO("time " << b.analog.time() << " solar " << b.volts(1) << " V");
  CHECK(b.analog.solution().parts.at(cell).currents.at(0) > 0.1); // into the plus
}
