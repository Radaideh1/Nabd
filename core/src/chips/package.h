// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Tools to describe a chip: a table with the pins of its package and a function
// that uses pin numbers, so that both can be compared with the data sheet.
#include "core/chips.h"

#include "../helpers.h"

#include <string_view>

namespace core::chip {

// Pins of a package in order. The first character tells the kind: none for an
// input, '>' an output, '~' an output that can be Z, '<' a pin for both
// directions. A '/' after it marks an active-low pin.
template <std::size_t N> constexpr std::array<ChipPin, N> package(const char *const (&names)[N]) {
  std::array<ChipPin, N> pins{};
  std::uint32_t next = 0;
  for (const int kind : {0, 1, 2}) // the engine wants pins for both directions, inputs, outputs
    for (std::size_t i = 0; i < N; ++i) {
      const char *name = names[i];
      const bool both = *name == '<', output = *name == '>' || *name == '~', canFloat = *name == '~' || both;
      if (kind != (both ? 0 : output ? 2 : 1)) continue;
      if (both || output) ++name;
      const bool activeLow = *name == '/';
      if (activeLow) ++name;
      pins[i] = {name, activeLow, output, next++, canFloat, both};
    }
  return pins;
}
// The same package with outputs that are only 0 or Z (open collector).
template <std::size_t N> constexpr std::array<ChipPin, N> openOutputs(std::array<ChipPin, N> pins) {
  for (ChipPin &pin : pins) pin.canFloat = pin.output;
  return pins;
}

// Access by the pin numbers of the package.
struct Pins {
  EvalContext &c;
  std::span<const ChipPin> pins = {};
  std::uint32_t firstBoth; // number of the first output that belongs to a pin for both directions

  std::uint32_t index(int number) const { return pins[static_cast<std::size_t>(number) - 1].index; }
  Logic raw(int number) const { return c.in(index(number)); }
  Logic in(int number) const { return asInput(raw(number)); }
  Logic control(int number, Logic normal) const { return whenOpen(raw(number), normal); }
  // Active-low control inputs: One means active. While they are not connected,
  // clear, load and the like are not active, but enable inputs are.
  Logic active(int number) const { return invert(control(number, Logic::One)); }
  Logic enabled(int number) const { return invert(control(number, Logic::Zero)); }
  void out(int number, Logic v) const {
    const ChipPin &pin = pins[static_cast<std::size_t>(number) - 1];
    c.out(pin.both ? firstBoth + pin.index : pin.index - c.inputCount(), v);
  }

  template <std::size_t N> Bits<N> bits(const std::array<int, N> &numbers) const {
    Bits<N> result;
    for (std::size_t i = 0; i < N; ++i) result[i] = in(numbers[i]);
    return result;
  }
  template <std::size_t N> void out(const std::array<int, N> &numbers, const Bits<N> &values) const {
    for (std::size_t i = 0; i < N; ++i) out(numbers[i], values[i]);
  }
};

inline Logic threeState(Logic enable, Logic v) { return enable == Logic::One ? v : enable == Logic::Zero ? Logic::Z : Logic::X; }
// An open collector pulls down or lets go; a pull-up resistor gives the 1.
inline Logic openCollector(Logic v) { return v == Logic::One ? Logic::Z : v; }

// --- Memory, stored as the bits and then their clock ---

template <std::size_t N, class F> Bits<N> clockedState(const Pins &p, Logic clock, F next) {
  return clocked(risingEdge(p.c.state()[N], clock), clock, loadBits<N>(p.c), next);
}
template <std::size_t N> Bits<N> cleared(Bits<N> q, Logic clear) {
  for (Logic &bit : q) bit = forced(bit, Logic::Zero, clear);
  return q;
}
template <std::size_t N> Bits<N> choose(Logic condition, const Bits<N> &yes, const Bits<N> &no) {
  Bits<N> result;
  for (std::size_t i = 0; i < N; ++i) result[i] = choose(condition, yes[i], no[i]);
  return result;
}
template <std::size_t N> Bits<N> threeState(Logic enable, Bits<N> q) {
  for (Logic &bit : q) bit = threeState(enable, bit);
  return q;
}

// --- Registration ---

template <std::size_t N> constexpr PinLayout countPins(const std::array<ChipPin, N> &package) {
  PinLayout count;
  for (const ChipPin &pin : package) {
    count.inputs += !pin.output;
    count.outputs += pin.output || pin.both;
    count.both += pin.both;
  }
  return count;
}
template <const auto &Package> PinLayout layout(const Params &) {
  static constexpr PinLayout kCount = countPins(Package);
  return kCount;
}

template <const auto &Package> bool canFloat(std::uint32_t output) {
  static constexpr PinLayout kCount = countPins(Package);
  for (const ChipPin &pin : Package)
    if (pin.output && pin.index == kCount.inputs + output) return pin.canFloat;
  return true; // a pin for both directions
}

constexpr int findPin(std::span<const ChipPin> pins, std::string_view name, std::string_view otherName) {
  for (std::size_t i = 0; i < pins.size(); ++i)
    if (pins[i].name == name || pins[i].name == otherName) return static_cast<int>(i) + 1;
  return 0;
}

template <const auto &Package, void (*Function)(const Pins &)> void evaluate(EvalContext &c) {
  static constexpr int kPlus = findPin(Package, "VCC", "VDD"), kGround = findPin(Package, "GND", "VSS");
  static_assert(kPlus > 0 && kGround > 0);
  static constexpr PinLayout kCount = countPins(Package);
  const Pins p{c, Package, kCount.outputs - kCount.both};
  if (p.control(kPlus, Logic::One) == Logic::One && p.control(kGround, Logic::Zero) == Logic::Zero) return Function(p);
  for (std::uint64_t &word : c.state()) word = 0;
  for (std::size_t i = 0; i < kCount.outputs; ++i) c.out(i, Logic::X);
}

// What the registry needs to know about a chip.
struct Definition {
  Chip chip;
  PinLayout (*pins)(const Params &);
  void (*evaluate)(EvalContext &);
  std::uint32_t stateWords;
  bool (*canFloat)(std::uint32_t output);
};
template <const auto &Package, void (*Function)(const Pins &)> constexpr Definition define(const char *id, std::uint32_t stateWords = 0) {
  return {{id, Package}, layout<Package>, evaluate<Package, Function>, stateWords, canFloat<Package>};
}

std::span<const Definition> gateChips();
std::span<const Definition> memoryChips();
std::span<const Definition> counterChips();
std::span<const Definition> selectorChips();
std::span<const Definition> arithmeticChips();

} // namespace core::chip
