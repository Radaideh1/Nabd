// SPDX-License-Identifier: GPL-3.0-or-later
// Sensors and chips on serial ports, SPI and I2C, with a program and the wires of a
// circuit between them.
#include "station.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace test;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr std::uint32_t kFive = 10, kRx = 11, kTx = 12, kClock = 20, kOut = 21, kIn = 22, kSelect = 23, kFree = 30;

const std::string kPort = "Serial1.begin(9600, SERIAL_8N1, 16, 17); ";
// The usual pins for SPI of an ESP32.
const std::vector<std::pair<int, std::uint32_t>> kSpi{{18, kClock}, {19, kIn}, {23, kOut}, {5, kSelect}};

// Nets of an MCP3008: CH0 to CH3 at kFree and after, and its reference at 3.3 V.
std::vector<std::uint32_t> converter() {
  return {kFree, kFree + 1, kFree + 2, kFree + 3, kOpen, kOpen, kOpen, kOpen, kPlus, kPlus, 0, kClock, kIn, kOut, kSelect, 0};
}
// Three voltages of a divider of four equal resistors: 1/4, 2/4 and 3/4 of the supply.
void divider(Station &s) {
  s.part("resistor", {0, kFree}, {1000});
  s.part("resistor", {kFree, kFree + 1}, {1000});
  s.part("resistor", {kFree + 1, kFree + 2}, {1000});
  s.part("resistor", {kFree + 2, kPlus}, {1000});
}
std::string remarks(Station &s, double seconds = 0.2) {
  s.run(seconds);
  return s.notes();
}

} // namespace

// --- Serial ports ---

TEST_CASE("an MH-Z19B tells how much carbon dioxide there is", "[buses]") {
  Station s;
  const std::size_t sensor = s.add("mhz19", {kFive, 0, kTx, kRx, kOpen});
  s.feel(sensor, 0, 812), s.feel(sensor, 1, 24.5);
  s.program("#include <MHZ19.h>\nMHZ19 gas;", kPort + "gas.begin(Serial1); gas.autoCalibration(false);",
            "Serial.printf(\"%d %.2f %d %d %d %d\\n\", gas.getCO2(), gas.getTemperature(), gas.getCO2(false), gas.getRange(), gas.getABC(), gas.errorCode); delay(200);", {{-4, kFive}, {16, kRx}, {17, kTx}});
  auto got = s.numbers();
  REQUIRE(got.size() == 6);
  CHECK(got[0] == std::round(s.felt(sensor, 0)));
  CHECK_THAT(got[1], WithinAbs(24.5, 0.4));
  CHECK(got[2] == got[0]);
  CHECK(got[3] == 5000);
  CHECK(got[4] == 0);
  CHECK(got[5] == 1);
  s.feel(sensor, 0, 2500);
  CHECK_THAT(s.numbers()[0], WithinRel(2500, 0.03));
  CHECK(s.notes() == "");
}

TEST_CASE("the PWM pin of an MH-Z19B tells the same", "[buses]") {
  Station s;
  const std::size_t sensor = s.add("mhz19", {kFive, 0, kOpen, kOpen, kData});
  s.feel(sensor, 0, 1000);
  s.program("", "pinMode(4, INPUT);", "long high = pulseIn(4, HIGH, 3000000), low = pulseIn(4, LOW, 3000000); Serial.printf(\"%ld %ld\\n\", high, low);", {{-4, kFive}, {4, kData}});
  const auto got = s.numbers(12);
  CHECK_THAT(got[0], WithinAbs(2000 + std::round(s.felt(sensor, 0)) * 200, 30));
  CHECK_THAT(5000 * (got[0] - 2000) / 1e6, WithinAbs(s.felt(sensor, 0), 1));
}

TEST_CASE("a PMS5003 tells the dust, and sleeps", "[buses]") {
  Station s;
  const std::size_t sensor = s.add("pms5003", {kFive, 0, kOpen, kTx, kRx, kOpen});
  s.feel(sensor, 0, 40);
  s.program("#include <PMS.h>\nPMS pms(Serial1);\nPMS::DATA data;", kPort, "if (pms.read(data)) Serial.printf(\"%d %d %d %lu\\n\", data.PM_AE_UG_1_0, data.PM_AE_UG_2_5, data.PM_AE_UG_10_0, millis());", {{-4, kFive}, {16, kRx}, {17, kTx}});
  auto got = s.numbers();
  CHECK(got[0] == 26);
  CHECK(got[1] == 40);
  CHECK(got[2] == 46);
  const double before = got[3];
  CHECK_THAT(s.numbers()[3] - before, WithinAbs(2000, 5)); // two lines later, one in a second
  CHECK(s.notes() == "");

  Station asked;
  asked.feel(asked.add("pms5003", {kFive, 0, kOpen, kTx, kRx, kOpen}), 0, 100);
  asked.program("#include <PMS.h>\nPMS pms(Serial1);\nPMS::DATA data;", kPort + "pms.passiveMode(); delay(2000); while (Serial1.available()) Serial1.read();",
                "bool silent = !pms.readUntil(data, 1500); pms.requestRead(); bool there = pms.readUntil(data); pms.sleep(); delay(20); pms.requestRead(); bool sleeps = !pms.readUntil(data); pms.wakeUp(); delay(50); Serial.printf(\"%d %d %d %d\\n\", silent, there, sleeps, data.PM_AE_UG_2_5);", {{-4, kFive}, {16, kRx}, {17, kTx}});
  CHECK(asked.numbers(14) == std::vector<double>{1, 1, 1, 100});
}

