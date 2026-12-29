// SPDX-License-Identifier: GPL-3.0-or-later
// Sensors for distance, position, weight, turning, flow, wind and rain, with a program
// and the wires of a circuit between them.
#include "station.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <numbers>

using namespace test;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr std::uint32_t kFive = 10, kFree = 30;

} // namespace

// --- Distance ---

TEST_CASE("a VL53L0X tells the distance in millimetres", "[movement]") {
  Station s;
  const std::size_t sensor = s.add("vl53l0x", {kPlus, 0, kScl, kSda, kOpen});
  s.feel(sensor, 0, 30);
  s.program("#include <Adafruit_VL53L0X.h>\nAdafruit_VL53L0X lox = Adafruit_VL53L0X();", "if (!lox.begin()) Serial.println(\"-1\");",
            "VL53L0X_RangingMeasurementData_t m; lox.rangingTest(&m, false); Serial.printf(\"%d %d %d %d\\n\", m.RangeStatus, m.RangeMilliMeter, lox.readRange(), lox.readRangeStatus());", kBus);
  CHECK(s.numbers() == std::vector<double>{0, 300, 300, 0});
  s.feel(sensor, 0, 5);
  CHECK(s.numbers() == std::vector<double>{0, 50, 50, 0});
  s.feel(sensor, 0, 180); // too far without the mode for long distances
  const auto far = s.numbers();
  CHECK(far[0] == 4);
  CHECK(far[1] >= 8190);
  CHECK(far[3] == 4);
  CHECK(s.notes() == "");
}

TEST_CASE("the other library for the VL53L0X, with its modes", "[movement]") {
  Station s;
  const std::size_t sensor = s.add("vl53l0x", {kPlus, 0, kScl, kSda, kOpen});
  s.feel(sensor, 0, 150);
  s.program("#include <Wire.h>\n#include <VL53L0X.h>\nVL53L0X near;", "Wire.begin(); near.setTimeout(500); if (!near.init()) Serial.println(\"-1\");",
            "near.setSignalRateLimit(0.25); int usual = near.readRangeSingleMillimeters(); near.setSignalRateLimit(0.1); near.setVcselPulsePeriod(VL53L0X::VcselPeriodPreRange, 18); near.setVcselPulsePeriod(VL53L0X::VcselPeriodFinalRange, 14);"
            " int wide = near.readRangeSingleMillimeters(); near.setMeasurementTimingBudget(200000); unsigned long t = millis(); near.readRangeSingleMillimeters(); int slow = millis() - t; near.setMeasurementTimingBudget(33000);"
            " near.startContinuous(); int again = near.readRangeContinuousMillimeters(); t = millis(); near.readRangeContinuousMillimeters(); int quick = millis() - t; near.stopContinuous();"
            " Serial.printf(\"%d %d %d %d %d %d %.3f\\n\", usual, wide, slow, again, quick, near.timeoutOccurred(), near.getSignalRateLimit());", kBus);
  const auto got = s.numbers();
  REQUIRE(got.size() == 7);
  CHECK(got[0] == 8190);
  CHECK(got[1] == 1500);
  CHECK_THAT(got[2], WithinAbs(200, 4));
  CHECK(got[3] == 1500);
  CHECK_THAT(got[4], WithinAbs(33, 3));
  CHECK(got[5] == 0);
  CHECK_THAT(got[6], WithinAbs(12 / 128.0, 0.001));
  CHECK(s.notes() == "");
}

