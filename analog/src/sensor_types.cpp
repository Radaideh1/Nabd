// SPDX-License-Identifier: GPL-3.0-or-later
// Sensors that give a resistance, a current or a voltage. What they feel is
// chosen with a slider. The curves are typical ones for teaching.
#include "blocks.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace analog {
namespace {

constexpr double kKelvin = 273.15;

constexpr Quantity kLight{"Light", "lx", 1, 1e4, true, 50};
constexpr Quantity kWarmth{"Temperature", "°C", 0, 100, false, 25};
constexpr Quantity kColdAndWarm{"Temperature", "°C", -40, 60, false, 65};
constexpr Quantity kMoisture{"Moisture", "%", 0, 100};
constexpr Quantity kLevel{"Water level", "%", 0, 100};
constexpr Quantity kRain{"Water on the plate", "%", 0, 100, false, 0};
constexpr Quantity kGas{"Gas", "ppm", 10, 1e4, true, 35};
constexpr Quantity kForce{"Force", "N", 0.1, 100, true, 35};
constexpr Quantity kBend{"Bend", "°", 0, 90, false, 0};
constexpr Quantity kLoudness{"Loudness", "dB", 40, 120};

constexpr Quantity kWeight{"Weight", "g", 0, 5000, false, 0};
constexpr Quantity kNear{"Distance", "cm", 2, 100, true, 60};

constexpr Parameter kDark[] = {{"Resistance at 10 lx", "Ω", 10e3, 1, 1e8, true}, {"Steepness", "", 0.7, 0.1, 2, false, "Ten times the light divides the resistance by 10 to the power of the steepness."}};
constexpr Parameter kPhoto[] = {{"Current at 1000 lx", "A", 75e-6, 1e-9, 0.1}};
constexpr Parameter kPhotoTransistor[] = {{"Current at 1000 lx", "A", 2e-3, 1e-6, 0.1}};
constexpr Parameter kNtc[] = {{"Resistance at 25 °C", "Ω", 10e3, 1, 1e8, true}, {"B", "K", 3950, 1000, 1e4}};
constexpr Parameter kPtc[] = {{"Resistance at 25 °C", "Ω", 100, 1, 1e6, true}, {"Switching temperature", "°C", 60, 0, 100, false, "Above it the resistance grows ten times for every 10 °C."}};
constexpr Parameter kForceOhms[] = {{"Resistance at 1 N", "Ω", 10e3, 1, 1e8}};
constexpr Parameter kBendOhms[] = {{"Resistance when straight", "Ω", 25e3, 1, 1e8}, {"Resistance at 90°", "Ω", 100e3, 1, 1e8}};
constexpr Parameter kTone[] = {{"Frequency of the tone", "Hz", 1000, 1, 1e5}};
constexpr Parameter kThrough[] = {{"Range: 0 to 2 for 5 A, 20 A, 30 A", "", 0, 0, 2, false, "The output changes by 185, 100 or 66 mV for each ampere."}};
constexpr Parameter kCell[] = {{"Rated load", "kg", 5, 0.1, 1000, true}, {"Output for each volt, at the rated load", "V", 1e-3, 1e-4, 1e-2, false, "Of a real load cell the maker tells it. An HX711 makes a number out of this small voltage."}};
constexpr Measure kBridge[] = {{"Supply", 0, 1}, {"Output", 2, 3}, {"Current", 0}};
constexpr Measure kFelt[] = {{"Supply", 0, 2}, {"Out", 1, 2}, {"Through", 3}};
constexpr Measure kSupplied[] = {{"Supply", 0, 2}, {"Out", 1, 2}, {"Current", 0}};

void buildPhotoResistor(const Part &p, Builder &b) { b.resistor(0, 1, p.values[0] * std::pow(chosen(p) / 10, -p.values[1])); }

constexpr double kDarkOhms = 1e9;
// Pin 0 is the anode. The light drives a current out of it, and makes a solar cell.
void buildPhotoDiode(const Part &p, Builder &b) {
  addDiode(b, 0, 1, 0.7, 1, 1);
  b.resistor(0, 1, kDarkOhms);
  b.current(1, 0, p.values[0] * chosen(p) / 1000);
}
// Pin 0 is the collector. The light does what a base current does.
void buildPhotoTransistor(const Part &p, Builder &b) {
  constexpr double kGain = 100;
  const std::uint32_t base = b.innerNode();
  addBipolar(b, base, 0, 1, kGain, false);
  b.resistor(0, 1, kDarkOhms);
  b.current(0, base, p.values[0] * chosen(p) / 1000 / (kGain + 1));
}

// ACS712: VCC, OUT, GND, and a thick wire from IP+ to IP-. The chip feels the
// magnetic field around it. Without a current OUT stands at half the supply.
void buildAmmeter(const Part &p, Builder &b) {
  constexpr double kWireOhms = 1.2e-3, kHalfOhms = 400;
  constexpr double kVoltsPerAmpere[] = {0.185, 0.1, 0.066};
  if (p.nets[3] != Part::kOpen && p.nets[4] != Part::kOpen) b.resistor(3, 4, kWireOhms);
  b.resistor(0, 1, kHalfOhms);
  b.resistor(1, 2, kHalfOhms);
  const auto range = static_cast<std::size_t>(std::clamp(std::round(p.values[0]), 0.0, 2.0));
  if (p.nets[3] != Part::kOpen && p.nets[4] != Part::kOpen) b.transfer(3, 4, 2, 1, kVoltsPerAmpere[range] / kWireOhms / (kHalfOhms / 2));
  addDiode(b, 1, 0, 0.3, 1, 1); // it stays between both supply wires
  addDiode(b, 2, 1, 0.3, 1, 1);
}
double ammeterLoad(const Part &, const PartResult &r) {
  const double volts = r.voltages[0] && r.voltages[2] ? std::abs(*r.voltages[0] - *r.voltages[2]) : 0;
  return std::max(volts / 8, r.currents.size() > 3 ? std::abs(r.currents[3]) / 100 : 0);
}

void buildNtc(const Part &p, Builder &b) { b.resistor(0, 1, p.values[0] * std::exp(p.values[1] * (1 / (chosen(p) + kKelvin) - 1 / (25 + kKelvin)))); }
void buildPtc(const Part &p, Builder &b) { b.resistor(0, 1, p.values[0] * std::pow(10, std::clamp((chosen(p) - p.values[1]) / 10, 0.0, 5.0))); }

// The other sensors have a supply at pin 0, the output at 1 and ground at 2.
void addOutput(Builder &b, double volts, double dropout, double supplyOhms) {
  b.resistor(0, 2, supplyOhms);
  addRegulator(b, 0, 2, 1, volts, dropout);
  b.resistor(1, 2, 1e6);
}
void buildLm35(const Part &p, Builder &b) { addOutput(b, 0.01 * chosen(p), 1.5, 1e5); }
void buildTmp36(const Part &p, Builder &b) { addOutput(b, 0.5 + 0.01 * chosen(p), 0.5, 1e5); }
void buildMoisture(const Part &p, Builder &b) { addOutput(b, 3 - 1.8 * p.setting, 0.2, 1e3); } // capacitive: less when wet
void buildLevel(const Part &p, Builder &b) { addOutput(b, 3 * p.setting, 0.2, 1e3); }
// The plate is one half of a divider: 1 MΩ when dry, 1 kΩ when wet.
void buildRain(const Part &p, Builder &b) {
  b.resistor(0, 1, 10e3);
  b.resistor(1, 2, 1e6 * std::pow(1e-3, p.setting));
}
// A heater, and a layer that conducts better the more gas there is.
void buildGas(const Part &p, Builder &b) {
  b.resistor(0, 2, 33);
  b.resistor(0, 1, 5e3 * std::pow(chosen(p) / 1000, -0.47));
  b.resistor(1, 2, 5e3);
}

void buildForce(const Part &p, Builder &b) { b.resistor(0, 1, p.values[0] * std::pow(chosen(p), -0.9)); }
void buildBend(const Part &p, Builder &b) { b.resistor(0, 1, p.values[0] + (p.values[1] - p.values[0]) * p.setting); }

// An electret capsule: a field-effect transistor that draws 0.3 mA and more or
// less with the sound. 8 mV at 94 dB, with 2.2 kΩ in line.
void buildMicrophone(const Part &p, Builder &b) {
  constexpr double kThreshold = 1, kAbove = 0.2, kStrength = 0.015;
  constexpr double kGain = kStrength * kAbove * 2200;
  const std::uint32_t gate = b.innerNode();
  const double volts = 0.008 * std::sqrt(2.0) / kGain * std::pow(10, (chosen(p) - 94) / 20);
  b.voltage(gate, 1, Wave{Wave::Shape::Sine, kThreshold + kAbove, volts, p.values[0]});
  b.channel(gate, 0, 1, {kThreshold, kStrength, 0.002});
  addDiode(b, 1, 0, 0.7, 1, 1);
}

void buildContactSensor(const Part &p, Builder &b) {
  if (p.setting != 0) b.join(0, 1);
}
// The output is open or at ground, as with an open collector.
void buildHall(const Part &p, Builder &b) {
  b.resistor(0, 2, 2e3);
  const std::uint32_t gate = b.innerNode();
  p.setting != 0 ? b.join(gate, 0) : b.join(gate, 2);
  b.channel(gate, 1, 2, {2.5, 0.05, 0.002});
  addDiode(b, 2, 1, 0.7, 1, 1);
}
void buildTouch(const Part &p, Builder &b) {
  b.resistor(0, 2, 1e6);
  b.resistor(p.setting != 0 ? 0 : 2, 1, 200);
}
// Four strips on a bar of metal, E+, E-, A+ and A-. Where the weight bends the bar, two
// of them get longer and two shorter, so that the bridge is no longer in balance.
// Also without a load it never is quite.
void buildCell(const Part &p, Builder &b) {
  constexpr double kOhms = 1000, kEmpty = 1e-4;
  const double bend = p.values[1] * chosen(p) / 1000 / p.values[0] + kEmpty;
  b.resistor(0, 2, kOhms * (1 - bend)), b.resistor(2, 1, kOhms * (1 + bend));
  b.resistor(0, 3, kOhms * (1 + bend)), b.resistor(3, 1, kOhms * (1 - bend));
}
// GP2Y0A21: the farther away, the lower the voltage. Closer than 6 cm its light misses
// the sensor more and more, and the voltage falls again.
void buildSharp(const Part &p, Builder &b) {
  constexpr double kBest = 6, kMost = 3.1, kStart = 10;
  const auto curve = [](double cm) { return std::pow(27.86 / cm, 1 / 1.15); };
  const double cm = chosen(p), atStart = curve(kStart);
  addOutput(b, cm >= kStart ? curve(cm) : cm >= kBest ? atStart + (kMost - atStart) * (kStart - cm) / (kStart - kBest) : kMost * cm / kBest, 1.2, 165);
}
void buildMotion(const Part &p, Builder &b) { addOutput(b, p.setting != 0 ? 3.3 : 0, 0.5, 1e5); }

const PartType kTypes[] = {
    {.id = "photoresistor", .parameters = kDark, .build = buildPhotoResistor, .setting = Setting::Slider, .quantity = kLight},
    {.id = "photodiode", .parameters = kPhoto, .build = buildPhotoDiode, .setting = Setting::Slider, .quantity = kLight, .needsSupply = true},
    {.id = "phototransistor", .parameters = kPhotoTransistor, .build = buildPhotoTransistor, .setting = Setting::Slider, .quantity = kLight, .needsSupply = true},
    {.id = "ntc", .parameters = kNtc, .build = buildNtc, .setting = Setting::Slider, .quantity = kWarmth},
    {.id = "ptc", .parameters = kPtc, .build = buildPtc, .setting = Setting::Slider, .quantity = kWarmth},
    {.id = "lm35", .pins = 3, .build = buildLm35, .setting = Setting::Slider, .load = mostCurrent<10>, .measures = kSupplied, .quantity = kWarmth, .needsSupply = true},
    {.id = "sharpir", .pins = 3, .build = buildSharp, .setting = Setting::Slider, .load = mostCurrent<60>, .measures = kSupplied, .quantity = kNear, .needsSupply = true},
    {.id = "loadcell", .pins = 4, .parameters = kCell, .build = buildCell, .setting = Setting::Slider, .load = mostCurrent<20>, .measures = kBridge, .quantity = kWeight},
    {.id = "acs712", .pins = 5, .parameters = kThrough, .build = buildAmmeter, .load = ammeterLoad, .measures = kFelt, .needsSupply = true},
    {.id = "tmp36", .pins = 3, .build = buildTmp36, .setting = Setting::Slider, .load = mostCurrent<10>, .measures = kSupplied, .quantity = kColdAndWarm, .needsSupply = true},
    {.id = "moisture", .pins = 3, .build = buildMoisture, .setting = Setting::Slider, .load = mostCurrent<20>, .measures = kSupplied, .quantity = kMoisture, .needsSupply = true},
    {.id = "waterlevel", .pins = 3, .build = buildLevel, .setting = Setting::Slider, .load = mostCurrent<20>, .measures = kSupplied, .quantity = kLevel, .needsSupply = true},
    {.id = "rain", .pins = 3, .build = buildRain, .setting = Setting::Slider, .measures = kSupplied, .quantity = kRain},
    {.id = "gas", .pins = 3, .build = buildGas, .setting = Setting::Slider, .measures = kSupplied, .quantity = kGas},
    {.id = "force", .parameters = kForceOhms, .build = buildForce, .setting = Setting::Slider, .quantity = kForce},
    {.id = "flex", .parameters = kBendOhms, .build = buildBend, .setting = Setting::Slider, .quantity = kBend},
    {.id = "microphone", .parameters = kTone, .build = buildMicrophone, .setting = Setting::Slider, .quantity = kLoudness, .needsSupply = true},
    {.id = "reed", .build = buildContactSensor, .setting = Setting::Switch},
    {.id = "tilt", .build = buildContactSensor, .setting = Setting::Switch},
    {.id = "vibration", .build = buildContactSensor, .setting = Setting::Button},
    {.id = "hall", .pins = 3, .build = buildHall, .setting = Setting::Switch, .load = mostCurrent<25>, .measures = kSupplied, .needsSupply = true},
    {.id = "touch", .pins = 3, .build = buildTouch, .setting = Setting::Button, .load = mostCurrent<20>, .measures = kSupplied},
    {.id = "motion", .pins = 3, .build = buildMotion, .setting = Setting::Switch, .load = mostCurrent<20>, .measures = kSupplied, .needsSupply = true},
};

} // namespace

std::span<const PartType> sensorTypes() { return kTypes; }

} // namespace analog
