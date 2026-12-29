// SPDX-License-Identifier: GPL-3.0-or-later
// Clocks with a battery and the memory chip beside them.
#include "station.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

using Catch::Matchers::WithinAbs;
using namespace test;

namespace {

const std::string kLines = "#include <RTClib.h>\nRTC_DS3231 rtc;";
// Runs for a while and gives all that it sent.
std::string textOf(Station &b, double seconds) {
  b.run(seconds);
  if (const auto &error = b.boards.machine(b.esp)->error()) return std::to_string(error->line) + ": " + error->text;
  std::string text = b.output(b.esp);
  std::erase(text, '\r');
  return text;
}

} // namespace

TEST_CASE("dates of RTClib", "[clocks]") {
  Station b;
  b.program("#include <RTClib.h>", R"(
    DateTime a(2028, 2, 28, 23, 59, 58);
    Serial.println((a + TimeSpan(3)).timestamp());
    Serial.println((a + TimeSpan(2, 0, 0, 2)).timestamp());
    Serial.println(a.unixtime());
    Serial.println(a.dayOfTheWeek());
    Serial.println(DateTime(F(__DATE__), F(__TIME__)).timestamp());
    Serial.println(DateTime("2031-12-24T18:30:05").timestamp(DateTime::TIMESTAMP_TIME));
    Serial.println((DateTime(2027, 3, 1) - DateTime(2027, 2, 1)).days());
    char text[] = "DDD, DD MMM YYYY hh:mm:ss AP";
    Serial.println(DateTime(2027, 1, 1, 15, 4, 5).toString(text));
    Serial.println(DateTime(2027, 2, 29).isValid());
    Serial.println(DateTime(2027, 1, 1) < DateTime(2027, 1, 2));)",
            "delay(1000);");
  CHECK(textOf(b, 0.2) == "2028-02-29T00:00:01\n2028-03-02T00:00:00\n1835395198\n1\n2027-01-01T12:00:00\n18:30:05\n28\nFri, 01 Jan 2027 03:04:05 PM\n0\n1\n");
}

TEST_CASE("a DS3231 begins with the date in its values", "[clocks]") {
  Station b;
  b.add("ds3231", {kPlus, 0, kScl, kSda, kData}, {2028, 2, 29, 23, 59});
  b.circuit.analogParts[0].setting = 0.5;
  b.program(kLines, "rtc.begin(); Serial.println(rtc.lostPower()); Serial.println(rtc.now().timestamp()); Serial.println(rtc.getTemperature()); delay(60000); Serial.println(rtc.now().timestamp()); Serial.println(rtc.now().dayOfTheWeek());", "delay(1000);", kBus);
  CHECK(textOf(b, 60.2) == "0\n2028-02-29T23:59:00\n25.00\n2028-03-01T00:00:00\n3\n");
}

TEST_CASE("a DS1307 is adjusted, stopped and keeps some bytes", "[clocks]") {
  Station b;
  b.circuit.netCount = 6;
  b.part("battery", {5, 0}, {5, 0.1});
  b.add("ds1307", {5, 0, kScl, kSda, kData}, {2027, 1, 1, 12, 0});
  b.program("#include <RTClib.h>\nRTC_DS1307 rtc;", R"(
    Serial.println(rtc.begin()); Serial.println(rtc.isrunning());
    rtc.adjust(DateTime(2030, 12, 31, 23, 59, 59)); delay(990); Serial.println(rtc.now().timestamp()); delay(20); Serial.println(rtc.now().timestamp());
    rtc.writenvram(5, 77); Serial.println(rtc.readnvram(5));
    Wire.beginTransmission(0x68); Wire.write(0); Wire.write(0x80); Wire.endTransmission(); delay(3000); Serial.println(rtc.isrunning()); Serial.println(rtc.now().second());
    Wire.beginTransmission(0x68); Wire.write(2); Wire.write(0x71); Wire.endTransmission();
    Wire.beginTransmission(0x68); Wire.write(2); Wire.endTransmission(); Wire.requestFrom(0x68, 1); Serial.println(Wire.read(), HEX);)",
            "delay(1000);", kBus);
  CHECK(textOf(b, 5) == "1\n1\n2030-12-31T23:59:59\n2031-01-01T00:00:00\n77\n0\n0\n71\n");
}