TEST_CASE("the other library for the PMS5003", "[buses]") {
  Station s;
  s.feel(s.add("pms5003", {kFive, 0, kOpen, kOpen, kRx, kOpen}), 0, 20);
  s.program("#include <Adafruit_PM25AQI.h>\nAdafruit_PM25AQI aqi;", kPort + "aqi.begin_UART(&Serial1);", "PM25_AQI_Data data; if (aqi.read(&data)) Serial.printf(\"%d %d %d\\n\", data.framelen, data.pm25_env, data.particles_03um);", {{-4, kFive}, {16, kRx}, {17, kTx}});
  CHECK(s.numbers() == std::vector<double>{28, 20, 3600});
}

TEST_CASE("mistakes with serial ports are explained", "[buses]") {
  const auto told = [](std::vector<std::uint32_t> nets, const std::string &setup, bool power = true) {
    Station s;
    s.add("mhz19", std::move(nets));
    std::vector<std::pair<int, std::uint32_t>> wires{{16, kRx}, {17, kTx}};
    if (power) wires.push_back({-4, kFive});
    s.program("", setup, "delay(100);", wires);
    return remarks(s);
  };
  CHECK(told({kFive, 0, kTx, kRx, kOpen}, kPort) == "");
  CHECK(told({kFive, 0, kRx, kTx, kOpen}, kPort) == "[Serial1 (RX is GPIO 16, TX is GPIO 17): TX is connected to TX, or RX to RX. The TX of one side belongs to the RX of the other.]");
  CHECK(told({kFive, 0, kTx, kRx, kOpen}, "Serial1.begin(115200, SERIAL_8N1, 16, 17);") == "[The sensor at Serial1 speaks with 9600 baud, but the program with 115200.]");
  CHECK(told({kFive, 0, kTx, kRx, kOpen}, kPort, false) == "[The sensor at Serial1 (RX is GPIO 16, TX is GPIO 17) has no supply. It needs 5 V and GND.]");
}

TEST_CASE("two boards talk to each other over two wires", "[buses]") {
  const auto talk = [](int baud, bool crossed) {
    Station s;
    const std::string open = "Serial.begin(2000000); Serial1.begin(" + std::to_string(baud) + ", SERIAL_8N1, 16, 17);";
    const io::ItemId a = s.board("void setup() { " + open + " Serial1.setTimeout(50); }\nint n = 0;\nvoid loop() { Serial1.printf(\"%d\\n\", n); String s = Serial1.readStringUntil('\\n'); if (s.toInt() == 2 * n) n++; Serial.println(n); }", {{-1, 0}, {-2, 1}, {17, 5}, {16, 6}});
    const io::ItemId b = s.board("void setup() { " + open + " }\nvoid loop() { if (Serial1.available()) Serial1.println(2 * Serial1.parseInt()); }", {{-1, 0}, {-2, 2}, {17, crossed ? 6u : 5u}, {16, crossed ? 5u : 6u}});
    s.start();
    s.run(0.2);
    std::string text = s.output(a);
    for (const io::ItemId id : {a, b})
      for (const mcu::Message &note : s.boards.machine(id)->notes()) text += "[" + note.text + "]";
    return text;
  };
  const std::string fast = talk(115200, true);
  CHECK(fast.find('[') == std::string::npos);
  CHECK(std::count(fast.begin(), fast.end(), '\n') >= 3);
  CHECK(fast.starts_with("1\r\n2\r\n3\r\n"));
  CHECK(talk(9600, false).find("TX is connected to TX") != std::string::npos);
}

// --- SPI ---