TEST_CASE("two VL53L0X get their own addresses with XSHUT", "[movement]") {
  Station s;
  const std::size_t a = s.add("vl53l0x", {kPlus, 0, kScl, kSda, kFree}), b = s.add("vl53l0x", {kPlus, 0, kScl, kSda, kFree + 1});
  s.feel(a, 0, 20), s.feel(b, 0, 70);
  const std::string both = "#include <Adafruit_VL53L0X.h>\nAdafruit_VL53L0X left, right;";
  s.program(both, "pinMode(16, OUTPUT); pinMode(17, OUTPUT); digitalWrite(16, LOW); digitalWrite(17, LOW); delay(10); digitalWrite(16, HIGH); delay(10); int ok = left.begin(0x30); digitalWrite(17, HIGH); delay(10); ok += right.begin(0x31); if (ok != 2) Serial.println(\"-1\");",
            "Serial.printf(\"%d %d\\n\", left.readRange(), right.readRange());", {{21, kSda}, {22, kScl}, {16, kFree}, {17, kFree + 1}});
  CHECK(s.numbers() == std::vector<double>{200, 700});
  CHECK(s.notes() == "");

  Station asleep;
  asleep.add("vl53l0x", {kPlus, 0, kScl, kSda, kFree});
  asleep.program("#include <Adafruit_VL53L0X.h>\nAdafruit_VL53L0X lox;", "pinMode(16, OUTPUT); digitalWrite(16, LOW); delay(5);", "Serial.println(lox.begin()); delay(500);", {{21, kSda}, {22, kScl}, {16, kFree}});
  CHECK(asleep.numbers() == std::vector<double>{0});
  CHECK(asleep.notes().starts_with("[XSHUT is LOW, so the sensor sleeps"));
}

TEST_CASE("the voltage of a Sharp sensor falls with the distance", "[movement]") {
  Station s;
  const std::size_t sensor = s.add("sharpir", {kFive, kFree, 0});
  s.program("", "", "float v = analogReadMilliVolts(34) / 1000.0; Serial.printf(\"%.4f %.2f\\n\", v, 27.86 * pow(v, -1.15)); delay(20);", {{-4, kFive}, {34, kFree}});
  for (const double cm : {10.0, 20.0, 45.0, 80.0}) {
    s.feel(sensor, 0, cm);
    CHECK_THAT(s.numbers()[1], WithinRel(cm, 0.02));
  }
  s.feel(sensor, 0, 10);
  const double best = s.numbers()[0];
  s.feel(sensor, 0, 3); // too close: it looks as if it was farther away
  CHECK(s.numbers()[0] < best);
  CHECK(s.notes() == "");
}

TEST_CASE("a VL53L0X measures as often as the program wants", "[movement]") {
  for (const int period : {0, 100}) {
    CAPTURE(period);
    Station s;
    s.add("vl53l0x", {kPlus, 0, kScl, kSda, kOpen});
    s.program("#include <Wire.h>\n#include <VL53L0X.h>\nVL53L0X sensor; unsigned long before;", "Wire.begin(); sensor.init(); sensor.startContinuous(" + std::to_string(period) + ");",
              "sensor.readRangeContinuousMillimeters(); unsigned long now = millis(); Serial.println(now - before); before = now;", kBus);
    s.run(0.5);
    CHECK_THAT(s.numbers()[0], WithinAbs(period > 0 ? period : 33, 2));
  }
}

// --- Position ---

TEST_CASE("an ADXL345 feels where down is", "[movement]") {
  Station s;
  const std::size_t sensor = s.onBus("adxl345");
  s.feel(sensor, 0, 0), s.feel(sensor, 1, 0);
  s.program("#include <Adafruit_Sensor.h>\n#include <Adafruit_ADXL345_U.h>\nAdafruit_ADXL345_Unified accel = Adafruit_ADXL345_Unified(12345);", "if (!accel.begin()) Serial.println(\"-1\"); accel.setRange(ADXL345_RANGE_16_G);",
            "sensors_event_t e; accel.getEvent(&e); Serial.printf(\"%.2f %.2f %.2f %d %d\\n\", e.acceleration.x, e.acceleration.y, e.acceleration.z, accel.getRange(), accel.getDeviceID()); delay(20);", kBus);
  auto got = s.numbers();
  REQUIRE(got.size() == 5);
  CHECK_THAT(got[0], WithinAbs(0, 0.04));
  CHECK_THAT(got[1], WithinAbs(0, 0.04));
  CHECK_THAT(got[2], WithinAbs(9.81, 0.04));
  CHECK(got[3] == 3);
  CHECK(got[4] == 0xE5);
  s.feel(sensor, 0, 30);
  got = s.numbers();
  CHECK_THAT(got[1], WithinAbs(9.81 / 2, 0.04));
  CHECK_THAT(got[2], WithinAbs(9.81 * std::cos(30 * std::numbers::pi / 180), 0.04));
  s.feel(sensor, 1, 90);
  CHECK_THAT(s.numbers()[0], WithinAbs(-9.81, 0.04));
  CHECK(s.notes() == "");
}

