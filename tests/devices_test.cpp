// SPDX-License-Identifier: GPL-3.0-or-later
// Sensors that talk to programs, over the wires of the circuit.
#include "bench.h"
#include "devices/bme280.h"
#include "devices/device.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <set>
#include <sstream>
#include <stdexcept>

using namespace test;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr std::uint32_t kPlus = 1, kSda = 2, kScl = 3, kData = 4;

// An ESP32 with 3.3 V on net 1 and sensors.
struct Station : Bench {
  io::ItemId esp = 0;
  std::string first; // all that it sent in numbers()
  std::size_t add(const char *type, std::vector<std::uint32_t> nets, std::vector<double> values = {}) {
    const std::size_t p = part(type, std::move(nets), std::move(values));
    circuit.analogParts[p].setting = circuit.analogParts[p].type->quantity.start / 100.0;
    for (const analog::Quantity &q : circuit.analogParts[p].type->more) circuit.analogParts[p].more.push_back(q.start / 100.0);
    return p;
  }
  std::size_t onBus(const char *type, double address = 0) {
    const auto count = analog::findPartType(type)->parameters.size();
    return add(type, {kPlus, 0, kScl, kSda}, std::vector<double>(count, address));
  }
  void program(const std::string &before, const std::string &setup, const std::string &loop, std::vector<std::pair<int, std::uint32_t>> more = {}) {
    std::vector<std::pair<int, std::uint32_t>> wires{{-1, 0}, {-2, kPlus}};
    wires.insert(wires.end(), more.begin(), more.end());
    esp = board(before + "\nvoid setup() { Serial.begin(2000000); " + setup + " }\nvoid loop() { " + loop + " }", wires);
    start();
  }
  // Runs until a line arrived that was sent after now, and gives its numbers.
  std::vector<double> numbers(double seconds = 5) {
    output(esp);
    std::string text;
    for (double t = 0; t < seconds; t += 0.05) {
      run(0.05);
      if (const auto &error = boards.machine(esp)->error()) FAIL("line " << error->line << ": " << error->text);
      text += output(esp);
      first = text;
      if (const std::size_t end = text.rfind('\n'); end != std::string::npos && end > 0) {
        const std::size_t before = text.rfind('\n', end - 1);
        if (before == std::string::npos) continue; // the first line can be from before
        std::istringstream line(text.substr(before + 1, end - before - 1));
        std::vector<double> all;
        for (std::string word; line >> word;) all.push_back(word == "nan" ? std::nan("") : std::stod(word));
        return all;
      }
    }
    throw std::runtime_error("no line: " + text + notes());
  }
  std::string notes() {
    std::string text;
    for (const mcu::Message &n : boards.machine(esp)->notes()) text += "[" + n.text + "]";
    return text;
  }
};
const std::vector<std::pair<int, std::uint32_t>> kBus{{21, kSda}, {22, kScl}};

} // namespace

TEST_CASE("sensors fit together in all layers", "[devices]") {
  std::set<std::string_view> ids;
  for (const devices::DeviceType &type : devices::deviceTypes()) {
    CAPTURE(type.id);
    CHECK(ids.insert(type.id).second);
    const analog::PartType *part = analog::findPartType(type.id);
    REQUIRE(part);
    CHECK(type.make(1));
    CHECK(type.ground < part->pins);
    CHECK(type.listens >> part->pins == 0);
    if (type.supply == devices::DeviceType::kNone) { // a motor feels only its coils
      CHECK(type.listens == 0);
      CHECK(type.turns);
      continue;
    }
    CHECK(type.lowest < type.highest);
    CHECK(type.supply < part->pins);
    CHECK((type.sda < part->pins) != (type.listens != 0)); // either I2C or wires of its own
    CHECK((type.sda < part->pins) == (type.scl < part->pins));
  }
}

TEST_CASE("the equations of the BME280 give the example of its data sheet", "[devices]") {
  using namespace devices::bme280;
  CHECK_THAT(celsius(519888), WithinAbs(25.08, 0.005));
  CHECK_THAT(pascal(415148, fine(519888)), WithinAbs(100653.27, 0.5));
  for (const double t : {-20.0, 0.0, 21.5, 60.0}) {
    const double f = fine(rawTemperature(t));
    CHECK_THAT(f / 5120, WithinAbs(t, 0.003));
    for (const double p : {95000.0, 101325.0, 105000.0}) CHECK_THAT(pascal(rawPressure(p, f), f), WithinAbs(p, 0.2));
    for (const double h : {5.0, 50.0, 95.0}) CHECK_THAT(humidity(rawHumidity(h, f), f), WithinAbs(h, 0.02));
  }
}