TEST_CASE("an MCP3008 measures eight voltages over SPI", "[buses]") {
  for (const char *begin : {"adc.begin(5);", "adc.begin();", "adc.begin(18, 23, 19, 5);"}) { // with the hardware and bit by bit
    Station s;
    s.add("mcp3008", converter());
    divider(s);
    s.program("#include <Adafruit_MCP3008.h>\nAdafruit_MCP3008 adc;", begin,
              "Serial.printf(\"%d %d %d %d %d %d\\n\", adc.readADC(0), adc.readADC(1), adc.readADC(2), adc.readADC(3), adc.readADCDifference(3), adc.readADCDifference(0)); delay(50);", kSpi);
    const auto got = s.numbers();
    REQUIRE(got.size() == 6);
    CHECK(got == std::vector<double>{256, 512, 768, 0, 0, 0});
    CHECK(s.notes() == "");
  }
}

TEST_CASE("the MCP3008 as programs without a library read it", "[buses]") {
  Station s;
  s.add("mcp3008", converter());
  divider(s);
  s.program("#include <SPI.h>\nSPIClass bus(HSPI);\nint read(int channel) { digitalWrite(5, LOW); bus.transfer(1); int high = bus.transfer((8 + channel) << 4); int low = bus.transfer(0); digitalWrite(5, HIGH); return (high & 3) << 8 | low; }",
            "pinMode(5, OUTPUT); digitalWrite(5, HIGH); bus.begin(18, 19, 23, 5); bus.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE3));", "Serial.printf(\"%d %d\\n\", read(1), read(2)); delay(50);", kSpi);
  CHECK(s.numbers() == std::vector<double>{512, 768});
  CHECK(s.notes() == "");
}

TEST_CASE("a MAX6675 tells the temperature of a thermocouple", "[buses]") {
  for (const bool hardware : {false, true}) {
    Station s;
    const std::size_t probe = s.add("max6675", {0, kPlus, kClock, kSelect, kIn});
    s.feel(probe, 0, 730);
    if (!hardware) s.program("#include \"max6675.h\"\nMAX6675 probe(18, 5, 19);", "delay(500);", "Serial.printf(\"%.2f %.1f\\n\", probe.readCelsius(), probe.readFahrenheit()); delay(300);", kSpi);
    else s.program("#include <SPI.h>", "pinMode(5, OUTPUT); digitalWrite(5, HIGH); SPI.begin(); delay(500);", "digitalWrite(5, LOW); uint16_t v = SPI.transfer16(0); digitalWrite(5, HIGH); Serial.printf(\"%.2f %d\\n\", (v >> 3) * 0.25, v & 4); delay(300);", kSpi);
    CHECK_THAT(s.numbers()[0], WithinAbs(s.felt(probe, 0), 0.13));
    s.feel(probe, 0, 100);
    CHECK_THAT(s.numbers()[0], WithinAbs(s.felt(probe, 0), 0.13));
    CHECK(s.notes() == "");
  }
}

TEST_CASE("a MAX6675 that is asked too often keeps its old value", "[buses]") {
  Station s;
  const std::size_t probe = s.add("max6675", {0, kPlus, kClock, kSelect, kIn});
  s.feel(probe, 0, 730);
  s.program("#include \"max6675.h\"\nMAX6675 probe(18, 5, 19);", "delay(500);", "Serial.println(probe.readCelsius()); delay(100);", kSpi);
  const double first = s.numbers()[0];
  s.feel(probe, 0, 100);
  CHECK(s.numbers()[0] == first);
}

