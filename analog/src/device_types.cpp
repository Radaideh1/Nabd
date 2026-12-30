// SPDX-License-Identifier: GPL-3.0-or-later
// Sensors and chips that talk to a program, seen from the circuit around them.
// What they say comes from outside, see Drive.
#include "blocks.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace analog {
namespace {

constexpr Quantity kWarmth{"Temperature", "°C", -20, 60, false, 55};
constexpr Quantity kRoom{"Temperature", "°C", 0, 50, false, 50};
constexpr Quantity kProbe{"Temperature", "°C", -10, 90, false, 35};
constexpr Quantity kHumidity{"Humidity", "%", 0, 100};
constexpr Quantity kRoomHumidity{"Humidity", "%", 20, 90};
constexpr Quantity kPressure{"Air pressure", "hPa", 950, 1050, false, 65};
constexpr Quantity kLight{"Light", "lx", 1, 5e4, true, 50};
constexpr Quantity kDistance{"Distance", "cm", 2, 400, true, 50};
constexpr Quantity kRoll{"Roll", "°", -90, 90, false, 50, true};

constexpr Quantity kMoreHumidity[] = {kHumidity};
constexpr Quantity kMoreRoomHumidity[] = {kRoomHumidity};
constexpr Quantity kMorePressure[] = {kPressure};
constexpr Quantity kMoreWeather[] = {kHumidity, kPressure};
constexpr Quantity kMoreTilt[] = {{"Pitch", "°", -90, 90, false, 50, true}};
constexpr Quantity kMorePosition[] = {kRoll, {"Pitch", "°", -90, 90, false, 50, true}};
constexpr Quantity kMoreMotion[] = {{"Pitch", "°", -90, 90, false, 50, true}, {"Turn", "°/s", -250, 250, false, 50, true}};

constexpr Quantity kAway{"Distance", "m", 0, 10000, false, 0};

constexpr Quantity kRfidCard{"Card", "", 0, 3, false, 0};
constexpr Quantity kSatellites{"Satellites", "", 0, 12, false, 70};
constexpr Parameter kPlaceNow[] = {{"Latitude", "°", 31.9539, -90, 90, false, "North of the equator."}, {"Longitude", "°", 35.9106, -180, 180, false, "East of Greenwich."}, {"Altitude", "m", 800, -400, 9000, false, ""}};

constexpr Parameter kModbusAddress[] = {{"Modbus address", "", 1, 1, 247, false, "As in node.begin(address, Serial2)"}};

constexpr Quantity kContrast{"Contrast", "%", 0, 100, false, 50, true};

constexpr Quantity kBrightness{"Light", "lx", 1, 1e5, true, 50};
constexpr Quantity kCarbon{"CO₂", "ppm", 400, 5000, true, 30};
constexpr Quantity kMayBeCarbon{"eCO₂", "ppm", 400, 5000, true, 30};
constexpr Quantity kDust{"PM2.5", "µg/m³", 0, 500, false, 5};
constexpr Quantity kFurnace{"Temperature", "°C", 0, 1000, false, 20};
constexpr Quantity kRed{"Red", "%", 0, 100, false, 70, true};
constexpr Quantity kLaser{"Distance", "cm", 3, 250, true, 50};
constexpr Quantity kHeading{"Direction", "°", 0, 360, false, 0};
constexpr Quantity kNamedHeading{"Turn", "°", 0, 360, false, 0, true};
constexpr Quantity kPosition{"Position", "", 0, 100, false, 50};
constexpr Quantity kMorePressed[] = {{"Button", "", 0, 1, false, 0}};
constexpr Quantity kFlow{"Flow", "L/min", 0, 30, false, 40};
constexpr Quantity kWind{"Wind", "km/h", 0, 120, false, 25};
constexpr Quantity kRainfall{"Rain", "mm/h", 0, 600, false, 50};
constexpr Quantity kHand{"Hand at", "cm", 1, 20, false, 100};
constexpr Quantity kKey{"Key", "", 0, 12, false, 0};
constexpr Quantity kMoreAir[] = {kHumidity, kPressure, {"Gas", "kΩ", 5, 500, true, 70}};
constexpr Quantity kMoreVapour[] = {{"TVOC", "ppb", 0, 1000, false, 12}};
constexpr Quantity kMoreWarmth[] = {kWarmth};
constexpr Quantity kMoreClimate[] = {kWarmth, kHumidity};
constexpr Quantity kMoreColours[] = {{"Green", "%", 0, 100, false, 50, true}, {"Blue", "%", 0, 100, false, 30, true}};
constexpr Quantity kMoreHand[] = {{"Right", "cm", -10, 10, false, 50, true}, {"Up", "cm", -10, 10, false, 50, true}};

constexpr const char *kAddressNote = "Two of them on the same wires need different addresses. On the real module a pin or a small bridge chooses it.";
constexpr Parameter kBoschAddress[] = {{"Address: 0 for 0x76, 1 for 0x77", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kShtAddress[] = {{"Address: 0 for 0x44, 1 for 0x45", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kLightAddress[] = {{"Address: 0 for 0x23, 1 for 0x5C", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kMotionAddress[] = {{"Address: 0 for 0x68, 1 for 0x69", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kTiltAddress[] = {{"Address: 0 for 0x53, 1 for 0x1D", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kPositionAddress[] = {{"Address: 0 for 0x28, 1 for 0x29", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kAdcAddress[] = {{"Address: 0x48 and this number, 0 to 3", "", 0, 0, 3, false, kAddressNote}};
constexpr Parameter kMeterAddress[] = {{"Address: 0 to 3 for 0x40, 0x41, 0x44, 0x45", "", 0, 0, 3, false, kAddressNote}};

constexpr Parameter kOledAddress[] = {{"Address: 0 for 0x3C, 1 for 0x3D", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kLcdAddress[] = {{"Address: 0 for 0x27, 1 for 0x3F", "", 0, 0, 1, false, kAddressNote}};

constexpr Parameter kGasAddress[] = {{"Address: 0 for 0x77, 1 for 0x76", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kVapourAddress[] = {{"Address: 0 for 0x5A, 1 for 0x5B", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kDiodeAddress[] = {{"Address: 0 to 2 for 0x39, 0x29, 0x49", "", 0, 0, 2, false, kAddressNote}};
constexpr Parameter kOutputAddress[] = {{"Address: 0x60 and this number, 0 to 7", "", 2, 0, 7, false, kAddressNote}};
constexpr Parameter kPinsAddress[] = {{"Address: 0x20 and this number, 0 to 7", "", 0, 0, 7, false, kAddressNote}};
constexpr Parameter kSwitchAddress[] = {{"Address: 0x70 and this number, 0 to 7", "", 0, 0, 7, false, kAddressNote}};
constexpr Parameter kFineAddress[] = {{"Address: 0x40 and this number, 0 to 15", "", 0, 0, 15, false, kAddressNote}};
constexpr Parameter kTouchAddress[] = {{"Address: 0x5A and this number, 0 to 3", "", 0, 0, 3, false, kAddressNote}};

constexpr Parameter kPageAddress[] = {{"Address: 0x50 and this number, 0 to 7", "", 7, 0, 7, false, kAddressNote}};
constexpr const char *kDateNote = "With this date the clock begins after a reset of the simulation. A program can set another one.";
constexpr Parameter kDate[] = {{"Year", "", 2027, 2000, 2099, false, kDateNote}, {"Month", "", 1, 1, 12, false, kDateNote}, {"Day", "", 1, 1, 31, false, kDateNote}, {"Hour", "", 12, 0, 23, false, kDateNote}, {"Minute", "", 0, 0, 59, false, kDateNote}};

constexpr Measure kClock[] = {{"Supply", 0, 1}, {"SCL", 2, 1}, {"SDA", 3, 1}, {"SQW", 4, 1}, {"Current", 0}};
constexpr Measure kOnBus[] = {{"Supply", 0, 1}, {"SCL", 2, 1}, {"SDA", 3, 1}, {"Current", 0}};
constexpr Measure kOnWire[] = {{"Supply", 0, 2}, {"Data", 1, 2}, {"Current", 0}};
constexpr Measure kSound[] = {{"Supply", 0, 3}, {"Trig", 1, 3}, {"Echo", 2, 3}, {"Current", 0}};
constexpr Measure kInputs[] = {{"Supply", 0, 1}, {"A0", 4, 1}, {"A1", 5, 1}, {"A2", 6, 1}, {"A3", 7, 1}};
constexpr Measure kShunt[] = {{"Supply", 0, 1}, {"Bus", 5, 1}, {"Through", 4}};

constexpr Measure kFineShunt[] = {{"Supply", 0, 1}, {"VBUS", 6, 1}, {"Through", 4}};
constexpr Measure kCard[] = {{"Supply", 0, 1}, {"SCK", 2, 1}, {"MISO", 3, 1}, {"MOSI", 4, 1}, {"CS", 5, 1}, {"Current", 0}};
constexpr Measure kFlash[] = {{"Supply", 0, 1}, {"CLK", 5, 1}, {"DO", 3, 1}, {"DI", 4, 1}, {"CS", 2, 1}, {"Current", 0}};
constexpr Measure kRadio[] = {{"Supply", 0, 1}, {"SCK", 2, 1}, {"NSS", 5, 1}, {"DIO0", 7, 1}, {"Current", 0}};
constexpr Measure kRadio1262[] = {{"Supply", 0, 1}, {"SCK", 2, 1}, {"NSS", 5, 1}, {"DIO1", 8, 1}, {"Current", 0}};
constexpr Measure kReader[] = {{"Supply", 0, 1}, {"SCK", 3, 1}, {"SDA", 6, 1}, {"Current", 0}};
constexpr Measure kPositioned[] = {{"Supply", 0, 1}, {"RX", 2, 1}, {"TX", 3, 1}, {"Current", 0}};
constexpr Measure kRemote[] = {{"Supply", 0, 1}, {"OUT", 2, 1}, {"Current", 0}};
constexpr Measure kTransceiver[] = {{"Supply", 0, 1}, {"RO", 5, 1}, {"DI", 2, 1}, {"A", 6, 1}, {"B", 7, 1}, {"Current", 0}};
constexpr Measure kFieldSensor[] = {{"Supply", 0, 1}, {"A", 2, 1}, {"B", 3, 1}, {"Current", 0}};
constexpr Measure kCan[] = {{"Supply", 0, 1}, {"CS", 5, 1}, {"CANH", 7, 1}, {"CANL", 8, 1}, {"Current", 0}};
constexpr Measure kCable[] = {{"Supply", 0, 1}, {"SCK", 2, 1}, {"CS", 5, 1}, {"Current", 0}};
constexpr Measure kBusDriver[] = {{"Supply", 0, 1}, {"CRX", 3, 1}, {"CANH", 4, 1}, {"CANL", 5, 1}, {"Current", 0}};
constexpr Measure kParallel[] = {{"Supply", 1, 0}, {"V0", 2, 0}, {"RS", 3, 0}, {"E", 5, 0}, {"Light", 14}};
constexpr Measure kDigits[] = {{"Supply", 2, 3}, {"CLK", 0, 3}, {"DIO", 1, 3}, {"Current", 2}};
constexpr Measure kStrip[] = {{"Supply", 0, 1}, {"Current", 0}};
constexpr Measure kShifted[] = {{"Supply", 0, 1}, {"DIN", 2, 1}, {"CS", 3, 1}, {"CLK", 4, 1}, {"Current", 0}};
constexpr Measure kColourful[] = {{"Supply", 0, 1}, {"CS", 2, 1}, {"DC", 4, 1}, {"LED", 7, 1}, {"Current", 0}};
constexpr Measure kOnPort[] = {{"Supply", 0, 1}, {"RX", 2, 1}, {"TX", 3, 1}, {"PWM", 4, 1}, {"Current", 0}};
constexpr Measure kDustPort[] = {{"Supply", 0, 1}, {"RX", 3, 1}, {"TX", 4, 1}, {"Current", 0}};
constexpr Measure kChannels[] = {{"VDD", 8, 15}, {"VREF", 9, 15}, {"CH0", 0, 15}, {"CH1", 1, 15}, {"CS", 14, 15}};
constexpr Measure kThermocouple[] = {{"Supply", 1, 0}, {"CS", 3, 0}, {"SO", 4, 0}};
constexpr Measure kOutput[] = {{"Supply", 0, 1}, {"Out", 4, 1}, {"Current out", 4}};

constexpr Measure kAmplifier[] = {{"Supply", 0, 1}, {"E+", 4, 1}, {"A+ to A−", 6, 7}, {"DT", 2, 1}, {"SCK", 3, 1}};
constexpr Measure kKnob[] = {{"CLK", 0, 4}, {"DT", 1, 4}, {"SW", 2, 4}};

constexpr double kPullOhms = 10e3, kPinOhms = 50, kMostSupply = 5.5;

// It takes about this current at 3.3 V.
void addSupply(const Part &p, Builder &b, std::uint32_t ground, double milliamperes, std::uint32_t supply = 0) {
  if (p.nets[supply] != Part::kOpen && p.nets[ground] != Part::kOpen) b.resistor(supply, ground, 3300 / milliamperes);
}
// Pins that it drives by itself, HIGH with the voltage at `high`, or holds HIGH weakly.
void addDrives(const Part &p, Builder &b, std::uint32_t ground, std::uint32_t high = 0) {
  constexpr double kWeakOhms = 100e3;
  for (std::uint32_t pin = 0; pin < p.drives.size(); ++pin) {
    if (p.nets[pin] == Part::kOpen) continue;
    if (p.drives[pin].kind == Drive::Kind::Volts) b.resistor(pin, p.drives[pin].volts > 0 ? high : ground, kPinOhms);
    if (p.drives[pin].kind == Drive::Kind::PullUp) b.resistor(pin, high, kWeakOhms);
  }
}

// VCC, GND, SCL and SDA. The usual modules have resistors that hold both lines
// HIGH. Most have a regulator for them, so that they stay near 3.3 V with a supply of 5 V.
template <int Microamperes, bool Regulated> void buildModule(const Part &p, Builder &b) {
  addSupply(p, b, 1, Microamperes / 1000.0);
  if (p.nets[0] == Part::kOpen || (p.nets[2] == Part::kOpen && p.nets[3] == Part::kOpen)) return;
  std::uint32_t high = 0;
  if constexpr (Regulated) {
    if (p.nets[1] == Part::kOpen) return;
    high = b.innerNode();
    const std::uint32_t most = b.innerNode();
    b.voltage(most, 1, 3);
    b.resistor(0, high, 1e3);
    addDiode(b, high, most, 0.3, 1, 1);
  }
  for (const std::uint32_t pin : {2u, 3u})
    if (p.nets[pin] != Part::kOpen) b.resistor(pin, high, kPullOhms);
}
void buildAds1115(const Part &p, Builder &b) {
  buildModule<150, false>(p, b);
  if (p.nets[1] == Part::kOpen) return;
  for (std::uint32_t pin = 4; pin < 8; ++pin)
    if (p.nets[pin] != Part::kOpen) b.resistor(pin, 1, 10e6);
}
void buildIna219(const Part &p, Builder &b) {
  buildModule<1000, false>(p, b);
  if (p.nets[4] != Part::kOpen && p.nets[5] != Part::kOpen) b.resistor(4, 5, 0.1);
  if (p.nets[1] != Part::kOpen && p.nets[5] != Part::kOpen) b.resistor(5, 1, 320e3);
}

// VCC, DATA and GND. The module of a DHT has the resistor, a bare DS18B20 has not.
template <int Microamperes, bool Pulled> void buildWire(const Part &p, Builder &b) {
  addSupply(p, b, 2, Microamperes / 1000.0);
  if constexpr (Pulled)
    if (p.nets[0] != Part::kOpen && p.nets[1] != Part::kOpen) b.resistor(1, 0, kPullOhms);
  addDrives(p, b, 2);
}
// VCC, TRIG, ECHO and GND
void buildUltrasonic(const Part &p, Builder &b) {
  addSupply(p, b, 3, 10);
  if (p.nets[1] != Part::kOpen && p.nets[3] != Part::kOpen) b.resistor(1, 3, 100e3);
  addDrives(p, b, 3);
}

// SQW only pulls its wire to LOW. The module of a DS3231 has a resistor for it.
template <int Microamperes, bool Pulled> void buildClock(const Part &p, Builder &b) {
  buildModule<Microamperes, true>(p, b);
  if constexpr (Pulled)
    if (p.nets[0] != Part::kOpen && p.nets[4] != Part::kOpen) b.resistor(4, 0, kPullOhms);
  if (p.nets[1] != Part::kOpen) addDrives(p, b, 1);
}

void buildIna226(const Part &p, Builder &b) {
  buildModule<330, false>(p, b);
  if (p.nets[4] != Part::kOpen && p.nets[5] != Part::kOpen) b.resistor(4, 5, 0.1);
  if (p.nets[1] == Part::kOpen) return;
  for (const std::uint32_t pin : {4u, 5u, 6u})
    if (p.nets[pin] != Part::kOpen) b.resistor(pin, 1, pin == 6 ? 830e3 : 10e6);
}
// The module of a CCS811 holds WAK at HIGH, that of an MPR121 IRQ, that of a VL53L0X XSHUT.
template <int Microamperes> void buildFivePins(const Part &p, Builder &b) {
  buildModule<Microamperes, true>(p, b);
  if (p.nets[0] != Part::kOpen && p.nets[4] != Part::kOpen) b.resistor(4, 0, kPullOhms);
  addDrives(p, b, 1);
}
template <int Microamperes> void buildExpander(const Part &p, Builder &b) {
  buildModule<Microamperes, false>(p, b);
  addDrives(p, b, 1);
}
// The same with OE, and with 220 ohms before each output, so that a LED stands it.
void buildSixteen(const Part &p, Builder &b) {
  buildModule<6000, false>(p, b);
  if (p.nets[1] == Part::kOpen) return;
  if (p.nets[4] != Part::kOpen) b.resistor(4, 1, 10e3);
  if (p.nets[0] == Part::kOpen) return;
  for (std::uint32_t pin = 5; pin < p.drives.size(); ++pin)
    if (p.nets[pin] != Part::kOpen && p.drives[pin].kind == Drive::Kind::Volts) b.resistor(pin, p.drives[pin].volts > 0 ? 0 : 1, 220);
}
void buildMcp4725(const Part &p, Builder &b) {
  buildModule<210, false>(p, b);
  if (p.nets[1] == Part::kOpen || p.nets[4] == Part::kOpen || p.drives.size() <= 4 || p.drives[4].kind != Drive::Kind::Volts) return;
  const std::uint32_t out = b.innerNode();
  b.voltage(out, 1, p.drives[4].volts);
  b.resistor(out, 4, 1);
}
// They need 5 V, but speak with 3.3 V.
template <int Milliamperes> void buildSerial(const Part &p, Builder &b) {
  addSupply(p, b, 1, Milliamperes);
  if (p.nets[1] == Part::kOpen) return;
  const std::uint32_t high = b.innerNode();
  b.voltage(high, 1, 3.3);
  addDrives(p, b, 1, high);
}
// The module holds CS at HIGH, so that the card is not selected by chance.
void buildCard(const Part &p, Builder &b) {
  buildSerial<15>(p, b);
  if (p.nets[0] != Part::kOpen && p.nets[1] != Part::kOpen && p.nets[5] != Part::kOpen) b.resistor(5, 0, kPullOhms);
}
void buildFlash(const Part &p, Builder &b) {
  addSupply(p, b, 1, 4);
  if (p.nets[0] != Part::kOpen && p.nets[1] != Part::kOpen) addDrives(p, b, 1);
}
// VCC GND SCK MISO MOSI NSS RST DIO0
void buildRadio(const Part &p, Builder &b) {
  addSupply(p, b, 1, 12);
  if (p.nets[0] != Part::kOpen && p.nets[1] != Part::kOpen) addDrives(p, b, 1);
}
// VCC GND ...: a module that drives some of its pins
template <int Milliamperes> void buildDriving(const Part &p, Builder &b) {
  addSupply(p, b, 1, Milliamperes);
  if (p.nets[0] != Part::kOpen && p.nets[1] != Part::kOpen) addDrives(p, b, 1);
}
// VCC GND DI DE RE RO A B: weak resistors hold a free bus at rest
void buildRs485(const Part &p, Builder &b) {
  addSupply(p, b, 1, 1);
  if (p.nets[0] == Part::kOpen || p.nets[1] == Part::kOpen) return;
  addDrives(p, b, 1);
  if (p.nets[6] != Part::kOpen) b.resistor(6, 0, 47e3);
  if (p.nets[7] != Part::kOpen) b.resistor(7, 1, 47e3);
}
void buildMcp3008(const Part &p, Builder &b) {
  addSupply(p, b, 15, 0.4, 8);
  if (p.nets[15] == Part::kOpen) return;
  for (std::uint32_t pin = 0; pin < 8; ++pin)
    if (p.nets[pin] != Part::kOpen) b.resistor(pin, 15, 10e6);
  if (p.nets[9] != Part::kOpen) b.resistor(9, 15, 33e3);
  if (p.nets[10] != Part::kOpen) b.resistor(10, 15, 5);
  if (p.nets[8] != Part::kOpen) addDrives(p, b, 15, 8);
}
void buildMax6675(const Part &p, Builder &b) {
  addSupply(p, b, 0, 1, 1);
  if (p.nets[0] != Part::kOpen && p.nets[1] != Part::kOpen) addDrives(p, b, 0, 1);
}

// VCC, GND, DT, SCK, E+, E-, A+, A-, B+, B-. E+ and E- supply the load cell.
void buildHx711(const Part &p, Builder &b) {
  addSupply(p, b, 1, 1.5);
  if (p.nets[0] != Part::kOpen && p.nets[4] != Part::kOpen) b.resistor(0, 4, 10);
  if (p.nets[1] == Part::kOpen) return;
  if (p.nets[5] != Part::kOpen) b.resistor(5, 1, 0.01);
  for (std::uint32_t pin = 6; pin < 10; ++pin)
    if (p.nets[pin] != Part::kOpen) b.resistor(pin, 1, 1e9);
  addDrives(p, b, 1);
}
// CLK, DT, SW, + and GND. The module holds CLK and DT at +, but not SW.
void buildEncoder(const Part &p, Builder &b) {
  for (const std::uint32_t pin : {0u, 1u})
    if (p.nets[pin] != Part::kOpen && p.nets[3] != Part::kOpen) b.resistor(pin, 3, kPullOhms);
  if (p.nets[4] != Part::kOpen) addDrives(p, b, 4);
}
void buildFlow(const Part &p, Builder &b) {
  addSupply(p, b, 2, 5);
  if (p.nets[0] != Part::kOpen && p.nets[2] != Part::kOpen) addDrives(p, b, 2);
}
// A contact between two wires.
void buildMovedContact(const Part &p, Builder &b) {
  if (p.nets[1] != Part::kOpen) addDrives(p, b, 1);
}

// VSS, VDD, V0, RS, RW, E, D0 to D7, A and K. The light has a resistor of its own.
void buildWiredLcd(const Part &p, Builder &b) {
  addSupply(p, b, 0, 1, 1);
  if (p.nets[14] == Part::kOpen || p.nets[15] == Part::kOpen) return;
  const std::uint32_t light = b.innerNode();
  b.resistor(14, light, 100);
  addDiode(b, light, 15, 2.9, 2, 5);
}
double wiredLoad(const Part &, const PartResult &r) {
  double most = r.voltages[0] && r.voltages[1] ? std::abs(*r.voltages[1] - *r.voltages[0]) / kMostSupply : 0;
  if (!r.currents.empty()) most = std::max(most, std::abs(r.currents[14]) / 0.04);
  return most;
}
// The display itself, its light, and RST held HIGH.
template <int Milliohms> void buildColourful(const Part &p, Builder &b) {
  addSupply(p, b, 1, 8);
  if (p.nets[0] != Part::kOpen && p.nets[3] != Part::kOpen) b.resistor(3, 0, kPullOhms);
  if (p.nets[7] != Part::kOpen && p.nets[1] != Part::kOpen) b.resistor(7, 1, Milliohms / 1000.0);
}
// CLK, DIO, VCC and GND. The module holds both wires at VCC.
void buildDigits(const Part &p, Builder &b) {
  addSupply(p, b, 3, 30, 2);
  if (p.nets[2] == Part::kOpen || p.nets[3] == Part::kOpen) return;
  for (const std::uint32_t pin : {0u, 1u})
    if (p.nets[pin] != Part::kOpen) b.resistor(pin, 2, kPullOhms);
  addDrives(p, b, 3, 2);
}
double digitsLoad(const Part &, const PartResult &r) { return r.voltages[2] && r.voltages[3] ? std::abs(*r.voltages[2] - *r.voltages[3]) / kMostSupply : 0; }
template <int Milliamperes> void buildShifted(const Part &p, Builder &b) { addSupply(p, b, 1, Milliamperes); }
// 5V, GND, DIN and DOUT. What it takes depends on its colours; with less voltage it gets less.
template <int Count> void buildStrip(const Part &p, Builder &b) {
  if (p.nets[2] != Part::kOpen && p.nets[1] != Part::kOpen) b.resistor(2, 1, 1e6);
  if (p.nets[0] == Part::kOpen || p.nets[1] == Part::kOpen) return;
  const double amperes = !p.drives.empty() && p.drives[0].kind == Drive::Kind::Current ? p.drives[0].amperes : 0.001 * Count;
  b.resistor(0, 1, 5 / amperes);
  if (p.nets[3] != Part::kOpen) addDrives(p, b, 1);
}
// Four rows and four columns, with a contact between each two.
void buildKeys(const Part &p, Builder &b) {
  const auto keys = static_cast<unsigned>(p.setting);
  for (std::uint32_t key = 0; key < 16; ++key)
    if ((keys >> key & 1) != 0 && p.nets[key / 4] != Part::kOpen && p.nets[4 + key % 4] != Part::kOpen) b.resistor(key / 4, 4 + key % 4, 50);
}

// Too much voltage destroys it.
template <std::uint32_t Ground> double voltageLoad(const Part &, const PartResult &r) {
  if (!r.voltages[0] || !r.voltages[Ground]) return 0;
  return std::abs(*r.voltages[0] - *r.voltages[Ground]) / kMostSupply;
}
double flowLoad(const Part &, const PartResult &r) { return r.voltages[0] && r.voltages[2] ? std::abs(*r.voltages[0] - *r.voltages[2]) / 24 : 0; }
double inputLoad(const Part &p, const PartResult &r) {
  double most = voltageLoad<1>(p, r);
  if (most == 0) return 0;
  const double highest = *r.voltages[0] - *r.voltages[1] + 0.3;
  for (std::uint32_t pin = 4; pin < 8; ++pin)
    if (r.voltages[pin]) most = std::max({most, (*r.voltages[pin] - *r.voltages[1]) / highest, (*r.voltages[1] - *r.voltages[pin]) / 0.3});
  return most;
}
double channelLoad(const Part &, const PartResult &r) {
  if (!r.voltages[8] || !r.voltages[15]) return 0;
  const double supply = *r.voltages[8] - *r.voltages[15];
  double most = std::abs(supply) / kMostSupply;
  for (std::uint32_t pin = 0; pin < 10; ++pin)
    if (r.voltages[pin] && pin != 8) most = std::max({most, (*r.voltages[pin] - *r.voltages[15]) / (supply + 0.6), (*r.voltages[15] - *r.voltages[pin]) / 0.6});
  return most;
}
double flashLoad(const Part &, const PartResult &r) { return r.voltages[0] && r.voltages[1] ? std::abs(*r.voltages[0] - *r.voltages[1]) / 4.6 : 0; }
double probeLoad(const Part &, const PartResult &r) { return r.voltages[0] && r.voltages[1] ? std::abs(*r.voltages[1] - *r.voltages[0]) / kMostSupply : 0; }
double shuntLoad(const Part &p, const PartResult &r) { return std::max(voltageLoad<1>(p, r), r.currents.empty() ? 0 : std::abs(r.currents[4]) / 3.2); }

constexpr PartType kTypes[] = {
    {.id = "dht11", .pins = 3, .build = buildWire<500, true>, .setting = Setting::Slider, .load = voltageLoad<2>, .measures = kOnWire, .quantity = kRoom, .more = kMoreRoomHumidity, .needsSupply = true},
    {.id = "dht22", .pins = 3, .build = buildWire<500, true>, .setting = Setting::Slider, .load = voltageLoad<2>, .measures = kOnWire, .quantity = kWarmth, .more = kMoreHumidity, .needsSupply = true},
    {.id = "ds18b20", .pins = 3, .build = buildWire<1000, false>, .setting = Setting::Slider, .load = voltageLoad<2>, .measures = kOnWire, .quantity = kProbe, .needsSupply = true},
    {.id = "hcsr04", .pins = 4, .build = buildUltrasonic, .setting = Setting::Slider, .load = voltageLoad<3>, .measures = kSound, .quantity = kDistance, .needsSupply = true},
    {.id = "bme280", .pins = 4, .parameters = kBoschAddress, .build = buildModule<500, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kWarmth, .more = kMoreWeather, .needsSupply = true},
    {.id = "bmp280", .pins = 4, .parameters = kBoschAddress, .build = buildModule<500, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kWarmth, .more = kMorePressure, .needsSupply = true},
    {.id = "sht31", .pins = 4, .parameters = kShtAddress, .build = buildModule<600, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kWarmth, .more = kMoreHumidity, .needsSupply = true},
    {.id = "aht20", .pins = 4, .build = buildModule<500, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kWarmth, .more = kMoreHumidity, .needsSupply = true},
    {.id = "bh1750", .pins = 4, .parameters = kLightAddress, .build = buildModule<200, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kLight, .needsSupply = true},
    {.id = "mpu6050", .pins = 4, .parameters = kMotionAddress, .build = buildModule<3900, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kRoll, .more = kMoreMotion, .needsSupply = true},
    {.id = "ads1115", .pins = 8, .parameters = kAdcAddress, .build = buildAds1115, .load = inputLoad, .measures = kInputs, .needsSupply = true},
    {.id = "max17048", .pins = 4, .build = buildModule<30, false>, .needsSupply = true},
    {.id = "ina219", .pins = 6, .parameters = kMeterAddress, .build = buildIna219, .load = shuntLoad, .measures = kShunt, .needsSupply = true},
    {.id = "ina226", .pins = 7, .parameters = kFineAddress, .build = buildIna226, .load = shuntLoad, .measures = kFineShunt, .needsSupply = true},
    {.id = "bme680", .pins = 4, .parameters = kGasAddress, .build = buildModule<12000, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kWarmth, .more = kMoreAir, .needsSupply = true},
    {.id = "sgp30", .pins = 4, .build = buildModule<48000, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kMayBeCarbon, .more = kMoreVapour, .needsSupply = true},
    {.id = "ccs811", .pins = 5, .parameters = kVapourAddress, .build = buildFivePins<26000>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kMayBeCarbon, .more = kMoreVapour, .needsSupply = true},
    {.id = "scd41", .pins = 4, .build = buildModule<15000, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kCarbon, .more = kMoreClimate, .needsSupply = true},
    {.id = "mhz19", .pins = 5, .build = buildSerial<20>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnPort, .quantity = kCarbon, .more = kMoreWarmth, .needsSupply = true},
    {.id = "pms5003", .pins = 6, .build = buildSerial<80>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kDustPort, .quantity = kDust, .needsSupply = true},
    {.id = "veml7700", .pins = 4, .build = buildModule<200, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kBrightness, .needsSupply = true},
    {.id = "tsl2561", .pins = 4, .parameters = kDiodeAddress, .build = buildModule<240, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kLight, .needsSupply = true},
    {.id = "tcs34725", .pins = 4, .build = buildModule<20000, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kRed, .more = kMoreColours, .needsSupply = true},
    {.id = "apds9960", .pins = 4, .build = buildModule<800, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kHand, .more = kMoreHand, .needsSupply = true},
    {.id = "mcp3008", .pins = 16, .build = buildMcp3008, .load = channelLoad, .measures = kChannels, .needsSupply = true},
    {.id = "max6675", .pins = 5, .build = buildMax6675, .setting = Setting::Slider, .load = probeLoad, .measures = kThermocouple, .quantity = kFurnace, .needsSupply = true},
    {.id = "mcp4725", .pins = 5, .parameters = kOutputAddress, .build = buildMcp4725, .load = voltageLoad<1>, .measures = kOutput, .needsSupply = true},
    {.id = "pcf8574", .pins = 13, .parameters = kPinsAddress, .build = buildExpander<100>, .load = voltageLoad<1>, .measures = kOnBus, .needsSupply = true},
    {.id = "mcp23017", .pins = 23, .parameters = kPinsAddress, .build = buildExpander<1000>, .load = voltageLoad<1>, .measures = kOnBus, .needsSupply = true},
    {.id = "pca9685", .pins = 21, .parameters = kFineAddress, .build = buildSixteen, .load = voltageLoad<1>, .measures = kOnBus, .needsSupply = true},
    {.id = "tca9548a", .pins = 21, .parameters = kSwitchAddress, .build = buildExpander<50>, .load = voltageLoad<1>, .measures = kOnBus, .needsSupply = true},
    {.id = "mpr121", .pins = 5, .parameters = kTouchAddress, .build = buildFivePins<100>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kKey, .needsSupply = true},
    {.id = "vl53l0x", .pins = 5, .build = buildFivePins<19000>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kLaser, .needsSupply = true},
    {.id = "adxl345", .pins = 4, .parameters = kTiltAddress, .build = buildModule<140, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kRoll, .more = kMoreTilt, .needsSupply = true},
    {.id = "bno055", .pins = 4, .parameters = kPositionAddress, .build = buildModule<12000, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kNamedHeading, .more = kMorePosition, .needsSupply = true},
    {.id = "hmc5883l", .pins = 4, .build = buildModule<100, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kHeading, .needsSupply = true},
    {.id = "hx711", .pins = 10, .build = buildHx711, .load = voltageLoad<1>, .measures = kAmplifier, .needsSupply = true},
    {.id = "encoder", .pins = 5, .build = buildEncoder, .setting = Setting::Slider, .measures = kKnob, .quantity = kPosition, .more = kMorePressed, .needsSupply = true},
    {.id = "flowsensor", .pins = 3, .build = buildFlow, .setting = Setting::Slider, .load = flowLoad, .measures = kOnWire, .quantity = kFlow, .needsSupply = true},
    {.id = "anemometer", .pins = 2, .build = buildMovedContact, .setting = Setting::Slider, .quantity = kWind, .needsSupply = true},
    {.id = "raingauge", .pins = 2, .build = buildMovedContact, .setting = Setting::Slider, .quantity = kRainfall, .needsSupply = true},
    {.id = "ds1307", .pins = 5, .parameters = kDate, .build = buildClock<1500, false>, .load = voltageLoad<1>, .measures = kClock, .needsSupply = true},
    {.id = "ds3231", .pins = 5, .parameters = kDate, .build = buildClock<200, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kClock, .quantity = kRoom, .needsSupply = true},
    {.id = "at24c32", .pins = 4, .parameters = kPageAddress, .build = buildModule<400, true>, .load = voltageLoad<1>, .measures = kOnBus, .needsSupply = true},
    {.id = "sdcard", .pins = 6, .build = buildCard, .load = voltageLoad<1>, .measures = kCard, .needsSupply = true},
    {.id = "w25q80", .pins = 6, .build = buildFlash, .load = flashLoad, .measures = kFlash, .needsSupply = true},
    {.id = "sx1276", .pins = 8, .build = buildRadio, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kRadio, .quantity = kAway, .needsSupply = true},
    {.id = "sx1262", .pins = 9, .build = buildRadio, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kRadio1262, .quantity = kAway, .needsSupply = true},
    {.id = "mfrc522", .pins = 7, .build = buildDriving<20>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kReader, .quantity = kRfidCard, .needsSupply = true},
    {.id = "neo6m", .pins = 4, .parameters = kPlaceNow, .build = buildDriving<45>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kPositioned, .quantity = kSatellites, .needsSupply = true},
    {.id = "irreceiver", .pins = 3, .build = buildDriving<1>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kRemote, .quantity = kKey, .needsSupply = true},
    {.id = "max485", .pins = 8, .build = buildRs485, .load = voltageLoad<1>, .measures = kTransceiver, .needsSupply = true},
    {.id = "modbussensor", .pins = 4, .parameters = kModbusAddress, .build = buildDriving<10>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kFieldSensor, .quantity = kWarmth, .more = kMoreHumidity, .needsSupply = true},
    {.id = "mcp2515", .pins = 9, .build = buildDriving<10>, .load = voltageLoad<1>, .measures = kCan, .needsSupply = true},
    {.id = "w5500", .pins = 6, .build = buildDriving<130>, .load = voltageLoad<1>, .measures = kCable, .needsSupply = true},
    {.id = "sn65hvd230", .pins = 6, .build = buildSerial<10>, .load = voltageLoad<1>, .measures = kBusDriver, .needsSupply = true},
    {.id = "ssd1306", .pins = 4, .parameters = kOledAddress, .build = buildModule<10000, true>, .load = voltageLoad<1>, .measures = kOnBus, .needsSupply = true},
    {.id = "sh1106", .pins = 4, .parameters = kOledAddress, .build = buildModule<10000, true>, .load = voltageLoad<1>, .measures = kOnBus, .needsSupply = true},
    {.id = "st7735", .pins = 8, .build = buildColourful<165000>, .load = voltageLoad<1>, .measures = kColourful, .needsSupply = true},
    {.id = "st7789", .pins = 8, .build = buildColourful<10000000>, .load = voltageLoad<1>, .measures = kColourful, .needsSupply = true},
    {.id = "ili9341", .pins = 8, .build = buildColourful<55000>, .load = voltageLoad<1>, .measures = kColourful, .needsSupply = true},
    {.id = "lcd1602", .pins = 4, .parameters = kLcdAddress, .build = buildModule<17000, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kContrast, .needsSupply = true},
    {.id = "lcd2004", .pins = 4, .parameters = kLcdAddress, .build = buildModule<25000, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kContrast, .needsSupply = true},
    {.id = "lcd1602p", .pins = 16, .build = buildWiredLcd, .load = wiredLoad, .measures = kParallel, .needsSupply = true},
    {.id = "lcd2004p", .pins = 16, .build = buildWiredLcd, .load = wiredLoad, .measures = kParallel, .needsSupply = true},
    {.id = "tm1637", .pins = 4, .build = buildDigits, .load = digitsLoad, .measures = kDigits, .needsSupply = true},
    {.id = "max7219", .pins = 5, .build = buildShifted<60>, .load = voltageLoad<1>, .measures = kShifted, .needsSupply = true},
    {.id = "max7219x4", .pins = 5, .build = buildShifted<200>, .load = voltageLoad<1>, .measures = kShifted, .needsSupply = true},
    {.id = "max7219digits", .pins = 5, .build = buildShifted<60>, .load = voltageLoad<1>, .measures = kShifted, .needsSupply = true},
    {.id = "ws2812strip", .pins = 4, .build = buildStrip<8>, .load = voltageLoad<1>, .measures = kStrip, .needsSupply = true},
    {.id = "ws2812ring", .pins = 4, .build = buildStrip<16>, .load = voltageLoad<1>, .measures = kStrip, .needsSupply = true},
    {.id = "keypad", .pins = 8, .build = buildKeys, .setting = Setting::Keys, .needsSupply = true},
};

} // namespace

std::span<const PartType> deviceTypes() { return kTypes; }

} // namespace analog