TEST_CASE("an ADXL345 at its other address, asleep until it is started", "[movement]") {
  Station s;
  s.onBus("adxl345", 1);
  s.program("#include <Adafruit_ADXL345_U.h>\nAdafruit_ADXL345_Unified accel(1);", "Serial.println(accel.begin()); accel.begin(0x1D); accel.writeRegister(ADXL345_REG_POWER_CTL, 0); Serial.println(accel.getZ()); accel.writeRegister(ADXL345_REG_POWER_CTL, 8);",
            "Serial.println(accel.getZ()); delay(20);", kBus);
  CHECK(s.numbers() == std::vector<double>{256});
  CHECK(s.first.starts_with("0\r\n0\r\n256\r\n"));
}

TEST_CASE("a BNO055 tells its position in three angles", "[movement]") {
  Station s;
  const std::size_t sensor = s.onBus("bno055");
  s.feel(sensor, 0, 120), s.feel(sensor, 1, 30), s.feel(sensor, 2, -20);
  s.program("#include <Wire.h>\n#include <Adafruit_Sensor.h>\n#include <Adafruit_BNO055.h>\n#include <utility/imumaths.h>\nAdafruit_BNO055 bno = Adafruit_BNO055(55, 0x28, &Wire);", "if (!bno.begin()) Serial.println(\"-1\"); delay(1000); bno.setExtCrystalUse(true);",
            "sensors_event_t event; bno.getEvent(&event); imu::Vector<3> euler = bno.getVector(Adafruit_BNO055::VECTOR_EULER); imu::Vector<3> down = bno.getVector(Adafruit_BNO055::VECTOR_GRAVITY);"
            " Serial.printf(\"%.2f %.2f %.2f \", event.orientation.x, event.orientation.y, event.orientation.z); Serial.printf(\"%.2f %.2f %.2f %.2f %d\\n\", euler.x(), euler.y(), euler.z(), down.magnitude(), bno.getTemp()); delay(100);", kBus);
  const auto got = s.numbers(8);
  REQUIRE(got.size() == 8);
  for (const std::size_t first : {0u, 3u}) {
    CHECK_THAT(got[first], WithinAbs(120, 0.05));
    CHECK_THAT(got[first + 1], WithinAbs(30, 0.05));
    CHECK_THAT(got[first + 2], WithinAbs(-20, 0.05));
  }
  CHECK_THAT(got[6], WithinAbs(9.81, 0.03));
  CHECK(got[7] == 25);
  CHECK(s.notes() == "");
}