TEST_CASE("mistakes with SPI are explained", "[buses]") {
  const std::string read = "digitalWrite(5, LOW); SPI.transfer(1); int high = SPI.transfer(0x90), low = SPI.transfer(0); digitalWrite(5, HIGH); Serial.println((high & 3) << 8 | low);", ready = "pinMode(5, OUTPUT); digitalWrite(5, HIGH); SPI.begin(); ";
  const auto told = [](const std::string &setup, std::vector<std::uint32_t> nets, std::vector<std::pair<int, std::uint32_t>> wires = kSpi) {
    Station s;
    s.add("mcp3008", std::move(nets));
    divider(s);
    s.program("#include <SPI.h>", setup, "delay(1000);", std::move(wires));
    return remarks(s);
  };
  const auto with = [](std::size_t pin, std::uint32_t net) {
    auto nets = converter();
    nets[pin] = net;
    return nets;
  };
  CHECK(told(ready + read, converter()) == "");
  CHECK(told("pinMode(5, OUTPUT); " + read, converter()).starts_with("[SPI.begin() is missing before this."));
  CHECK(told(ready + "SPI.transfer(1);", converter()) == "[SPI sends, but no chip is selected. Its CS pin must be LOW during that: digitalWrite(cs, LOW), and HIGH again after it.]");
  CHECK(told(ready + read, with(14, kOpen)) == "[The CS pin of the chip at SCK (GPIO 18) is not connected, so it never answers.]");
  CHECK(told(ready + read, with(11, kOpen)) == "[No chip for SPI is connected to SCK (GPIO 18).]");
  CHECK(told(ready + read, with(12, kOpen)) == "[The output of the chip is not connected to MISO (GPIO 19).]");
  CHECK(told(ready + read, with(13, kOpen)) == "[The input of the chip is not connected to MOSI (GPIO 23).]");
  CHECK(told(ready + read, with(8, kOpen)) == "[A chip for SPI at SCK (GPIO 18) has no supply. It needs VCC and GND.]");
  CHECK(told(ready + read, with(9, kOpen)) == "[VREF has no voltage. It is the highest one that the chip can measure: connect it to its supply.]");
  auto swapped = converter();
  std::swap(swapped[12], swapped[13]);
  CHECK(told(ready + read, swapped).starts_with("[MISO and MOSI are swapped"));
  CHECK(told(ready + "SPI.setDataMode(SPI_MODE1); " + read, converter()).starts_with("[This chip does not understand SPI_MODE1"));
  CHECK(told(ready + "SPI.setFrequency(8000000); " + read, converter()) == "[SPI runs with 8 MHz, but this chip can follow only up to 1.94 MHz with its supply.]");
}

TEST_CASE("two chips share the wires of SPI", "[buses]") {
  Station s;
  auto other = converter();
  other[1] = kFree + 2, other[14] = 24;
  s.add("mcp3008", converter());
  s.add("mcp3008", other);
  divider(s);
  auto wires = kSpi;
  wires.push_back({4, 24});
  s.program("#include <Adafruit_MCP3008.h>\nAdafruit_MCP3008 a, b;", "a.begin(5); b.begin(4);", "Serial.printf(\"%d %d\\n\", a.readADC(1), b.readADC(1)); delay(50);", wires);
  CHECK(s.numbers() == std::vector<double>{512, 768});
  CHECK(s.notes() == "");
}

// --- I2C ---

TEST_CASE("a BME680 tells four values", "[buses]") {
  Station s;
  const std::size_t sensor = s.onBus("bme680");
  for (const auto &[warmth, wet, pressure, gas] : {std::tuple(22.0, 45.0, 1005.0, 120.0), std::tuple(-10.0, 90.0, 960.0, 8.0), std::tuple(45.0, 10.0, 1040.0, 450.0)}) {
    s.feel(sensor, 0, warmth), s.feel(sensor, 1, wet), s.feel(sensor, 2, pressure), s.feel(sensor, 3, gas);
    if (s.esp == 0)
      s.program("#include <Adafruit_BME680.h>\nAdafruit_BME680 bme;", "if (!bme.begin()) Serial.println(\"-1\");", "if (bme.performReading()) Serial.printf(\"%.2f %.2f %.2f %.3f\\n\", bme.temperature, bme.humidity, bme.pressure / 100.0, bme.gas_resistance / 1000.0); delay(100);", kBus);
    const auto got = s.numbers();
    REQUIRE(got.size() == 4);
    CHECK_THAT(got[0], WithinAbs(s.felt(sensor, 0), 0.01));
    CHECK_THAT(got[1], WithinAbs(s.felt(sensor, 1), 0.03));
    CHECK_THAT(got[2], WithinAbs(s.felt(sensor, 2), 0.03));
    CHECK_THAT(got[3], WithinRel(s.felt(sensor, 3), 0.002));
  }
  CHECK(s.notes() == "");
}

