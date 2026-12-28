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
constexpr Quantity kMoreMotion[] = {{"Pitch", "°", -90, 90, false, 50, true}, {"Turn", "°/s", -250, 250, false, 50, true}};

constexpr Quantity kContrast{"Contrast", "%", 0, 100, false, 50, true};

constexpr const char *kAddressNote = "Two of them on the same wires need different addresses. On the real module a pin or a small bridge chooses it.";
constexpr Parameter kBoschAddress[] = {{"Address: 0 for 0x76, 1 for 0x77", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kShtAddress[] = {{"Address: 0 for 0x44, 1 for 0x45", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kLightAddress[] = {{"Address: 0 for 0x23, 1 for 0x5C", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kMotionAddress[] = {{"Address: 0 for 0x68, 1 for 0x69", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kAdcAddress[] = {{"Address: 0x48 and this number, 0 to 3", "", 0, 0, 3, false, kAddressNote}};
constexpr Parameter kMeterAddress[] = {{"Address: 0 to 3 for 0x40, 0x41, 0x44, 0x45", "", 0, 0, 3, false, kAddressNote}};

constexpr Parameter kOledAddress[] = {{"Address: 0 for 0x3C, 1 for 0x3D", "", 0, 0, 1, false, kAddressNote}};
constexpr Parameter kLcdAddress[] = {{"Address: 0 for 0x27, 1 for 0x3F", "", 0, 0, 1, false, kAddressNote}};

constexpr Measure kOnBus[] = {{"Supply", 0, 1}, {"SCL", 2, 1}, {"SDA", 3, 1}, {"Current", 0}};
constexpr Measure kOnWire[] = {{"Supply", 0, 2}, {"Data", 1, 2}, {"Current", 0}};
constexpr Measure kSound[] = {{"Supply", 0, 3}, {"Trig", 1, 3}, {"Echo", 2, 3}, {"Current", 0}};
constexpr Measure kInputs[] = {{"Supply", 0, 1}, {"A0", 4, 1}, {"A1", 5, 1}, {"A2", 6, 1}, {"A3", 7, 1}};
constexpr Measure kShunt[] = {{"Supply", 0, 1}, {"Bus", 5, 1}, {"Through", 4}};

constexpr double kPullOhms = 10e3, kPinOhms = 50, kMostSupply = 5.5;

// It takes about this current at 3.3 V.
void addSupply(const Part &p, Builder &b, std::uint32_t ground, double milliamperes) {
  if (p.nets[0] != Part::kOpen && p.nets[ground] != Part::kOpen) b.resistor(0, ground, 3300 / milliamperes);
}
// Pins that it drives by itself.
void addDrives(const Part &p, Builder &b, std::uint32_t ground) {
  for (std::uint32_t pin = 0; pin < p.drives.size(); ++pin)
    if (p.drives[pin].kind == Drive::Kind::Volts && p.nets[pin] != Part::kOpen) b.resistor(pin, p.drives[pin].volts > 0 ? 0 : ground, kPinOhms);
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

// Too much voltage destroys it.
template <std::uint32_t Ground> double voltageLoad(const Part &, const PartResult &r) {
  if (!r.voltages[0] || !r.voltages[Ground]) return 0;
  return std::abs(*r.voltages[0] - *r.voltages[Ground]) / kMostSupply;
}
double inputLoad(const Part &p, const PartResult &r) {
  double most = voltageLoad<1>(p, r);
  if (most == 0) return 0;
  const double highest = *r.voltages[0] - *r.voltages[1] + 0.3;
  for (std::uint32_t pin = 4; pin < 8; ++pin)
    if (r.voltages[pin]) most = std::max({most, (*r.voltages[pin] - *r.voltages[1]) / highest, (*r.voltages[1] - *r.voltages[pin]) / 0.3});
  return most;
}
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
    {.id = "ina219", .pins = 6, .parameters = kMeterAddress, .build = buildIna219, .load = shuntLoad, .measures = kShunt, .needsSupply = true},
    {.id = "ssd1306", .pins = 4, .parameters = kOledAddress, .build = buildModule<10000, true>, .load = voltageLoad<1>, .measures = kOnBus, .needsSupply = true},
    {.id = "lcd1602", .pins = 4, .parameters = kLcdAddress, .build = buildModule<17000, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kContrast, .needsSupply = true},
    {.id = "lcd2004", .pins = 4, .parameters = kLcdAddress, .build = buildModule<25000, true>, .setting = Setting::Slider, .load = voltageLoad<1>, .measures = kOnBus, .quantity = kContrast, .needsSupply = true},
};

} // namespace

std::span<const PartType> deviceTypes() { return kTypes; }

} // namespace analog