TEST_CASE("a BNO055 finds its calibration in the first seconds, and gives a quaternion", "[movement]") {
  Station s;
  const std::size_t sensor = s.onBus("bno055", 1);
  s.feel(sensor, 0, 90), s.feel(sensor, 1, 0), s.feel(sensor, 2, 0);
  s.program("#include <Adafruit_BNO055.h>\nAdafruit_BNO055 bno(-1, BNO055_ADDRESS_B);", "bno.begin(); uint8_t system, gyro, accel, mag = 0; bno.getCalibration(&system, &gyro, &accel, &mag); Serial.println(system);",
            "delay(500); uint8_t system, gyro, accel, mag = 0; bno.getCalibration(&system, &gyro, &accel, &mag); if (!bno.isFullyCalibrated()) return; imu::Quaternion q = bno.getQuat(); imu::Vector<3> field = bno.getVector(Adafruit_BNO055::VECTOR_MAGNETOMETER), still = bno.getVector(Adafruit_BNO055::VECTOR_LINEARACCEL);"
            " Serial.printf(\"%d %d %d %d %.3f %.3f %.3f %.3f %.0f %.2f\\n\", system, gyro, accel, mag, q.w(), q.x(), q.y(), q.z(), field.magnitude(), still.magnitude());", kBus);
  const auto got = s.numbers(12);
  CHECK(s.first.starts_with("0\r\n"));
  REQUIRE(got.size() == 10);
  for (std::size_t i = 0; i < 4; ++i) CHECK(got[i] == 3);
  CHECK_THAT(got[4], WithinAbs(std::sqrt(0.5), 0.002));
  CHECK_THAT(got[5], WithinAbs(0, 0.002));
  CHECK_THAT(got[6], WithinAbs(0, 0.002));
  CHECK_THAT(std::abs(got[7]), WithinAbs(std::sqrt(0.5), 0.002));
  CHECK_THAT(got[8], WithinAbs(50, 1));
  CHECK(got[9] == 0);
}

TEST_CASE("an HMC5883L is a compass", "[movement]") {
  Station s;
  const std::size_t sensor = s.onBus("hmc5883l");
  s.program("#include <Adafruit_Sensor.h>\n#include <Adafruit_HMC5883_U.h>\nAdafruit_HMC5883_Unified mag = Adafruit_HMC5883_Unified(12345);", "if (!mag.begin()) Serial.println(\"-1\");",
            "sensors_event_t e; mag.getEvent(&e); float heading = atan2(e.magnetic.y, e.magnetic.x) * 180 / PI; if (heading < 0) heading += 360; Serial.printf(\"%.1f %.1f\\n\", heading, sqrt(sq(e.magnetic.x) + sq(e.magnetic.y) + sq(e.magnetic.z))); delay(20);", kBus);
  for (const double degrees : {0.0, 45.0, 135.0, 200.0, 310.0}) {
    s.feel(sensor, 0, degrees);
    const auto got = s.numbers();
    CHECK_THAT(std::remainder(got[0] - degrees, 360), WithinAbs(0, 0.3));
    CHECK_THAT(got[1], WithinAbs(50, 1));
  }
  CHECK(s.notes() == "");
}

// --- Weight ---

namespace {

constexpr std::uint32_t kDt = 40, kSck = 41, kExcite = 42, kLeft = 43, kRight = 44;
// Counts for a gram: 1 mV for each volt at 5 kg, and the chip takes half its supply / 128 for the whole range.
constexpr double kPerGram = 0.001 * 128 * 2 * (1 << 23) / 5000;
const std::vector<std::pair<int, std::uint32_t>> kScaleWires{{16, kDt}, {4, kSck}};

struct Scale : Station {
  std::size_t cell, chip;
  explicit Scale(bool swapped = false) {
    cell = add("loadcell", {kExcite, 0, swapped ? kRight : kLeft, swapped ? kLeft : kRight});
    chip = add("hx711", {kPlus, 0, kDt, kSck, kExcite, 0, kLeft, kRight, kOpen, kOpen});
    feel(cell, 0, 0);
  }
};

} // namespace

TEST_CASE("a load cell gives a small voltage that follows the weight", "[movement]") {
  Station s;
  s.part("battery", {1, 0}, {5, 0.001});
  s.part("ground", {0});
  const std::size_t cell = s.add("loadcell", {1, 0, 2, 3});
  s.feel(cell, 0, 0);
  s.start();
  const double empty = s.volts(2) - s.volts(3);
  CHECK(empty != 0); // so it needs a tare
  CHECK(std::abs(empty) < 1e-3);
  s.feel(cell, 0, 5000);
  s.run(0.01);
  CHECK_THAT(s.volts(2) - s.volts(3) - empty, WithinAbs(5e-3, 1e-6)); // 1 mV for each volt of its supply
  CHECK_THAT((s.volts(2) + s.volts(3)) / 2, WithinAbs(2.5, 0.01));
}