TEST_CASE("SGP30, CCS811 and SCD41 tell what is in the air", "[buses]") {
  Station s;
  const std::size_t a = s.onBus("sgp30"), b = s.add("ccs811", {kPlus, 0, kScl, kSda, 0}), c = s.onBus("scd41");
  s.feel(a, 0, 900), s.feel(a, 1, 250), s.feel(b, 0, 1500), s.feel(b, 1, 80), s.feel(c, 0, 700), s.feel(c, 1, 21), s.feel(c, 2, 55);
  s.program("#include <Adafruit_SGP30.h>\n#include <Adafruit_CCS811.h>\n#include <SensirionI2cScd4x.h>\nAdafruit_SGP30 a; Adafruit_CCS811 b; SensirionI2cScd4x c; int reads = 0;",
            "Wire.begin(); if (!a.begin()) Serial.println(\"-1\"); if (!b.begin()) Serial.println(\"-2\"); c.begin(Wire, SCD41_I2C_ADDR_62); c.stopPeriodicMeasurement(); if (c.startPeriodicMeasurement()) Serial.println(\"-3\");",
            "uint16_t co2; float t, h; bool ready = false; a.IAQmeasure(); c.getDataReadyStatus(ready); if (ready && b.available() && !b.readData() && !c.readMeasurement(co2, t, h)) Serial.printf(\"%d %d %d %d %d %.2f %.2f %d\\n\", a.eCO2, a.TVOC, b.geteCO2(), b.getTVOC(), co2, t, h, ++reads); delay(1000);", kBus);
  auto got = s.numbers(12);
  REQUIRE(got.size() == 8);
  CHECK(got[0] == 400); // the SGP30 still warms up
  CHECK(got[1] == 0);
  CHECK(got[2] == std::round(s.felt(b, 0)));
  CHECK(got[3] == std::round(s.felt(b, 1)));
  CHECK(got[4] == std::round(s.felt(c, 0)));
  CHECK_THAT(got[5], WithinAbs(s.felt(c, 1), 0.01));
  CHECK_THAT(got[6], WithinAbs(s.felt(c, 2), 0.01));
  s.run(6);
  got = s.numbers(12);
  CHECK(got[0] == std::round(s.felt(a, 0)));
  CHECK(got[1] == std::round(s.felt(a, 1)));
  CHECK(s.notes() == "");
}

TEST_CASE("the SCD41 with its other library, and one measurement", "[buses]") {
  Station s;
  s.feel(s.onBus("scd41"), 0, 1200);
  s.program("#include <SparkFun_SCD4x_Arduino_Library.h>\nSCD4x air;", "Wire.begin(); if (!air.begin(Wire, false)) Serial.println(\"-1\");", "air.measureSingleShot(); if (air.readMeasurement()) Serial.printf(\"%d %.1f %.1f %d\\n\", air.getCO2(), air.getTemperature(), air.getHumidity(), air.readMeasurement());", kBus);
  const auto got = s.numbers(12);
  CHECK_THAT(got[0], WithinRel(1200, 0.02));
  CHECK(got[3] == 0); // the same value is not told twice
}

TEST_CASE("a CCS811 without WAK at ground is explained", "[buses]") {
  Station s;
  s.add("ccs811", {kPlus, 0, kScl, kSda, kOpen});
  s.program("#include <Adafruit_CCS811.h>\nAdafruit_CCS811 air;", "Serial.println(air.begin());", "delay(1000);", kBus);
  CHECK(remarks(s) == "[WAK of the CCS811 must be connected to GND. Otherwise it sleeps and does not answer.]");
  CHECK(s.output(s.esp) == "0\r\n");
}

TEST_CASE("VEML7700 and TSL2561 measure light", "[buses]") {
  Station s;
  const std::size_t a = s.onBus("veml7700"), b = s.onBus("tsl2561");
  s.program("#include <Adafruit_VEML7700.h>\n#include <Adafruit_TSL2561_U.h>\nAdafruit_VEML7700 a; Adafruit_TSL2561_Unified b(TSL2561_ADDR_FLOAT, 1);",
            "if (!a.begin()) Serial.println(\"-1\"); if (!b.begin()) Serial.println(\"-2\"); b.enableAutoRange(true); b.setIntegrationTime(TSL2561_INTEGRATIONTIME_101MS);",
            "sensors_event_t event; b.getEvent(&event); float automatic = a.readLux(VEML_LUX_AUTO); a.setGain(VEML7700_GAIN_1_8); a.setIntegrationTime(VEML7700_IT_100MS); Serial.printf(\"%.3f %.3f %.3f %.1f\\n\", automatic, a.readLux(VEML_LUX_CORRECTED), a.readLux(), event.light);", kBus);
  for (const double lux : {5.0, 100.0, 900.0, 20000.0}) {
    s.feel(a, 0, lux), s.feel(b, 0, lux);
    const auto got = s.numbers(15);
    const double is = s.felt(a, 0), other = s.felt(b, 0);
    CAPTURE(is);
    CHECK_THAT(got[0], WithinRel(is, 0.03) || WithinAbs(is, 0.5));
    CHECK_THAT(got[1], WithinRel(is, 0.005) || WithinAbs(is, 0.5));
    CHECK(got[2] <= got[1]); // without the correction it is too little in strong light
    CHECK_THAT(got[3], WithinRel(other, 0.02) || WithinAbs(other, 1));
  }
  CHECK(s.notes() == "");
}

