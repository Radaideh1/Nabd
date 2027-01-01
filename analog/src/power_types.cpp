// SPDX-License-Identifier: GPL-3.0-or-later
// Batteries, chargers, converters and parts that protect a supply. Teaching
// models: they show how such a part behaves, not the data of one maker.
#include "blocks.h"

#include <algorithm>

namespace analog {
namespace {

// A lithium cell: from 3 V empty to 4.2 V full, in a straight line. The charge is
// kept in a capacitor in line with a source, so that it runs empty.
constexpr double kEmpty = 3.0, kRange = 1.2, kCellOhms = 0.1;

constexpr Parameter kCell[] = {{"Capacity", "Ah", 2, 1e-3, 1e3, true}, {"Charge at the start", "%", 80, 0, 100, true, "Reset puts it back to this."}};
constexpr Parameter kCharger[] = {{"Charging current", "A", 0.5, 0.01, 3, true}};
constexpr Parameter kSolar[] = {{"Voltage without a load", "V", 6, 0.5, 100, true}, {"Current in full sun", "A", 0.2, 1e-3, 20, true}};
constexpr Parameter kConverter[] = {{"Output voltage", "V", 5, 1.25, 30, true}};
constexpr Parameter kPtc[] = {{"Current at which it opens", "A", 1, 1e-2, 50, true, "It closes again after some seconds."}};
constexpr Parameter kTvs[] = {{"Clamping voltage", "V", 6, 2, 500, true}};
constexpr Parameter kSupervisor[] = {{"Threshold", "V", 2.93, 1, 20, true, "RST is LOW while the supply is below it."}};
constexpr Quantity kSun{"Sunlight", "%", 0, 100, false, 100};

// Pins: plus, minus.
void buildCell(const Part &p, Builder &b) {
  const std::uint32_t full = b.innerNode(), kept = b.innerNode(), out = b.innerNode();
  b.voltage(full, 1, kEmpty + kRange * p.values[1] / 100);
  b.capacitor(full, kept, p.values[0] * 3600 / kRange);
  // Its protection: it lets go below 2.5 V.
  b.contact(kept, 1, 2.8, 2.5, kept, out, kCellOhms, false);
  b.resistor(out, 0, 1e-3);
  b.show(kept, 1);
}
std::optional<double> charge(const Part &, const PartResult &r) {
  if (!r.shown) return std::nullopt;
  return std::clamp((*r.shown - kEmpty) / kRange * 100, 0.0, 100.0);
}

// A TP4056: a constant current until the cell is near 4.2 V, then it holds that
// voltage. Pins: IN+, IN-, B+, B-.
void buildCharger(const Part &p, Builder &b) {
  const std::uint32_t held = b.innerNode(), drain = b.innerNode(), gate = b.innerNode(), cell = b.innerNode();
  constexpr double kOver = 0.5;
  b.join(1, 3);
  b.resistor(0, 1, 1e5);
  // With a weak input, like a solar cell, this gives what arrives.
  addRegulator(b, 0, 1, held, 4.21, 0.3);
  b.diode(held, drain, {0.02, 0.5, 0.03, 0.01}); // the cell never feeds the input: much steeper than a real diode, or it would leak
  b.resistor(drain, 1, 1e7);
  b.resistor(cell, 2, 0.1);
  b.resistor(cell, 1, 1e7);
  b.voltage(gate, cell, 1 + kOver); // the most that flows is the charging current
  b.channel(gate, drain, cell, {1, 2 * p.values[0] / (kOver * kOver), 0.002});
}

// Pins: plus, minus.
void buildSolar(const Part &p, Builder &b) {
  const double light = chosen(p) / 100;
  if (light > 0) b.current(1, 0, p.values[1] * light);
  b.diode(0, 1, {p.values[0], p.values[1], 1.5, 0.2}); // where the current goes without a load
  b.resistor(0, 1, 1e5);
  // It floats against ground through a very high resistance.
  const std::uint32_t earth = b.innerNode();
  b.ground(earth);
  b.resistor(1, earth, 1e7);
}

// A switching converter, calculated with mean values: a steady output, and what
// it takes from the input is what the output needs, with its losses. That current
// is given from outside, see io/boards. Pins: IN+, IN-, OUT+, OUT-.
template <bool kBoost> void buildConverter(const Part &p, Builder &b) {
  const double set = p.values[0];
  const std::uint32_t made = b.innerNode(), inside = b.innerNode();
  b.resistor(1, 3, 1e-3); // the two grounds are one
  b.voltage(made, 1, set);
  const double lowest = kBoost ? 2.0 : set + 1; // below it there is no output
  b.contact(0, 1, lowest, lowest - 0.2, made, inside, 0.05, false);
  b.resistor(inside, 2, 0.02);
  b.resistor(0, 1, 1e5);
  b.resistor(2, 3, 1e5);
  if (!p.drives.empty() && p.drives[0].kind == Drive::Kind::Current && p.drives[0].amperes > 0) {
    b.current(0, 1, p.drives[0].amperes);
    addDiode(b, 1, 0, 0.3, 1, 0.2); // an input without supply stays near 0 V
  }
}

// A fuse that recovers. It warms with its current and opens when too warm.
void buildPtc(const Part &p, Builder &b) {
  constexpr double kSense = 0.2;
  const std::uint32_t ground = b.innerNode(), middle = b.innerNode(), heat = b.innerNode();
  b.resistor(ground, 1, 1e7);
  b.resistor(middle, 1, kSense);
  b.transfer(middle, 1, ground, heat, 1);
  b.resistor(heat, ground, 1);
  b.capacitor(heat, ground, 2);
  const double open = kSense * p.values[0];
  b.contact(heat, ground, open, open / 20, 0, middle, 0.05, true);
  b.resistor(0, middle, 1e4);
}

void buildTvs(const Part &p, Builder &b) {
  b.diode(0, 1, {p.values[0], 0.1, 1, 0.2});
  b.diode(1, 0, {p.values[0], 0.1, 1, 0.2});
}

// Pins: VCC, GND, RST. RST is open-drain.
void buildSupervisor(const Part &p, Builder &b) {
  b.resistor(0, 1, 3e5);
  b.contact(0, 1, p.values[0], p.values[0] - 0.05, 2, 1, 20, true);
}

constexpr PartType kTypes[] = {
    {.id = "lipo", .parameters = kCell, .build = buildCell, .reading = charge, .readingUnit = "%"},
    {.id = "tp4056", .pins = 4, .parameters = kCharger, .build = buildCharger, .needsSupply = true},
    {.id = "solar", .parameters = kSolar, .build = buildSolar, .setting = Setting::Slider, .quantity = kSun},
    {.id = "lm2596", .pins = 4, .parameters = kConverter, .build = buildConverter<false>, .needsSupply = true},
    {.id = "mt3608", .pins = 4, .parameters = kConverter, .build = buildConverter<true>, .needsSupply = true},
    {.id = "polyfuse", .parameters = kPtc, .build = buildPtc},
    {.id = "tvs", .parameters = kTvs, .build = buildTvs},
    {.id = "supervisor", .pins = 3, .parameters = kSupervisor, .build = buildSupervisor, .needsSupply = true},
};

} // namespace

std::span<const PartType> powerTypes() { return kTypes; }

} // namespace analog
