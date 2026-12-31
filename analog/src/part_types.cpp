// SPDX-License-Identifier: GPL-3.0-or-later
#include "blocks.h"

#include <algorithm>
#include <cmath>
#include <numbers>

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


constexpr const char *kAt10mA = "The forward voltage is the one at 10 mA.";
constexpr Parameter kSilicon[] = {{"Forward voltage", "V", 0.7, 0.1, 5, false, kAt10mA}};
constexpr Parameter kSchottky[] = {{"Forward voltage", "V", 0.3, 0.1, 5, false, kAt10mA}};
constexpr Parameter kBridge[] = {{"Forward voltage of each diode", "V", 0.7, 0.1, 5, false, kAt10mA}};
constexpr Parameter kLight[] = {{"Forward voltage", "V", 2, 1, 5, false, "The forward voltage decides the color: up to 2 V red, 2.1 V yellow, 2.4 V green, 3 V blue."},
                                {"Highest current", "A", 30e-3, 1e-4, 10}};
constexpr Parameter kZener[] = {{"Zener voltage", "V", 5.1, 1, 500, true, "The Zener voltage is the one at 5 mA."}, {"Highest power", "W", 0.5, 1e-3, 1e3}};
constexpr Parameter kBipolar[] = {{"Current gain", "", 100, 1, 1e5, false, "The collector carries the base current times the gain."}, {"Highest current", "A", 1, 1e-3, 1e3}};
constexpr const char *kSquareLaw = "Beyond the threshold the current is K / 2 × (VGS - threshold)², as long as VDS is large enough.";
constexpr Parameter kNmos[] = {{"Threshold voltage", "V", 2, 0.1, 20}, {"K", "A/V²", 0.1, 1e-6, 1e3, false, kSquareLaw}, {"Highest current", "A", 1, 1e-3, 1e3}};
constexpr Parameter kPmos[] = {{"Threshold voltage", "V", -2, -20, -0.1}, {"K", "A/V²", 0.1, 1e-6, 1e3, false, kSquareLaw}, {"Highest current", "A", 1, 1e-3, 1e3}};
constexpr Parameter kNjfet[] = {{"Pinch-off voltage", "V", -3, -20, -0.1, false, "At this voltage from gate to source no current flows."}, {"IDSS", "A", 10e-3, 1e-6, 10, false, "The current with the gate at the source."}, {"Highest current", "A", 50e-3, 1e-3, 1e3}};
constexpr Parameter kPjfet[] = {{"Pinch-off voltage", "V", 3, 0.1, 20, false, "At this voltage from gate to source no current flows."}, {"IDSS", "A", 10e-3, 1e-6, 10, false, "The current with the gate at the source."}, {"Highest current", "A", 50e-3, 1e-3, 1e3}};
constexpr Parameter kTransformer[] = {{"Primary inductance", "H", 1, 1e-6, 1e3, true},
                                      {"Turns ratio", "", 10, 1e-3, 1e3, true, "Turns of the primary for one of the secondary: 10 makes a tenth of the voltage."},
                                      {"Coupling", "", 0.999, 0.1, 0.9999, false, "The share of the field that passes through both windings."},
                                      {"Primary resistance", "\u03a9", 1, 1e-3, 1e6}, {"Secondary resistance", "\u03a9", 0.1, 1e-3, 1e6}};
constexpr Parameter kDarlington[] = {{"Current gain", "", 1000, 10, 1e6, false, "The collector carries the base current times the gain."}, {"Highest current", "A", 5, 1e-3, 1e3}};
constexpr Parameter kCrystal[] = {{"Frequency", "Hz", 1e6, 1e3, 5e7, true, "The series resonance. The parallel one is a little higher."},
                                  {"Series resistance", "\u03a9", 100, 1, 1e6},
                                  {"Motional capacitance", "F", 20e-15, 1e-16, 1e-12},
                                  {"Parallel capacitance", "F", 5e-12, 1e-13, 1e-10}};
constexpr Parameter kVoltageGain[] = {{"Voltage gain", "", 10, -1e5, 1e5, true}};
constexpr Parameter kTransconductance[] = {{"Transconductance", "S", 1e-3, -100, 100, true, "Amperes out for each volt at the input."}};
constexpr Parameter kTransresistance[] = {{"Transresistance", "\u03a9", 1000, -1e5, 1e5, true, "Volts out for each ampere through the input."}};
constexpr Parameter kCurrentGain[] = {{"Current gain", "", 10, -1e5, 1e5, true}};
constexpr Measure kTransformerMeasures[] = {{"V1", 0, 1}, {"V2", 2, 3}, {"I1", 0}, {"I2", 2}};
constexpr Measure kBipolarMeasures[] = {{"VBE", 0, 2}, {"VCE", 1, 2}, {"IB", 0}, {"IC", 1}};
constexpr Measure kFieldMeasures[] = {{"VGS", 0, 2}, {"VDS", 1, 2}, {"ID", 1}};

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