TEST_CASE("a BME280 tells temperature, humidity and pressure", "[devices]") {
  Station s;
  const std::size_t sensor = s.onBus("bme280");
  s.feel(sensor, 0, 21.5), s.feel(sensor, 1, 40), s.feel(sensor, 2, 1000);
  s.program("#include <Adafruit_BME280.h>\nAdafruit_BME280 bme;", "if (!bme.begin(0x76)) Serial.println(\"-1\");",
            "Serial.printf(\"%.2f %.2f %.2f %.1f\\n\", bme.readTemperature(), bme.readHumidity(), bme.readPressure() / 100, bme.readAltitude(1013.25)); delay(200);", kBus);
  auto got = s.numbers();
  REQUIRE(got.size() == 4);
  CHECK_THAT(got[0], WithinAbs(21.5, 0.01));
  CHECK_THAT(got[1], WithinAbs(40, 0.03));
  CHECK_THAT(got[2], WithinAbs(1000, 0.02));
  CHECK_THAT(got[3], WithinAbs(110.9, 0.3)); // of the standard atmosphere
  CHECK(s.first.find("nan") == std::string::npos); // begin() waits long enough
  s.feel(sensor, 0, -5), s.feel(sensor, 1, 90), s.feel(sensor, 2, 1040);
  got = s.numbers();
  CHECK_THAT(got[0], WithinAbs(-5, 0.01));
  CHECK_THAT(got[1], WithinAbs(90, 0.03));
  CHECK_THAT(got[2], WithinAbs(1040, 0.02));
  CHECK(s.notes() == "");
}

TEST_CASE("two sensors of a kind on one bus, and a measurement on demand", "[devices]") {
  Station s;
  const std::size_t a = s.onBus("bmp280", 0), b = s.onBus("bmp280", 1);
  s.feel(a, 0, 10), s.feel(b, 0, 30);
  s.program("#include <Adafruit_BMP280.h>\nAdafruit_BMP280 a, b;",
            "a.begin(0x76); b.begin(); a.setSampling(Adafruit_BMP280::MODE_FORCED, Adafruit_BMP280::SAMPLING_X2, Adafruit_BMP280::SAMPLING_X16, Adafruit_BMP280::FILTER_X16, Adafruit_BMP280::STANDBY_MS_500);",
            "a.takeForcedMeasurement(); Serial.printf(\"%.2f %.2f %.2f\\n\", a.readTemperature(), b.readTemperature(), a.readPressure() / 100); delay(100);", kBus);
  const auto got = s.numbers();
  CHECK_THAT(got.at(0), WithinAbs(10, 0.01));
  CHECK_THAT(got.at(1), WithinAbs(30, 0.01));
  CHECK_THAT(got.at(2), WithinAbs(1015, 0.03));
}

TEST_CASE("SHT31, AHT20 and BH1750 on one bus", "[devices]") {
  Station s;
  const std::size_t sht = s.onBus("sht31"), aht = s.onBus("aht20"), light = s.onBus("bh1750");
  s.feel(sht, 0, 24), s.feel(sht, 1, 61), s.feel(aht, 0, -10), s.feel(aht, 1, 33), s.feel(light, 0, 1234);
  s.program("#include <Adafruit_SHT31.h>\n#include <Adafruit_AHTX0.h>\n#include <BH1750.h>\nAdafruit_SHT31 sht = Adafruit_SHT31();\nAdafruit_AHTX0 aht;\nBH1750 meter;",
            "Wire.begin(); if (!sht.begin(0x44) || !aht.begin() || !meter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE)) Serial.println(\"-1\");",
            "sensors_event_t humidity, temp; aht.getEvent(&humidity, &temp); Serial.printf(\"%.2f %.2f %.2f %.2f %.1f\\n\", sht.readTemperature(), sht.readHumidity(), temp.temperature, humidity.relative_humidity, meter.readLightLevel()); delay(100);", kBus);
  auto got = s.numbers();
  CHECK_THAT(got.at(0), WithinAbs(24, 0.01));
  CHECK_THAT(got.at(1), WithinAbs(61, 0.01));
  CHECK_THAT(got.at(2), WithinAbs(-10, 0.01));
  CHECK_THAT(got.at(3), WithinAbs(33, 0.01));
  CHECK_THAT(got.at(4), WithinAbs(1234, 1));
  s.feel(light, 0, 3);
  got = s.numbers();
  got = s.numbers();
  CHECK_THAT(got.at(4), WithinAbs(3, 0.9));
  CHECK(s.notes() == "");
}

