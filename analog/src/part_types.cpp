// SPDX-License-Identifier: GPL-3.0-or-later
#include "analog/part_type.h"

#include <algorithm>

namespace analog {
namespace {

constexpr double kMaxVolts = 1e5, kMaxAmperes = 1e4;

constexpr double kMinHertz = 1e-3, kMaxHertz = 1e9;

constexpr Parameter kResistance[] = {{"Resistance", "Ω", 1e3, 1e-3, 1e9, true}};
constexpr Parameter kBattery[] = {{"Voltage", "V", 9, 0, kMaxVolts, true}, {"Internal resistance", "Ω", 0, 0, 1e6}};
constexpr Parameter kVoltage[] = {{"Voltage", "V", 5, -kMaxVolts, kMaxVolts, true}};
constexpr Parameter kCurrent[] = {{"Current", "A", 1e-3, -kMaxAmperes, kMaxAmperes, true}};
constexpr Parameter kCapacitance[] = {{"Capacitance", "F", 1e-6, 1e-12, 10, true}};
constexpr Parameter kInductance[] = {{"Inductance", "H", 10e-3, 1e-9, 1e3, true}};
constexpr Parameter kSine[] = {{"Amplitude", "V", 5, 0, kMaxVolts, true}, {"Frequency", "Hz", 1e3, kMinHertz, kMaxHertz, true}, {"Offset", "V", 0, -kMaxVolts, kMaxVolts}};
constexpr Parameter kSquare[] = {{"High", "V", 5, -kMaxVolts, kMaxVolts, true}, {"Low", "V", 0, -kMaxVolts, kMaxVolts}, {"Frequency", "Hz", 1e3, kMinHertz, kMaxHertz, true}};

void buildResistor(const Part &p, Builder &b) { b.resistor(0, 1, p.values[0]); }
// Pin 2 is the wiper; at setting 0 it stands at pin 0.
void buildPotentiometer(const Part &p, Builder &b) {
  const double setting = std::clamp(p.setting, 0.0, 1.0);
  b.resistor(0, 2, p.values[0] * setting);
  b.resistor(2, 1, p.values[0] * (1 - setting));
}
void buildBattery(const Part &p, Builder &b) {
  if (p.values[1] == 0) return b.voltage(0, 1, p.values[0]);
  const std::uint32_t inner = b.innerNode();
  b.voltage(inner, 1, p.values[0]);
  b.resistor(0, inner, p.values[1]);
}
void buildVoltage(const Part &p, Builder &b) { b.voltage(0, 1, p.values[0]); }
void buildCapacitor(const Part &p, Builder &b) { b.capacitor(0, 1, p.values[0]); }
void buildInductor(const Part &p, Builder &b) { b.inductor(0, 1, p.values[0]); }
void buildSine(const Part &p, Builder &b) { b.voltage(0, 1, Wave{Wave::Shape::Sine, p.values[2], p.values[0], p.values[1]}); }
void buildSquare(const Part &p, Builder &b) {
  b.voltage(0, 1, Wave{Wave::Shape::Square, (p.values[0] + p.values[1]) / 2, (p.values[0] - p.values[1]) / 2, p.values[2]});
}
// Like a battery, it drives the current out of pin 0.
void buildCurrent(const Part &p, Builder &b) { b.current(1, 0, p.values[0]); }
void buildContact(const Part &p, Builder &b) {
  if (p.setting != 0) b.join(0, 1);
}
void buildGround(const Part &, Builder &b) { b.ground(0); }
void buildVoltmeter(const Part &, Builder &) {} // ideal: takes no current
void buildAmmeter(const Part &, Builder &b) { b.voltage(0, 1, 0); }

std::optional<double> voltage(const PartResult &r) { return r.voltage(); }
std::optional<double> current(const PartResult &r) { return r.currents.empty() ? std::nullopt : std::optional(r.currents[0]); }

constexpr PartType kTypes[] = {
    {"ground", 1, {}, buildGround},
    {"resistor", 2, kResistance, buildResistor},
    {"potentiometer", 3, kResistance, buildPotentiometer, Setting::Slider},
    {"capacitor", 2, kCapacitance, buildCapacitor},
    {"inductor", 2, kInductance, buildInductor},
    {"contact", 2, {}, buildContact, Setting::Switch},
    {"battery", 2, kBattery, buildBattery},
    {"vsource", 2, kVoltage, buildVoltage},
    {"isource", 2, kCurrent, buildCurrent},
    {"sine", 2, kSine, buildSine},
    {"square", 2, kSquare, buildSquare},
    {"voltmeter", 2, {}, buildVoltmeter, Setting::None, voltage, "V"},
    {"ammeter", 2, {}, buildAmmeter, Setting::None, current, "A"},
};

} // namespace

std::optional<double> PartResult::voltage() const {
  if (voltages.size() < 2 || !voltages[0] || !voltages[1]) return std::nullopt;
  return *voltages[0] - *voltages[1];
}

std::optional<double> PartResult::power() const {
  if (currents.empty()) return std::nullopt;
  double sum = 0;
  for (std::size_t i = 0; i < currents.size(); ++i) {
    if (!voltages[i]) return std::nullopt;
    sum += *voltages[i] * currents[i];
  }
  return sum;
}

std::span<const PartType> partTypes() { return kTypes; }

const PartType *findPartType(std::string_view id) {
  const auto it = std::find_if(std::begin(kTypes), std::end(kTypes), [id](const PartType &t) { return t.id == id; });
  return it == std::end(kTypes) ? nullptr : it;
}

} // namespace analog