TEST_CASE("a TCS34725 tells a colour", "[buses]") {
  Station s;
  const std::size_t sensor = s.onBus("tcs34725");
  s.feel(sensor, 0, 80), s.feel(sensor, 1, 40), s.feel(sensor, 2, 20);
  s.program("#include <Adafruit_TCS34725.h>\nAdafruit_TCS34725 tcs(TCS34725_INTEGRATIONTIME_50MS, TCS34725_GAIN_4X);", "if (!tcs.begin()) Serial.println(\"-1\");",
            "uint16_t r, g, b, c; tcs.getRawData(&r, &g, &b, &c); float red, green, blue; tcs.getRGB(&red, &green, &blue); Serial.printf(\"%d %d %d %d %.1f %.1f %.1f %d\\n\", r, g, b, c, red, green, blue, tcs.calculateColorTemperature(r, g, b));", kBus);
  auto got = s.numbers();
  CHECK_THAT(got[0] / got[1], WithinAbs(2, 0.01));
  CHECK_THAT(got[4] + got[5] + got[6], WithinAbs(255, 0.5));
  CHECK(got[4] > got[5]);
  CHECK(got[5] > got[6]);
  for (const std::size_t i : {0u, 1u, 2u}) s.feel(sensor, i, 60);
  CHECK_THAT(s.numbers()[7], WithinAbs(6350, 100)); // three equal parts are daylight
}

TEST_CASE("an APDS-9960 feels how a hand moves", "[buses]") {
  Station s;
  const std::size_t sensor = s.onBus("apds9960");
  s.feel(sensor, 0, 5);
  s.program("#include <Adafruit_APDS9960.h>\nAdafruit_APDS9960 apds;", "if (!apds.begin()) Serial.println(\"-1\"); apds.enableProximity(true); apds.enableGesture(true);", "uint8_t g = apds.readGesture(); if (g) Serial.printf(\"%d\\n\", g);", kBus);
  const auto moves = [&](std::size_t slider, double from, double to) {
    s.feel(sensor, slider, 0);
    s.run(1);
    s.output(s.esp);
    s.feel(sensor, slider, from);
    s.run(0.15);
    s.feel(sensor, slider, to);
    s.run(0.15);
    s.feel(sensor, slider, 0);
    s.run(0.6);
    return s.output(s.esp);
  };
  CHECK(moves(1, -8, 8) == "4\n"); // right
  CHECK(moves(1, 8, -8) == "3\n");
  CHECK(moves(2, -8, 8) == "1\n"); // up
  CHECK(moves(2, 8, -8) == "2\n");
  s.feel(sensor, 0, 20); // too far away
  CHECK(moves(1, -8, 8) == "");

  Station near;
  const std::size_t hand = near.onBus("apds9960");
  near.feel(hand, 0, 10);
  near.program("#include <Adafruit_APDS9960.h>\nAdafruit_APDS9960 apds;", "apds.begin(); apds.enableProximity(true); apds.enableColor(true); delay(50);", "uint16_t r, g, b, c; apds.getColorData(&r, &g, &b, &c); Serial.printf(\"%d %d %d\\n\", apds.readProximity(), apds.colorDataReady(), c > 0); delay(50);", kBus);
  const auto far = near.numbers();
  CHECK(far[1] == 1);
  CHECK(far[2] == 1);
  near.feel(hand, 0, 5);
  CHECK(near.numbers()[0] > 2 * far[0]);
}

TEST_CASE("an INA226 measures current, voltage and power", "[buses]") {
  Station s;
  s.add("ina226", {kPlus, 0, kScl, kSda, kPlus, kFree, kFree});
  s.part("resistor", {kFree, 0}, {33});
  s.program("#include <INA226.h>\nINA226 meter(0x40);", "Wire.begin(); if (!meter.begin()) Serial.println(\"-1\"); if (meter.setMaxCurrentShunt(0.8, 0.1)) Serial.println(\"-2\"); meter.setAverage(INA226_4_SAMPLES);",
            "delay(50); Serial.printf(\"%.4f %.3f %.3f %.3f %d\\n\", meter.getBusVoltage(), meter.getShuntVoltage_mV(), meter.getCurrent_mA(), meter.getPower_mW(), meter.isConversionReady());", kBus);
  const auto got = s.numbers();
  const double plus = s.volts(kPlus), after = s.volts(kFree), current = after / 33;
  CHECK_THAT(got[0], WithinAbs(after, 0.0013));
  CHECK_THAT(got[1], WithinAbs((plus - after) * 1e3, 0.003));
  CHECK_THAT(got[2], WithinAbs(current * 1e3, 0.1));
  CHECK_THAT(got[3], WithinAbs(after * current * 1e3, 1.3));
  CHECK(got[4] == 1);
  CHECK(s.notes() == "");
}