TEST_CASE("an MPU6050 feels how it lies and turns", "[devices]") {
  Station s;
  const std::size_t sensor = s.onBus("mpu6050");
  s.feel(sensor, 0, 30), s.feel(sensor, 1, 0), s.feel(sensor, 2, 100);
  s.program("#include <Adafruit_MPU6050.h>\n#include <Adafruit_Sensor.h>\n#include <Wire.h>\nAdafruit_MPU6050 mpu;",
            "if (!mpu.begin()) { Serial.println(\"-1\"); while (1) delay(10); } mpu.setAccelerometerRange(MPU6050_RANGE_8_G); mpu.setGyroRange(MPU6050_RANGE_500_DEG); mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);",
            "sensors_event_t a, g, temp; mpu.getEvent(&a, &g, &temp); Serial.printf(\"%.3f %.3f %.3f %.4f %.2f\\n\", a.acceleration.x, a.acceleration.y, a.acceleration.z, g.gyro.z, temp.temperature); delay(100);", kBus);
  auto got = s.numbers();
  CHECK_THAT(got.at(0), WithinAbs(0, 0.005));
  CHECK_THAT(got.at(1), WithinAbs(9.80665 / 2, 0.005));
  CHECK_THAT(got.at(2), WithinAbs(9.80665 * std::sqrt(3) / 2, 0.005));
  CHECK_THAT(got.at(3), WithinAbs(1.7453, 0.001));
  CHECK_THAT(got.at(4), WithinAbs(25, 0.01));
  s.feel(sensor, 0, 0), s.feel(sensor, 1, 90), s.feel(sensor, 2, -250);
  got = s.numbers();
  CHECK_THAT(got.at(0), WithinAbs(-9.80665, 0.005));
  CHECK_THAT(got.at(2), WithinAbs(0, 0.005));
  CHECK_THAT(got.at(3), WithinAbs(-4.3633, 0.001));
}

TEST_CASE("the MPU6050 as programs without a library read it", "[devices]") {
  Station s;
  s.feel(s.onBus("mpu6050"), 1, 0);
  s.program("#include <Wire.h>\nconst int MPU = 0x68; int16_t x, y, z;", "Wire.begin(); Wire.beginTransmission(MPU); Wire.write(0x6B); Wire.write(0); Wire.endTransmission(true);",
            "Wire.beginTransmission(MPU); Wire.write(0x3B); Wire.endTransmission(false); Wire.requestFrom(MPU, 6, true); x = Wire.read() << 8 | Wire.read(); y = Wire.read() << 8 | Wire.read(); z = Wire.read() << 8 | Wire.read(); Serial.printf(\"%d %d %d\\n\", x, y, z); delay(100);", kBus);
  CHECK(s.numbers() == std::vector<double>{0, 0, 16384});
}

TEST_CASE("an ADS1115 measures voltages of the circuit", "[devices]") {
  Station s;
  s.add("ads1115", {kPlus, 0, kScl, kSda, 5, 6, kOpen, kOpen}, {1}); // address 0x49
  s.part("resistor", {kPlus, 5}, {1000}), s.part("resistor", {5, 6}, {1000}), s.part("resistor", {6, 0}, {1000});
  s.program("#include <Adafruit_ADS1X15.h>\nAdafruit_ADS1115 ads;", "ads.setGain(GAIN_ONE); if (!ads.begin(0x49)) Serial.println(\"-1\");",
            "int16_t a = ads.readADC_SingleEnded(0), b = ads.readADC_SingleEnded(1), d = ads.readADC_Differential_0_1(); Serial.printf(\"%.4f %.4f %.4f\\n\", ads.computeVolts(a), ads.computeVolts(b), ads.computeVolts(d));", kBus);
  const auto got = s.numbers();
  CHECK_THAT(got.at(0), WithinAbs(s.volts(5), 2e-4));
  CHECK_THAT(got.at(1), WithinAbs(s.volts(6), 2e-4));
  CHECK_THAT(got.at(2), WithinAbs(1.1, 2e-3));
}