TEST_CASE("an HX711 with a load cell is a scale", "[movement]") {
  Scale s;
  char factor[32];
  std::snprintf(factor, sizeof factor, "%.4f", kPerGram);
  s.program("#include <HX711.h>\nHX711 scale;", std::string("scale.begin(16, 4); scale.set_scale(") + factor + "); scale.tare();", "Serial.printf(\"%.2f\\n\", scale.get_units());", kScaleWires);
  CHECK_THAT(s.numbers()[0], WithinAbs(0, 0.05));
  for (const double grams : {100.0, 1250.0, 5000.0}) {
    s.feel(s.cell, 0, grams);
    CHECK_THAT(s.numbers()[0], WithinAbs(grams, 0.1));
  }
  CHECK(s.notes() == "");
}

TEST_CASE("an HX711 measures ten times in a second, with its gains and channels, and sleeps", "[movement]") {
  Scale s;
  s.feel(s.cell, 0, 2000);
  s.program("#include <HX711.h>\nHX711 scale;", "scale.begin(16, 4);",
            "scale.set_gain(128); scale.read(); unsigned long t = millis(); long full = scale.read(); int time = millis() - t; scale.set_gain(64); scale.read(); long half = scale.read(); scale.set_gain(32); scale.read(); long other = scale.read();"
            " scale.power_down(); delay(5); bool asleep = !scale.wait_ready_timeout(300); scale.power_up(); t = millis(); scale.wait_ready(); int wakes = millis() - t; Serial.printf(\"%ld %d %ld %ld %d %d\\n\", full, time, half, other, asleep, wakes);", kScaleWires);
  const auto got = s.numbers(10);
  REQUIRE(got.size() == 6);
  CHECK_THAT(got[0], WithinAbs(2000 * kPerGram, 0.2e-3 * 128 * 2 * (1 << 23))); // and what it gives when empty
  CHECK_THAT(got[1], WithinAbs(100, 4));
  CHECK_THAT(got[2], WithinAbs(got[0] / 2, 2));
  CHECK(got[3] == 0); // nothing is connected there
  CHECK(got[4] == 1);
  CHECK_THAT(got[5], WithinAbs(400, 5));
}

TEST_CASE("mistakes with an HX711 are explained", "[movement]") {
  Scale swapped(true);
  swapped.feel(swapped.cell, 0, 3000);
  swapped.program("#include <HX711.h>\nHX711 scale;", "scale.begin(16, 4);", "Serial.println(scale.read());", kScaleWires);
  CHECK(swapped.numbers()[0] < -1000 * kPerGram); // the wrong way around

  Station open;
  const std::size_t chip = open.add("hx711", {kPlus, 0, kDt, kSck, kOpen, kOpen, kOpen, kOpen, kOpen, kOpen});
  open.program("#include <HX711.h>\nHX711 scale;", "scale.begin(16, 4);", "Serial.println(scale.read());", kScaleWires);
  open.run(0.6);
  CHECK(open.boards.trouble(open.circuit.analogItems[chip], open.analog.time()) == "Nothing is connected to A+ and A\u2212");

  Station held;
  const std::size_t asleep = held.add("hx711", {kPlus, 0, kDt, kSck, kOpen, kOpen, kOpen, kOpen, kOpen, kOpen});
  held.program("", "pinMode(4, OUTPUT); digitalWrite(4, HIGH);", "delay(100);", kScaleWires);
  held.run(0.1);
  CHECK(held.boards.trouble(held.circuit.analogItems[asleep], held.analog.time()) == "SCK stays HIGH, so the chip sleeps");
}

// --- Turning ---