TEST_CASE("an MCP4725 gives a voltage", "[buses]") {
  Station s;
  s.add("mcp4725", {kPlus, 0, kScl, kSda, kFree});
  s.part("resistor", {kFree, 0}, {10000});
  s.program("#include <Adafruit_MCP4725.h>\nAdafruit_MCP4725 dac;", "if (!dac.begin(0x62)) Serial.println(\"-1\");", "for (int v = 0; v < 4096; v += 1024) { dac.setVoltage(v, false); delay(100); Serial.println(v); delay(100); }", kBus);
  for (int i = 0; i < 4; ++i) {
    const double value = s.numbers()[0];
    CHECK_THAT(s.volts(kFree), WithinAbs(s.volts(kPlus) * value / 4096, 0.003));
  }
}

TEST_CASE("a PCF8574 gives eight more pins", "[buses]") {
  // P0 drives an LED against the supply, P1 reads a switch to ground, P2 is open.
  Station s;
  s.add("pcf8574", {kPlus, 0, kScl, kSda, kFree + 5, kFree, kFree + 1, kOpen, kOpen, kOpen, kOpen, kOpen, kOpen});
  s.part("resistor", {kPlus, kFree}, {1000});
  const std::size_t key = s.part("contact", {kFree + 1, 0});
  auto wires = kBus;
  wires.push_back({4, kFree + 5});
  s.program("#include <PCF8574.h>\nPCF8574 pins(0x20);", "pinMode(4, INPUT_PULLUP); Wire.begin(); if (!pins.begin()) Serial.println(\"-1\");",
            "pins.write(0, LOW); delay(20); int told = digitalRead(4); Serial.printf(\"%d %d %d %d\\n\", told, pins.read(0), pins.read(1), pins.read(2)); pins.write(0, HIGH); delay(100);", wires);
  CHECK(s.numbers() == std::vector<double>{1, 0, 1, 1});
  s.set(key, 1);
  s.run(0.02);
  CHECK(s.numbers() == std::vector<double>{1, 0, 0, 1});
  CHECK(s.notes() == "");
}

TEST_CASE("an MCP23017 gives sixteen more pins, and tells about changes", "[buses]") {
  Station s;
  std::vector<std::uint32_t> nets(23, kOpen);
  nets[0] = kPlus, nets[1] = 0, nets[2] = kScl, nets[3] = kSda, nets[5] = kFree + 5;
  nets[7] = kFree, nets[7 + 9] = kFree + 1; // GPA0 and GPB1
  s.add("mcp23017", nets);
  s.part("resistor", {kFree, 0}, {1000});
  const std::size_t key = s.part("contact", {kFree + 1, 0});
  auto wires = kBus;
  wires.push_back({4, kFree + 5});
  s.program("#include <Adafruit_MCP23X17.h>\nAdafruit_MCP23X17 mcp;",
            "pinMode(4, INPUT); if (!mcp.begin_I2C()) Serial.println(\"-1\"); mcp.pinMode(0, OUTPUT); mcp.pinMode(9, INPUT_PULLUP); mcp.pinMode(10, INPUT_PULLUP); mcp.setupInterrupts(true, false, LOW); mcp.setupInterruptPin(9, CHANGE);",
            "static int n = 0; mcp.digitalWrite(0, n++ % 2); delay(20); int told = digitalRead(4), pin = mcp.getLastInterruptPin(); Serial.printf(\"%d %d %d %d %d\\n\", mcp.digitalRead(0), mcp.digitalRead(9), mcp.digitalRead(10), told, pin); mcp.clearInterrupts(); delay(30);", wires);
  auto got = s.numbers();
  CHECK_THAT(s.volts(kFree), WithinAbs(got[0] * s.volts(kPlus) * 1000 / 1050, 0.05));
  CHECK(std::vector<double>(got.begin() + 1, got.end()) == std::vector<double>{1, 1, 1, 255});
  s.set(key, 1);
  got = s.numbers();
  CAPTURE(s.first);
  CHECK(s.first.find(" 0 1 0 9\n") != std::string::npos); // INTA is LOW, and pin 9 did it
  CHECK(std::vector<double>(got.begin() + 1, got.end()) == std::vector<double>{0, 1, 1, 255}); // cleared again
  CHECK(s.notes() == "");
}