TEST_CASE("an INA219 measures current and power of a load", "[devices]") {
  Station s;
  s.part("battery", {5, 0}, {12, 0.01});
  const std::size_t meter = s.add("ina219", {kPlus, 0, kScl, kSda, 5, 6}, {0});
  s.part("resistor", {6, 0}, {24});
  s.program("#include <Adafruit_INA219.h>\nAdafruit_INA219 ina219;", "if (!ina219.begin()) Serial.println(\"-1\");",
            "Serial.printf(\"%.3f %.2f %.1f %.1f\\n\", ina219.getBusVoltage_V(), ina219.getShuntVoltage_mV(), ina219.getCurrent_mA(), ina219.getPower_mW()); delay(50);", kBus);
  const auto got = s.numbers();
  CHECK_THAT(got.at(0), WithinAbs(12 * 24 / 24.11, 0.01));
  CHECK_THAT(got.at(1), WithinAbs(49.8, 0.1));
  CHECK_THAT(got.at(2), WithinAbs(1000 * s.amps(meter, 4), 0.2));
  CHECK_THAT(got.at(3), WithinRel(got[0] * got[2], 0.002));
}

TEST_CASE("DHT22 and DHT11 send their values over one wire", "[devices]") {
  for (const bool fine : {true, false}) {
    CAPTURE(fine);
    Station s;
    const std::size_t sensor = s.add(fine ? "dht22" : "dht11", {kPlus, kData, 0});
    s.feel(sensor, 0, fine ? -12.3 : 23), s.feel(sensor, 1, fine ? 45.6 : 61);
    s.program("#include \"DHT.h\"\n#define DHTPIN 4\nDHT dht(DHTPIN, " + std::string(fine ? "DHT22" : "DHT11") + ");", "dht.begin();",
              "delay(2000); float h = dht.readHumidity(); float t = dht.readTemperature(); float f = dht.readTemperature(true); Serial.printf(\"%.1f %.1f %.2f\\n\", h, t, f);", {{4, kData}});
    auto got = s.numbers(8);
    CHECK_THAT(got.at(0), WithinAbs(fine ? 45.6 : 61, 0.05));
    CHECK_THAT(got.at(1), WithinAbs(fine ? -12.3 : 23, 0.05));
    CHECK_THAT(got.at(2), WithinAbs((fine ? -12.3 : 23) * 1.8 + 32, 0.02));
    s.feel(sensor, 0, 40);
    CHECK_THAT(s.numbers(8).at(1), WithinAbs(40, 0.05));
    CHECK(s.notes() == "");
  }
}

TEST_CASE("two DS18B20 share one wire", "[devices]") {
  Station s;
  const std::size_t a = s.add("ds18b20", {kPlus, kData, 0}), b = s.add("ds18b20", {kPlus, kData, 0});
  s.part("resistor", {kPlus, kData}, {4700});
  s.feel(a, 0, 21.0625), s.feel(b, 0, -10);
  s.program("#include <OneWire.h>\n#include <DallasTemperature.h>\nOneWire oneWire(4);\nDallasTemperature sensors(&oneWire);", "sensors.begin();",
            "sensors.requestTemperatures(); Serial.printf(\"%d %.4f %.4f %.1f\\n\", sensors.getDeviceCount(), sensors.getTempCByIndex(0), sensors.getTempCByIndex(1), sensors.getTempCByIndex(2));", {{4, kData}});
  auto got = s.numbers(8);
  CHECK(got.at(0) == 2);
  CHECK(std::set<double>{got.at(1), got.at(2)} == std::set<double>{-10, 21.0625});
  CHECK(got.at(3) == -127);
}

TEST_CASE("a DS18B20 without its resistor is not found", "[devices]") {
  Station s;
  s.add("ds18b20", {kPlus, kData, 0});
  s.program("#include <DallasTemperature.h>\nOneWire oneWire(4);\nDallasTemperature sensors(&oneWire);", "sensors.begin();", "sensors.requestTemperatures(); Serial.printf(\"%d %.0f\\n\", sensors.getDeviceCount(), sensors.getTempCByIndex(0));", {{4, kData}});
  CHECK(s.numbers(8) == std::vector<double>{0, -127});
}