namespace {

constexpr std::uint32_t kClk = 50, kDirection = 51, kPress = 52;
struct Knob : Station {
  std::size_t knob;
  Knob(const std::string &before, const std::string &setup, const std::string &loop) {
    knob = add("encoder", {kClk, kDirection, kPress, kPlus, 0});
    program(before, setup, loop, {{18, kClk}, {19, kDirection}, {21, kPress}});
  }
};

} // namespace

TEST_CASE("a rotary encoder tells steps and their direction", "[movement]") {
  Knob k("int counter = 0, last;", "pinMode(18, INPUT); pinMode(19, INPUT); last = digitalRead(18);",
         "int now = digitalRead(18); if (now != last && now == LOW) { counter += digitalRead(19) != now ? 1 : -1; Serial.println(counter); } last = now;");
  CHECK(k.felt(k.knob, 0) == 50);
  k.run(0.2);
  CHECK(k.output(k.esp) == ""); // nobody turned it
  k.feel(k.knob, 0, 60);
  k.run(0.3);
  CHECK(k.output(k.esp) == "1\r\n2\r\n3\r\n4\r\n5\r\n6\r\n7\r\n8\r\n9\r\n10\r\n");
  k.feel(k.knob, 0, 45);
  k.run(0.5);
  CHECK(k.output(k.esp).ends_with("\n-4\r\n-5\r\n"));
  CHECK_THAT(*k.boards.turn(k.circuit.analogItems[k.knob], k.analog.time()), WithinAbs(45 * 18, 0.1)); // 20 steps are a turn
  CHECK(k.notes() == "");
}

TEST_CASE("a rotary encoder turns without end", "[movement]") {
  Knob k("#include <Encoder.h>\nEncoder knob(19, 18);", "", "Serial.println(knob.read()); delay(50);");
  for (const auto &[place, counts] : {std::pair(90, 160), std::pair(10, 240), std::pair(95, 180)}) { // the shorter way
    k.feel(k.knob, 0, place);
    k.run(1);
    CHECK(k.numbers()[0] == counts);
  }
}

TEST_CASE("the button of a rotary encoder needs a pull-up resistor", "[movement]") {
  Knob k("", "pinMode(21, INPUT_PULLUP);", "Serial.println(digitalRead(21)); delay(20);");
  CHECK(k.numbers()[0] == 1);
  k.feel(k.knob, 1, 1);
  CHECK(k.numbers()[0] == 0);
  k.feel(k.knob, 1, 0);
  CHECK(k.numbers()[0] == 1);
}

TEST_CASE("the libraries for encoders count by themselves", "[movement]") {
  Knob k("#include <ESP32Encoder.h>\nESP32Encoder half, full, single;",
         "ESP32Encoder::useInternalWeakPullResistors = puType::up; half.attachHalfQuad(19, 18); half.setCount(100);", "Serial.printf(\"%lld\\n\", half.getCount()); delay(50);");
  CHECK(k.numbers()[0] == 100);
  k.feel(k.knob, 0, 58);
  k.run(0.3);
  CHECK(k.numbers()[0] == 116); // two for each step, and to the right it counts up
  k.feel(k.knob, 0, 50);
  k.run(0.3);
  CHECK(k.numbers()[0] == 100);
  CHECK(k.notes() == "");

  for (const auto &[mode, each] : {std::pair("attachSingleEdge", 1), std::pair("attachFullQuad", 4)}) {
    CAPTURE(mode);
    Knob other("#include <ESP32Encoder.h>\nESP32Encoder knob;", std::string("knob.") + mode + "(19, 18); knob.clearCount();", "Serial.println((int32_t)knob.getCount()); delay(50);");
    other.feel(other.knob, 0, 70);
    other.run(0.6);
    CHECK(other.numbers()[0] == 20 * each);
  }
  Knob arduino("#include <Encoder.h>\nEncoder knob(19, 18);", "", "Serial.println(knob.read()); if (knob.read() == 40) knob.write(7); delay(50);");
  arduino.feel(arduino.knob, 0, 59);
  arduino.run(0.4);
  CHECK(arduino.numbers()[0] == 36);
  arduino.feel(arduino.knob, 0, 60);
  arduino.run(0.4);
  CHECK(arduino.numbers()[0] == 7);
}