TEST_CASE("the wire SQW gives a wave or an alarm", "[clocks]") {
  Station b;
  b.add("ds3231", {kPlus, 0, kScl, kSda, kData}, {2027, 1, 1, 12, 0});
  auto wires = kBus;
  wires.push_back({4, kData});
  SECTION("wave") {
    b.program(kLines + "volatile int falls = 0; void IRAM_ATTR fall() { falls++; }", "rtc.begin(); pinMode(4, INPUT_PULLUP); attachInterrupt(4, fall, FALLING); rtc.writeSqwPinMode(DS3231_SquareWave1Hz); delay(700); falls = 0; delay(5000); Serial.println(falls); rtc.writeSqwPinMode(DS3231_SquareWave1kHz); falls = 0; delay(1000); Serial.println(abs(falls - 1024) < 3);", "delay(1000);", wires);
    CHECK(textOf(b, 7) == "5\n1\n");
  }
  SECTION("alarm") {
    b.program(kLines, "rtc.begin(); pinMode(4, INPUT_PULLUP); rtc.writeSqwPinMode(DS3231_OFF); rtc.clearAlarm(1); rtc.clearAlarm(2); Serial.println(rtc.setAlarm1(rtc.now() + TimeSpan(3), DS3231_A1_Second)); rtc.setAlarm2(DateTime(2027, 1, 1, 12, 1), DS3231_A2_Hour); Serial.println(digitalRead(4)); while (digitalRead(4)) delay(1); Serial.println(rtc.now().second()); Serial.println(rtc.alarmFired(1)); Serial.println(rtc.alarmFired(2)); rtc.clearAlarm(1); delay(1); Serial.println(digitalRead(4)); while (digitalRead(4)) delay(1); Serial.println(rtc.now().timestamp()); Serial.println(rtc.getAlarm1Mode() == DS3231_A1_Second); Serial.println(rtc.getAlarm2Mode() == DS3231_A2_Hour);", "delay(1000);", wires);
    CHECK(textOf(b, 62) == "1\n1\n3\n1\n0\n1\n2027-01-01T12:01:00\n1\n1\n");
  }
}

TEST_CASE("a clock goes on without its supply until the simulation is reset", "[clocks]") {
  Station b;
  b.circuit.netCount = 6;
  b.add("ds3231", {5, 0, kScl, kSda, kData}, {2027, 1, 1, 12, 0});
  auto wires = kBus;
  wires.push_back({18, 5}); // a pin as its supply
  b.program(kLines, "pinMode(18, OUTPUT); digitalWrite(18, HIGH); delay(10); rtc.begin(); rtc.adjust(DateTime(2030, 1, 1)); digitalWrite(18, LOW); delay(5000); digitalWrite(18, HIGH); delay(10);", "Serial.println(rtc.now().unixtime() - DateTime(2030, 1, 1).unixtime()); delay(1000);", wires);
  CHECK(textOf(b, 5.5) == "5\n");
}

TEST_CASE("an AT24C32 is busy after writing and writes page by page", "[clocks]") {
  Station b;
  b.add("at24c32", {kPlus, 0, kScl, kSda}, {7});
  b.program(R"(#include <Wire.h>
    int write(int at, int from, int count) { Wire.beginTransmission(0x57); Wire.write(at >> 8); Wire.write(at & 255); for (int i = 0; i < count; i++) Wire.write(from + i); return Wire.endTransmission(); }
    int read(int at) { Wire.beginTransmission(0x57); Wire.write(at >> 8); Wire.write(at & 255); if (Wire.endTransmission() != 0) return -1; Wire.requestFrom(0x57, 1); return Wire.read(); })",
            "Wire.begin(); Serial.println(read(100)); Serial.println(write(4095, 9, 1)); Serial.println(read(4095)); delay(6); Serial.println(read(4095)); write(60, 1, 6); delay(6); Serial.println(read(63)); Serial.println(read(64)); Serial.println(read(32));", "delay(1000);", kBus);
  CHECK(textOf(b, 0.5) == "255\n0\n-1\n9\n4\n255\n5\n");
  const auto kept = b.boards.memory(b.circuit.analogItems[0]);
  REQUIRE(kept.size() == 4096);
  CHECK(kept[4095] == 9);
}