TEST_CASE("two equal sensors stand behind a TCA9548A", "[buses]") {
  Station s;
  std::vector<std::uint32_t> nets(21, kOpen);
  nets[0] = kPlus, nets[1] = 0, nets[2] = kScl, nets[3] = kSda;
  nets[5] = kFree, nets[6] = kFree + 1, nets[5 + 2 * 3] = kFree + 2, nets[6 + 2 * 3] = kFree + 3; // ways 0 and 3
  s.add("tca9548a", nets);
  const std::size_t a = s.add("aht20", {kPlus, 0, kFree + 1, kFree}), b = s.add("aht20", {kPlus, 0, kFree + 3, kFree + 2});
  s.feel(a, 0, 10), s.feel(b, 0, 30);
  s.program("#include <TCA9548.h>\n#include <Adafruit_AHTX0.h>\nTCA9548 ways(0x70); Adafruit_AHTX0 a, b;\nfloat read(int way, Adafruit_AHTX0 &sensor) { ways.selectChannel(way); sensors_event_t h, t; sensor.getEvent(&h, &t); return t.temperature; }",
            "Wire.begin(); if (!ways.begin()) Serial.println(\"-1\"); ways.selectChannel(0); if (!a.begin()) Serial.println(\"-2\"); ways.selectChannel(3); if (!b.begin()) Serial.println(\"-3\");", "Serial.printf(\"%.2f %.2f\\n\", read(0, a), read(3, b)); delay(50);", kBus);
  const auto got = s.numbers();
  CHECK_THAT(got[0], WithinAbs(s.felt(a, 0), 0.01));
  CHECK_THAT(got[1], WithinAbs(s.felt(b, 0), 0.01));
  CHECK(s.notes() == "");

  Station closed;
  closed.add("tca9548a", nets);
  closed.add("aht20", {kPlus, 0, kFree + 1, kFree});
  closed.program("#include <Wire.h>", "Wire.begin(); Wire.beginTransmission(0x38); Wire.write(0xAC); Serial.println(Wire.endTransmission());", "delay(1000);", kBus);
  CHECK(remarks(closed) == "[0x38 is behind a way of the TCA9548A that is closed. Open it first with selectChannel().]");
}

TEST_CASE("an MPR121 feels a finger", "[buses]") {
  Station s;
  const std::size_t keys = s.add("mpr121", {kPlus, 0, kScl, kSda, kFree});
  auto wires = kBus;
  wires.push_back({4, kFree});
  s.program("#include <Adafruit_MPR121.h>\nAdafruit_MPR121 cap;\nvolatile int told = 0;\nvoid tell() { told++; }", "attachInterrupt(4, tell, FALLING); if (!cap.begin(0x5A)) Serial.println(\"-1\");", "Serial.printf(\"%d %d %d %d\\n\", cap.touched(), cap.filteredData(4), cap.baselineData(4), told); delay(50);", wires);
  CHECK(s.numbers() == std::vector<double>{0, 720, 720, 0});
  s.feel(keys, 0, 5); // the fifth key
  s.run(0.1);
  const auto got = s.numbers();
  CHECK(got[0] == 16);
  CHECK(got[1] < 600);
  CHECK(got[3] == 1);
  s.feel(keys, 0, 0);
  s.run(0.1);
  CHECK(s.numbers()[0] == 0);
}

TEST_CASE("an ACS712 turns a current into a voltage", "[buses]") {
  for (const auto &[range, perAmpere] : {std::pair(0.0, 0.185), std::pair(1.0, 0.1), std::pair(2.0, 0.066)})
    for (const double amperes : {-3.0, 0.0, 2.0}) {
      Bench b;
      b.part("vsource", {1, 0}, {5});
      b.part("ground", {0});
      b.part("isource", {3, 0}, {amperes}); // it leaves at its upper pin
      b.part("acs712", {1, 2, 0, 3, 0}, {range});
      b.start();
      b.run(0.01);
      CHECK_THAT(b.volts(2), WithinAbs(2.5 + amperes * perAmpere, 0.01));
    }
}

TEST_CASE("sensors on ports and SPI do not depend on how a time is divided", "[buses]") {
  const auto output = [](double slice) {
    Station s;
    s.add("pms5003", {kFive, 0, kOpen, kTx, kRx, kOpen});
    s.add("mcp3008", converter());
    divider(s);
    auto wires = kSpi;
    wires.insert(wires.end(), {{-4, kFive}, {16, kRx}, {17, kTx}});
    s.program("#include <PMS.h>\n#include <Adafruit_MCP3008.h>\nPMS pms(Serial1);\nPMS::DATA data;\nAdafruit_MCP3008 adc;", kPort + "adc.begin(18, 23, 19, 5);", "if (pms.read(data)) Serial.printf(\"%lu %d %d\\n\", micros(), data.PM_AE_UG_2_5, adc.readADC(2));", wires);
    for (double t = 0; t < 2.5 - 1e-9; t += slice) s.run(slice);
    return s.output(s.esp);
  };
  const std::string whole = output(2.5);
  CHECK(std::count(whole.begin(), whole.end(), '\n') == 2);
  CHECK(output(0.0173) == whole);
}
