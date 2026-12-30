// SPDX-License-Identifier: GPL-3.0-or-later
// Sleep, batteries and what a node needs.
#include "station.h"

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