TEST_CASE("an HC-SR04 measures a distance", "[devices]") {
  Station s;
  constexpr std::uint32_t kFive = 5, kTrig = 6, kEcho = 7, kDivided = 8;
  const std::size_t sensor = s.add("hcsr04", {kFive, kTrig, kEcho, 0});
  s.part("battery", {kFive, 0}, {5, 0.1});
  s.part("resistor", {kEcho, kDivided}, {1000}), s.part("resistor", {kDivided, 0}, {2000});
  s.feel(sensor, 0, 100);
  s.program("", "pinMode(5, OUTPUT); pinMode(18, INPUT);", "digitalWrite(5, LOW); delayMicroseconds(2); digitalWrite(5, HIGH); delayMicroseconds(10); digitalWrite(5, LOW); long t = pulseIn(18, HIGH); Serial.printf(\"%ld %.2f\\n\", t, t * 0.0343 / 2); delay(60);", {{5, kTrig}, {18, kDivided}});
  for (const double distance : {100.0, 2.0, 37.0, 400.0}) {
    CAPTURE(distance);
    s.feel(sensor, 0, distance);
    s.numbers();
    const auto got = s.numbers();
    CHECK_THAT(got.at(0), WithinAbs(2 * distance / 0.0343, 2));
    CHECK_THAT(got.at(1), WithinAbs(distance, 0.05));
  }
  CHECK_THAT(s.volts(kDivided), WithinAbs(0, 0.1));
}

TEST_CASE("a program finds all addresses on a bus", "[devices]") {
  Station s;
  s.onBus("bme280"), s.onBus("bh1750", 1), s.onBus("mpu6050", 1), s.onBus("sht31", 1);
  s.program("#include <Wire.h>", "Wire.begin(21, 22);", "for (int a = 1; a < 127; a++) { Wire.beginTransmission(a); if (Wire.endTransmission() == 0) { Serial.print(a); Serial.print(' '); } } Serial.println(); delay(500);", kBus);
  CHECK(s.numbers() == std::vector<double>{0x45, 0x5C, 0x69, 0x76});
  CHECK(s.notes() == "");
}

TEST_CASE("mistakes with I2C are explained", "[devices]") {
  const std::string head = "#include <Adafruit_BME280.h>\nAdafruit_BME280 bme;", tries = "Serial.println(bme.begin(0x76));", waits = "Serial.println(1); delay(10);";
  const auto notesOf = [&](Station &s, std::vector<std::pair<int, std::uint32_t>> wires, const std::string &setup) {
    s.program(head, setup, waits, std::move(wires));
    s.run(0.3);
    CHECK(s.output(s.esp).starts_with("0"));
    return s.notes();
  };
  {
    Station s;
    s.onBus("bme280", 1);
    CHECK(notesOf(s, kBus, tries) == "[Nobody has the I\u00B2C address 0x76 at SDA (GPIO 21) and SCL (GPIO 22). There is 0x77.]");
  }
  {
    Station s;
    s.onBus("bme280");
    CHECK(notesOf(s, {{21, kScl}, {22, kSda}}, tries) == "[SDA and SCL are swapped at one of the sensors.]");
  }
  {
    Station s;
    s.add("bme280", {kOpen, 0, kScl, kSda}, {0});
    CHECK(notesOf(s, kBus, tries) == "[A sensor at SDA (GPIO 21) and SCL (GPIO 22) has no supply. It needs VCC and GND.]");
  }
  {
    Station s;
    s.onBus("bme280");
    s.part("resistor", {kSda, 0}, {100});
    CHECK(notesOf(s, kBus, tries).starts_with("[SDA is not HIGH"));
  }
  {
    Station s;
    CHECK(notesOf(s, {}, tries).ends_with("No sensor is connected to both of them.]"));
  }
  {
    Station s;
    s.onBus("bme280"), s.onBus("bme280");
    s.program(head, "Serial.println(bme.begin(0x76));", waits, kBus);
    s.run(0.3);
    CHECK(s.notes().starts_with("[2 sensors have the I\u00B2C address 0x76"));
  }
  {
    Station s;
    s.onBus("bme280");
    s.program("#include <Wire.h>", "Wire.beginTransmission(0x76); Serial.println(Wire.endTransmission());", waits, kBus);
    s.run(0.1);
    CHECK(s.notes() == "[Wire.begin() is missing before this.]");
  }
}