void buildDiode(const Part &p, Builder &b) { addDiode(b, 0, 1, p.values[0], 1, 0.5); }
void buildSchottky(const Part &p, Builder &b) { addDiode(b, 0, 1, p.values[0], 1, 0.2); }
void buildLight(const Part &p, Builder &b) { addDiode(b, 0, 1, p.values[0], 2, 5); }
void buildZener(const Part &p, Builder &b) {
  b.diode(0, 1, {0.7, 0.01, 1, 0.5});
  b.diode(1, 0, {p.values[0], 5e-3, 2, 1});
}
// Pins 0 and 1 are for the alternating voltage, 2 is plus and 3 is minus.
void buildBridge(const Part &p, Builder &b) {
  for (const std::uint32_t pin : {0u, 1u}) {
    addDiode(b, pin, 2, p.values[0], 1, 0.5);
    addDiode(b, 3, pin, p.values[0], 1, 0.5);
  }
}


// Pin 0 is the base, 1 the collector, 2 the emitter.
template <bool Pnp> void buildBipolar(const Part &p, Builder &b) { addBipolar(b, 0, 1, 2, p.values[0], Pnp); }
// Pin 0 is the gate, 1 the drain, 2 the source. The body is at the source, and
// makes a diode to the drain.
void buildField(const Part &p, Builder &b) {
  b.channel(0, 1, 2, {p.values[0], p.values[1], 0.002});
  b.resistor(0, 2, 1e12); // an open gate has the voltage of the source
  p.values[0] > 0 ? addDiode(b, 2, 1, 0.7, 1, 0.1) : addDiode(b, 1, 2, 0.7, 1, 0.1);
}

// Pin 0 is the gate, 1 the drain, 2 the source. The channel conducts at 0 V and
// closes at the pinch-off voltage: a square law like that of the MOSFET, behind
// a gate whose voltage is shifted. The gate makes a diode to both ends.
template <bool P> void buildJfet(const Part &p, Builder &b) {
  constexpr double kSign = P ? -1 : 1;
  const double pinch = std::abs(p.values[0]), shift = kSign * (pinch + 1);
  const std::uint32_t gate = b.innerNode();
  b.voltage(gate, 0, shift);
  b.channel(gate, 1, 2, {kSign, 2 * p.values[1] / (pinch * pinch), 0.002});
  b.resistor(0, 2, 1e12);
  for (const std::uint32_t end : {1u, 2u}) P ? addDiode(b, end, 0, 0.7, 1, 1) : addDiode(b, 0, end, 0.7, 1, 1);
}
// Pins 0 and 1 are the primary, 2 and 3 the secondary; 0 and 2 go up together.
void buildTransformer(const Part &p, Builder &b) {
  const std::uint32_t first = b.innerNode(), second = b.innerNode();
  b.resistor(0, first, p.values[3]);
  b.resistor(2, second, p.values[4]);
  b.coupled(first, 1, p.values[0], second, 3, p.values[0] / (p.values[1] * p.values[1]), p.values[2]);
  b.resistor(3, 1, 1e9); // no insulation is perfect, and the secondary has a voltage without a ground
}

// Base, collector, emitter: the emitter of the first transistor drives the base of
// the second, so the gains multiply.
template <bool Pnp> void buildDarlington(const Part &p, Builder &b) {
  const double each = std::sqrt(p.values[0] + 1) - 1;
  const std::uint32_t mid = b.innerNode();
  addBipolar(b, 0, 1, mid, each, Pnp);
  addBipolar(b, mid, 1, 2, each, Pnp);
  b.resistor(0, 2, 1e10);
}

// Series resonance of the moving quartz, beside the capacitance of its plates.
void buildCrystal(const Part &p, Builder &b) {
  const double turning = 2 * std::numbers::pi * p.values[0];
  const std::uint32_t first = b.innerNode(), second = b.innerNode();
  b.resistor(0, first, p.values[1]);
  b.inductor(first, second, 1 / (turning * turning * p.values[2]));
  b.capacitor(second, 1, p.values[2]);
  b.capacitor(0, 1, p.values[3]);
}

// Controlled sources. Pins: plus and minus of the input, then of the output. A
// voltage output has 10 mOhm inside, a current input senses over 10 mOhm. Less
// would leave too few digits for the currents.
template <bool SensesCurrent, bool GivesVoltage> void buildControlled(const Part &p, Builder &b) {
  constexpr double kSmall = 1e-2;
  double siemens = p.values[0];
  if (SensesCurrent) {
    b.resistor(0, 1, kSmall);
    siemens /= kSmall;
  }
  if (GivesVoltage) siemens /= kSmall;
  b.transfer(0, 1, 3, 2, siemens);
  b.resistor(2, 3, GivesVoltage ? kSmall : 1e9);
  // No insulation is perfect, so every pin has a voltage.
  b.resistor(0, 1, 1e12);
  b.resistor(1, 3, 1e12);
}

void buildContact(const Part &p, Builder &b) {
  if (p.setting != 0) b.join(0, 1);
}
void buildGround(const Part &, Builder &b) { b.ground(0); }
void buildVoltmeter(const Part &, Builder &) {} // ideal: takes no current
void buildAmmeter(const Part &, Builder &b) { b.voltage(0, 1, 0); }