// --- Flow, wind and rain ---

namespace {

const std::string kCount = "volatile int pulses = 0;\nvoid IRAM_ATTR count() { pulses++; }";

} // namespace

TEST_CASE("a flow sensor gives 7.5 pulses in a second for each litre in a minute", "[movement]") {
  Station s;
  const std::size_t sensor = s.add("flowsensor", {kFive, kFree, 0});
  s.part("resistor", {kFree, kFree + 1}, {1000});
  s.part("resistor", {kFree + 1, 0}, {2000});
  s.program(kCount, "pinMode(27, INPUT); attachInterrupt(27, count, RISING);", "pulses = 0; delay(2000); Serial.println(pulses);", {{-4, kFive}, {27, kFree + 1}});
  for (const double flow : {30.0, 6.0, 0.0}) {
    s.feel(sensor, 0, flow);
    s.numbers(); // the change was somewhere in it
    CHECK_THAT(s.numbers()[0], WithinAbs(2 * 7.5 * flow, 1));
  }
  CHECK(s.notes() == "");
}

TEST_CASE("the pulses of a sensor do not depend on the slices", "[movement]") {
  const auto count = [](double slice) {
    Station s;
    const std::size_t wind = s.add("anemometer", {kFree, 0});
    s.program("int n = 0, last = HIGH; unsigned long t;", "pinMode(27, INPUT_PULLUP);", "int now = digitalRead(27); if (now != last) { Serial.printf(\"%lu \", micros()); n++; } last = now;", {{27, kFree}});
    s.feel(wind, 0, 70);
    for (int i = 0; i < std::lround(0.6 / slice); ++i) s.run(slice);
    return s.output(s.esp);
  };
  const std::string a = count(0.1);
  CHECK(std::count(a.begin(), a.end(), ' ') >= 30);
  CHECK(a == count(0.003));
}

TEST_CASE("an anemometer closes once in a second for each 2.4 km/h", "[movement]") {
  Station s;
  const std::size_t wind = s.add("anemometer", {kFree, 0});
  s.program(kCount, "pinMode(27, INPUT_PULLUP); attachInterrupt(digitalPinToInterrupt(27), count, FALLING);", "pulses = 0; delay(1000); Serial.printf(\"%.1f\\n\", pulses * 2.4);", {{27, kFree}});
  s.feel(wind, 0, 48);
  s.numbers();
  CHECK_THAT(s.numbers()[0], WithinAbs(48, 2.5));
  CHECK_THAT(*s.boards.speed(s.circuit.analogItems[wind], s.analog.time()), WithinAbs(1200, 1)); // turns in a minute
  s.feel(wind, 0, 0);
  s.numbers();
  CHECK(s.numbers()[0] == 0);
}

TEST_CASE("a rain gauge tips for each 0.2794 mm of rain", "[movement]") {
  Station s;
  const std::size_t rain = s.add("raingauge", {kFree, 0});
  s.program(kCount, "pinMode(27, INPUT_PULLUP); attachInterrupt(27, count, FALLING);", "delay(100);", {{27, kFree}});
  s.feel(rain, 0, 600);
  const io::ItemId id = s.circuit.analogItems[rain];
  int tips = 0;
  double closed = 0;
  for (int i = 0; i < 10000; ++i) {
    const double before = s.volts(kFree);
    s.run(1e-3);
    if (s.volts(kFree) < 1) closed += 1e-3;
    if (before > 1 && s.volts(kFree) < 1) ++tips;
  }
  CHECK_THAT(tips, WithinAbs(10 / (0.2794 / 600 * 3600), 0.5)); // every 1.68 seconds; at the start it is half full
  CHECK_THAT(closed / tips, WithinAbs(0.05, 0.003));
  CHECK(s.boards.trouble(id, s.analog.time()) == "");
}