TEST_CASE("a sensor starts again when its supply comes back", "[devices]") {
  Station s;
  const std::size_t key = s.part("contact", {kPlus, 5}, {}, 1);
  s.add("mpu6050", {5, 0, kScl, kSda}, {0});
  s.program("#include <Wire.h>", "Wire.begin(); Wire.beginTransmission(0x68); Wire.write(0x6B); Wire.write(0); Wire.endTransmission();",
            "Wire.beginTransmission(0x68); Wire.write(0x6B); int e = Wire.endTransmission(); Wire.requestFrom(0x68, 1); Serial.printf(\"%d %d\\n\", e, Wire.read()); delay(20);", kBus);
  CHECK(s.numbers() == std::vector<double>{0, 0}); // awake
  const io::ItemId sensor = s.circuit.analogItems[1];
  CHECK(s.boards.hasPower(sensor) == true);
  s.set(key, 0);
  s.numbers();
  // Without power its resistors pull both wires down, so that nobody can speak.
  CHECK(s.numbers() == std::vector<double>{5, -1});
  CHECK(s.notes() == "[A sensor at SDA (GPIO 21) and SCL (GPIO 22) has no supply. It needs VCC and GND.]");
  CHECK(s.boards.hasPower(sensor) == false);
  s.set(key, 1);
  s.numbers();
  CHECK(s.numbers() == std::vector<double>{0, 64}); // it sleeps again
  CHECK_FALSE(s.boards.hasPower(s.esp));
}

TEST_CASE("each board has I2C at its usual pins", "[devices]") {
  for (const auto &[name, supply] : kSupplies) {
    CAPTURE(name);
    const io::BoardType &type = *io::findBoard(name);
    Station s;
    s.onBus("bh1750");
    s.esp = s.board("#include <BH1750.h>\nBH1750 meter;\nvoid setup() { Serial.begin(2000000); meter.begin(); }\nvoid loop() { Serial.printf(\"%.0f\\n\", meter.readLightLevel()); delay(50); }",
                    {{-1, 0}, {-2, kPlus}, {static_cast<int>(type.board.constant("SDA")), kSda}, {static_cast<int>(type.board.constant("SCL")), kScl}}, name.c_str());
    s.start();
    CHECK_THAT(s.numbers().at(0), WithinAbs(224, 1));
  }
}

TEST_CASE("sensors do not depend on how a time is divided", "[devices]") {
  const auto textOf = [](int parts) {
    Station s;
    s.add("dht22", {kPlus, kData, 0});
    s.add("ds18b20", {kPlus, 5, 0});
    s.part("resistor", {kPlus, 5}, {4700});
    s.program("#include <DHT.h>\n#include <DallasTemperature.h>\nDHT dht(4, DHT22);\nOneWire wire(5);\nDallasTemperature t(&wire);", "dht.begin(); t.begin(); t.setResolution(9);",
              "t.requestTemperatures(); Serial.printf(\"%lu %.1f %.2f\\n\", micros(), dht.readTemperature(), t.getTempCByIndex(0));", {{4, kData}, {5, 5}});
    for (int i = 0; i < parts; ++i) s.run(1.0 / parts);
    return s.output(s.esp);
  };
  const std::string once = textOf(1);
  CHECK(once.size() > 60);
  CHECK(textOf(7) == once);
  CHECK(textOf(100) == once);
}

TEST_CASE("the RGB LED of a board with the library for strips", "[devices]") {
  Station s;
  s.esp = s.board("#include <Adafruit_NeoPixel.h>\nAdafruit_NeoPixel pixel(1, RGB_BUILTIN, NEO_GRB + NEO_KHZ800);\nvoid setup() { pixel.begin(); pixel.setBrightness(51); pixel.setPixelColor(0, pixel.Color(255, 100, 0)); pixel.show(); }\nvoid loop() { delay(10); }", {{-1, 0}}, "esp32s3");
  s.start();
  s.run(0.1);
  const mcu::Machine::Color c = s.boards.machine(s.esp)->color();
  CHECK((c.red == 51 && c.green == 20 && c.blue == 0));
}