std::optional<double> voltage(const Part &, const PartResult &r) { return r.voltage(); }
std::optional<double> current(const Part &, const PartResult &r) { return r.currents.empty() ? std::nullopt : std::optional(r.currents[0]); }

double lightLoad(const Part &p, const PartResult &r) { return r.currents.empty() ? 0 : std::max(0.0, r.currents[0]) / p.values[1]; }
double zenerLoad(const Part &p, const PartResult &r) { return std::max(0.0, r.power().value_or(0)) / p.values[1]; }

template <std::size_t Limit> double pinLoad(const Part &p, const PartResult &r) {
  double most = 0;
  for (const double current : r.currents) most = std::max(most, std::abs(current));
  return most / p.values[Limit];
}

// 50 ohms are between those of the 74HC series and of the pins of small
// microcontrollers. 40 mA are the most that such a pin stands.
template <int Ohms> void buildLogic(const Part &p, Builder &b) {
  if (p.setting == kReleased) return;
  const std::uint32_t ground = b.innerNode(), level = b.innerNode();
  b.ground(ground);
  b.voltage(level, ground, kLogicVolts * p.setting);
  b.resistor(0, level, Ohms);
}
double logicLoad(const Part &, const PartResult &r) { return r.currents.empty() ? 0 : std::abs(r.currents[0]) / 0.04; }
constexpr PartType kLogicOutput{"", 1, {}, buildLogic<50>, Setting::None, nullptr, "", logicLoad};
constexpr PartType kLogicPull{"", 1, {}, buildLogic<10'000>};

constexpr PartType kTypes[] = {
    {"ground", 1, {}, buildGround},
    {"resistor", 2, kResistance, buildResistor},
    {"potentiometer", 3, kResistance, buildPotentiometer, Setting::Slider},
    {"capacitor", 2, kCapacitance, buildCapacitor},
    {"inductor", 2, kInductance, buildInductor},
    {"contact", 2, {}, buildContact, Setting::Switch},
    {"diode", 2, kSilicon, buildDiode},
    {"schottky", 2, kSchottky, buildSchottky},
    {"zener", 2, kZener, buildZener, Setting::None, nullptr, "", zenerLoad},
    {"lightdiode", 2, kLight, buildLight, Setting::None, nullptr, "", lightLoad},
    {"bridge", 4, kBridge, buildBridge},
    {"npn", 3, kBipolar, buildBipolar<false>, Setting::None, nullptr, "", pinLoad<1>, kBipolarMeasures},
    {"pnp", 3, kBipolar, buildBipolar<true>, Setting::None, nullptr, "", pinLoad<1>, kBipolarMeasures},
    {"nmos", 3, kNmos, buildField, Setting::None, nullptr, "", pinLoad<2>, kFieldMeasures},
    {"pmos", 3, kPmos, buildField, Setting::None, nullptr, "", pinLoad<2>, kFieldMeasures},
    {"njfet", 3, kNjfet, buildJfet<false>, Setting::None, nullptr, "", pinLoad<2>, kFieldMeasures, {}, {}, true},
    {"pjfet", 3, kPjfet, buildJfet<true>, Setting::None, nullptr, "", pinLoad<2>, kFieldMeasures, {}, {}, true},
    {"transformer", 4, kTransformer, buildTransformer, Setting::None, nullptr, "", nullptr, kTransformerMeasures},
    {"ndarlington", 3, kDarlington, buildDarlington<false>, Setting::None, nullptr, "", pinLoad<1>, kBipolarMeasures},
    {"pdarlington", 3, kDarlington, buildDarlington<true>, Setting::None, nullptr, "", pinLoad<1>, kBipolarMeasures},
    {"crystal", 2, kCrystal, buildCrystal},
    {"vcvs", 4, kVoltageGain, buildControlled<false, true>},
    {"vccs", 4, kTransconductance, buildControlled<false, false>},
    {"ccvs", 4, kTransresistance, buildControlled<true, true>},
    {"cccs", 4, kCurrentGain, buildControlled<true, false>},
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

const PartType &logicOutput() { return kLogicOutput; }
const PartType &logicPull() { return kLogicPull; }

double chosen(const Part &part, std::size_t slider) {
  const Quantity &q = part.type->quantityOf(slider);
  const double place = slider == 0 ? part.setting : slider <= part.more.size() ? part.more[slider - 1] : q.start / 100.0;
  return q.powers ? q.low * std::pow(q.high / q.low, place) : q.low + (q.high - q.low) * place;
}

std::span<const PartType> partTypes() {
  static const std::vector<PartType> all = [] {
    std::vector<PartType> types(std::begin(kTypes), std::end(kTypes));
    for (const auto more : {outputTypes(), sensorTypes(), analogChipTypes(), boardTypes(), deviceTypes(), motorTypes(), networkTypes(), powerTypes(), thyristorTypes()}) types.insert(types.end(), more.begin(), more.end());
    return types;
  }();
  return all;
}

const PartType *findPartType(std::string_view id) {
  const auto types = partTypes();
  const auto it = std::find_if(types.begin(), types.end(), [id](const PartType &t) { return t.id == id; });
  return it == types.end() ? nullptr : &*it;
}

} // namespace analog
