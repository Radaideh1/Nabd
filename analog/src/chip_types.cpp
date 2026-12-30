// SPDX-License-Identifier: GPL-3.0-or-later
// Integrated circuits with voltages at their pins, as teaching models.
#include "blocks.h"

#include <algorithm>
#include <iterator>

namespace analog {
namespace {

constexpr Measure kAmplifierMeasures[] = {{"Supply", 3, 4}, {"In+", 0, 4}, {"In\u2212", 1, 4}, {"Out", 2, 4}, {"Out", 2}};
constexpr Measure kCouplerMeasures[] = {{"LED", 0}, {"VCE", 2, 3}, {"IC", 2}};
constexpr Measure kRegulatorMeasures[] = {{"In", 0, 2}, {"Out", 1, 2}, {"Out", 1}};
constexpr Parameter kRatio[] = {{"Current transfer", "%", 100, 1, 1000, false, "The transistor lets through this share of the current of the LED."}};

constexpr std::uint32_t kPlus = 0, kMinus = 1, kOut = 2, kHigh = 3, kLow = 4;

void addSupply(Builder &b, double ohms) {
  b.resistor(kHigh, kLow, ohms);
  for (const std::uint32_t pin : {kPlus, kMinus}) b.resistor(pin, kLow, 1e12); // so that an open input has a voltage
}

// The output reaches the lower supply, but stays 1.5 V below the upper one. Two
// field-effect transistors drive it. Both conduct a little when it rests.
void buildAmplifier(const Part &, Builder &b) {
  constexpr double kThreshold = 1, kOverlap = 0.03, kStrength = 1;
  addSupply(b, 10e3);
  const std::uint32_t x = addAmplified(b, kPlus, kMinus, kLow, kHigh, 0, -1.5);
  const std::uint32_t up = b.innerNode(), down = b.innerNode();
  b.voltage(up, x, kThreshold + kOverlap);
  b.voltage(x, down, kThreshold + kOverlap);
  b.channel(up, kHigh, kOut, {kThreshold, kStrength, 0});
  b.channel(down, kLow, kOut, {-kThreshold, kStrength, 0});
}

// The output is open, or at the lower supply when In- is above In+.
void buildComparator(const Part &, Builder &b) {
  addSupply(b, 10e3);
  const std::uint32_t gate = addAmplified(b, kMinus, kPlus, kLow, kHigh, 0, -0.5);
  b.channel(gate, kOut, kLow, {1, 0.03, 0.002});
  addDiode(b, kLow, kOut, 0.7, 1, 1);
}

// Pins: anode, cathode, collector, emitter.
void buildCoupler(const Part &p, Builder &b) {
  constexpr double kGain = 100, kSense = 1; // ohms
  const std::uint32_t inside = b.innerNode(), base = b.innerNode();
  addDiode(b, 0, inside, 1.2, 1.5, 2);
  b.resistor(inside, 1, kSense);
  addBipolar(b, base, 2, 3, kGain, false);
  b.transfer(inside, 1, 2, base, p.values[0] / 100 / (kGain + 1) / kSense);
  b.resistor(2, 3, 1e9);
  b.resistor(1, 3, 1e11); // no insulation is perfect
}

// Pins 1 to 7 are the inputs, 8 is ground, 9 the common cathode of the diodes,
// 10 to 16 the outputs, from the last to the first.
void buildDarlingtons(const Part &p, Builder &b) {
  constexpr std::uint32_t kGround = 7, kCommon = 8;
  for (std::uint32_t i = 0; i < 7; ++i) {
    const std::uint32_t in = i, out = 15 - i;
    if (p.nets[in] == Part::kOpen && p.nets[out] == Part::kOpen) continue; // saves time
    const std::uint32_t base = b.innerNode(), second = b.innerNode();
    b.resistor(in, base, 2700);
    b.resistor(base, second, 7200);
    b.resistor(second, kGround, 3000);
    addBipolar(b, base, out, second, 50, false);
    addBipolar(b, second, out, kGround, 50, false);
    addDiode(b, out, kCommon, 0.7, 1, 0.5);
  }
}

// The timer of the 555. A capacitor inside remembers the output: the trigger
// fills it, the threshold empties it, and reset empties it at once. Contacts
// that follow it drive the output and the discharge pin.
void buildTimer(const Part &, Builder &b) {
  enum : std::uint32_t { kGnd, kTrigger, kOutput, kReset, kControl, kThreshold, kDischarge, kSupply };
  const std::uint32_t third = b.innerNode(), one = b.innerNode(), high = b.innerNode(), memory = b.innerNode(), top = b.innerNode();
  b.resistor(kSupply, kControl, 5e3);
  b.resistor(kControl, third, 5e3);
  b.resistor(third, kGnd, 5e3);
  for (const std::uint32_t pin : {kTrigger, kThreshold, kOutput, kDischarge}) b.resistor(pin, kGnd, 1e9);
  b.resistor(kReset, kSupply, 1e6); // an open reset does nothing
  b.voltage(one, kGnd, 1);
  b.voltage(top, kGnd, 3);
  // Each comparison is a voltage of about 1 V for no and 3 V for yes, on a small
  // capacitor, so that it does not jump. Contacts see only the size of a voltage,
  // so "no" stays well above 0 V.
  const auto compare = [&](std::uint32_t plus, std::uint32_t minus) {
    const std::uint32_t x = addAmplified(b, plus, minus, kGnd, top, 1, 0);
    b.capacitor(x, kGnd, 0.1e-12);
    return x;
  };
  const std::uint32_t low = b.innerNode();
  b.voltage(low, kGnd, 0.7);
  const std::uint32_t set = compare(third, kTrigger), clear = compare(kThreshold, kControl), stop = compare(low, kReset);
  b.capacitor(memory, kGnd, 100e-12);
  b.resistor(memory, kGnd, 1e12);
  b.contact(set, kGnd, 2, 1.8, one, memory, 1e3, false);      // the trigger wins over the threshold
  b.contact(clear, kGnd, 2, 1.8, memory, kGnd, 10e3, false);
  b.contact(stop, kGnd, 2, 1.8, memory, kGnd, 10, false);     // and reset over both
  b.voltage(kSupply, high, 1.5); // the output stays this far below the supply
  b.contact(memory, kGnd, 0.6, 0.4, high, kOutput, 10, false);
  b.contact(memory, kGnd, 0.6, 0.4, kOutput, kGnd, 10, true);
  b.contact(memory, kGnd, 0.6, 0.4, kDischarge, kGnd, 10, true);
}
constexpr Measure kTimerMeasures[] = {{"VCC", 7, 0}, {"TRIG", 1, 0}, {"THR", 5, 0}, {"Out", 2, 0}, {"Out", 2}};

double darlingtonLoad(const Part &, const PartResult &r) {
  double most = 0;
  for (std::size_t pin = 9; pin < r.currents.size(); ++pin) most = std::max(most, r.currents[pin]);
  return most / 0.5;
}

// Pins: in, out, ground or adjust.
template <int Millivolts, int Dropout> void buildRegulator(const Part &, Builder &b) {
  b.resistor(0, 2, 5e3);
  addRegulator(b, 0, 2, 1, Millivolts / 1000.0, Dropout / 1000.0);
  b.resistor(1, 2, 100e3);
}
void buildAdjustable(const Part &, Builder &b) {
  b.resistor(0, 2, 500e3);
  addRegulator(b, 0, 2, 1, 1.25, 2);
}

const PartType kTypes[] = {
    {.id = "opamp", .pins = 5, .build = buildAmplifier, .load = mostCurrent<40>, .measures = kAmplifierMeasures, .needsSupply = true},
    {.id = "comparator", .pins = 5, .build = buildComparator, .load = mostCurrent<20>, .measures = kAmplifierMeasures, .needsSupply = true},
    {.id = "timer555", .pins = 8, .build = buildTimer, .load = mostCurrent<200>, .measures = kTimerMeasures, .needsSupply = true},
    {.id = "optocoupler", .pins = 4, .parameters = kRatio, .build = buildCoupler, .load = mostCurrent<50>, .measures = kCouplerMeasures, .needsSupply = true},
    {.id = "uln2003", .pins = 16, .build = buildDarlingtons, .load = darlingtonLoad},
    {.id = "reg7805", .pins = 3, .build = buildRegulator<5000, 2000>, .load = mostCurrent<1000>, .measures = kRegulatorMeasures, .needsSupply = true},
    {.id = "reg7812", .pins = 3, .build = buildRegulator<12000, 2000>, .load = mostCurrent<1000>, .measures = kRegulatorMeasures, .needsSupply = true},
    {.id = "reg1117", .pins = 3, .build = buildRegulator<3300, 1100>, .load = mostCurrent<800>, .measures = kRegulatorMeasures, .needsSupply = true},
    {.id = "reg317", .pins = 3, .build = buildAdjustable, .load = mostCurrent<1500>, .measures = kRegulatorMeasures, .needsSupply = true},
};

} // namespace

std::span<const PartType> analogChipTypes() { return kTypes; }

} // namespace analog
