// SPDX-License-Identifier: GPL-3.0-or-later
// Parts of power electronics that stay as they were switched: SCR, triac, diac
// and unijunction transistor, and the IGBT. Teaching models.
#include "blocks.h"

#include <algorithm>
#include <cmath>

namespace analog {
namespace {

enum class Kind : std::uint8_t { Scr, Triac, Diac };

constexpr Parameter kScr[] = {{"Gate trigger current", "A", 5e-3, 1e-5, 1}, {"Holding current", "A", 5e-3, 1e-5, 1, false, "Below this current it lets go again."}, {"Highest current", "A", 4, 1e-2, 1e3}};
constexpr Parameter kTriac[] = {{"Gate trigger current", "A", 10e-3, 1e-5, 1}, {"Holding current", "A", 10e-3, 1e-5, 1, false, "Below this current it lets go again."}, {"Highest current", "A", 8, 1e-2, 1e3}};
constexpr Parameter kDiac[] = {{"Breakover voltage", "V", 32, 3, 500, true}, {"Holding current", "A", 2e-3, 1e-5, 1}, {"Highest current", "A", 1, 1e-3, 1e3}};
constexpr Parameter kIgbt[] = {{"Threshold voltage", "V", 5, 0.5, 20}, {"Highest current", "A", 20, 1e-2, 1e3}};
constexpr Parameter kUjt[] = {{"Intrinsic standoff ratio", "", 0.63, 0.4, 0.85, false, "It fires when the emitter is this share of the voltage between the bases, and 0.65 V more."}};
constexpr Measure kThyristorMeasures[] = {{"V", 0, 1}, {"I", 0}};
constexpr Measure kIgbtMeasures[] = {{"VGE", 0, 2}, {"VCE", 1, 2}, {"IC", 1}};
constexpr Measure kUjtMeasures[] = {{"VE", 0, 1}, {"VBB", 2, 1}, {"IE", 0}};

// Pins: the anode (or MT2), the cathode (or MT1), and the gate. A small resistor
// tells the current. A capacitor remembers that it is on: the trigger fills it,
// too little current empties it, and a contact follows it.
template <Kind K> void buildThyristor(const Part &p, Builder &b) {
  constexpr std::uint32_t kA = 0, kC = 1, kGate = 2;
  constexpr double kSense = 1, kGateSense = 100;
  const std::uint32_t top = b.innerNode(), one = b.innerNode(), memory = b.innerNode();
  const std::uint32_t mid = b.innerNode(), end = b.innerNode();
  b.voltage(top, kC, 3);
  b.voltage(one, kC, 1);
  const auto compare = [&](std::uint32_t plus, std::uint32_t minus) { return addCompare(b, plus, minus, kC, top); };
  // A node that is `volts` above another one.
  const auto above = [&](std::uint32_t node, double volts) {
    const std::uint32_t n = b.innerNode();
    b.voltage(n, node, volts);
    return n;
  };

  b.resistor(kA, mid, kSense);
  if constexpr (K == Kind::Scr) addDiode(b, end, kC, 0.7, 1.5, 0.05);
  else {
    addDiode(b, end, kC, 0.7, 1.5, 0.05);
    addDiode(b, kC, end, 0.7, 1.5, 0.05);
  }
  b.contact(memory, kC, 0.6, 0.4, mid, end, 0.05, false);
  b.resistor(mid, end, 1e8); // what it lets through while it blocks

  const double holding = p.values[1] * kSense;
  if constexpr (K == Kind::Scr) {
    b.contact(compare(above(mid, holding), kA), kC, 2, 1.8, memory, kC, 10e3, false);
  } else {
    const std::uint32_t half = b.innerNode();
    b.resistor(half, kC, 1e12);
    b.contact(compare(above(mid, holding), kA), kC, 2, 1.8, memory, half, 1, false);
    b.contact(compare(kA, above(mid, -holding)), kC, 2, 1.8, half, kC, 10e3, false);
  }

  if constexpr (K == Kind::Diac) {
    b.contact(compare(kA, above(kC, p.values[0])), kC, 2, 1.8, one, memory, 1e3, false);
    b.contact(compare(above(kC, -p.values[0]), kA), kC, 2, 1.8, one, memory, 1e3, false);
  } else {
    const std::uint32_t inner = b.innerNode();
    b.resistor(kGate, inner, kGateSense);
    addDiode(b, inner, kC, 0.7, 1.5, 1);
    if constexpr (K == Kind::Triac) addDiode(b, kC, inner, 0.7, 1.5, 1);
    b.resistor(kGate, kC, 10e3);
    const double trigger = p.values[0] * kGateSense;
    b.contact(compare(kGate, above(inner, trigger)), kC, 2, 1.8, one, memory, 1e3, false);
    if constexpr (K == Kind::Triac) b.contact(compare(above(inner, -trigger), kGate), kC, 2, 1.8, one, memory, 1e3, false);
  }
  b.capacitor(memory, kC, 1e-9);
  b.resistor(memory, kC, 1e12);
}

// Pins: gate, collector, emitter. A MOSFET gives the base current of a PNP.
void buildIgbt(const Part &p, Builder &b) {
  const std::uint32_t base = b.innerNode();
  addBipolar(b, base, 2, 1, 3, true);
  b.channel(0, base, 2, {p.values[0], 2, 0.002});
  b.resistor(0, 2, 1e12);
  b.resistor(base, 1, 1e5);
}

// Pins: emitter, base 1, base 2. When the emitter comes above its share of the
// voltage between the bases, it pulls that place down to base 1, until the
// emitter current is too small.
void buildUjt(const Part &p, Builder &b) {
  constexpr std::uint32_t kE = 0, kB1 = 1, kB2 = 2;
  constexpr double kBases = 7e3, kSense = 10, kValley = 4e-3;
  const double share = p.values[0];
  const std::uint32_t mid = b.innerNode(), point = b.innerNode(), sensed = b.innerNode(), end = b.innerNode();
  const std::uint32_t top = b.innerNode(), one = b.innerNode(), memory = b.innerNode(), fires = b.innerNode(), low = b.innerNode();
  b.resistor(kB2, mid, kBases * (1 - share));
  b.resistor(mid, kB1, kBases * share);
  b.resistor(kB2, point, 1e7 * (1 - share)); // the same share, unchanged while it conducts
  b.resistor(point, kB1, 1e7 * share);
  b.voltage(fires, point, 0.65);
  b.voltage(top, kB1, 3);
  b.voltage(one, kB1, 1);
  b.resistor(kE, sensed, kSense);
  b.voltage(low, sensed, kValley * kSense);
  b.contact(memory, kB1, 0.6, 0.4, sensed, end, 1, false);
  b.resistor(sensed, end, 1e9);
  addDiode(b, end, mid, 0.65, 1.5, 1);
  b.contact(memory, kB1, 0.6, 0.4, mid, kB1, 50, false);
  b.contact(addCompare(b, kE, fires, kB1, top), kB1, 2, 1.8, one, memory, 1e3, false);
  b.contact(addCompare(b, low, kE, kB1, top), kB1, 2, 1.8, memory, kB1, 10e3, false);
  b.capacitor(memory, kB1, 1e-9);
  b.resistor(memory, kB1, 1e12);
}

template <std::size_t Limit> double mostOf(const Part &p, const PartResult &r) {
  double most = 0;
  for (const double current : r.currents) most = std::max(most, std::abs(current));
  return most / p.values[Limit];
}

const PartType kTypes[] = {
    {.id = "scr", .pins = 3, .parameters = kScr, .build = buildThyristor<Kind::Scr>, .load = mostOf<2>, .measures = kThyristorMeasures, .needsSupply = true},
    {.id = "triac", .pins = 3, .parameters = kTriac, .build = buildThyristor<Kind::Triac>, .load = mostOf<2>, .measures = kThyristorMeasures, .needsSupply = true},
    {.id = "diac", .pins = 2, .parameters = kDiac, .build = buildThyristor<Kind::Diac>, .load = mostOf<2>, .measures = kThyristorMeasures, .needsSupply = true},
    {.id = "igbt", .pins = 3, .parameters = kIgbt, .build = buildIgbt, .load = mostOf<1>, .measures = kIgbtMeasures},
    {.id = "ujt", .pins = 3, .parameters = kUjt, .build = buildUjt, .load = mostCurrent<500>, .measures = kUjtMeasures, .needsSupply = true},
};

} // namespace

std::span<const PartType> thyristorTypes() { return kTypes; }

} // namespace analog
