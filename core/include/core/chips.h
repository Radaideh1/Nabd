// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/component_type.h"

#include <span>

namespace core {

// Integrated circuits in their DIP package: the 74 series and the CMOS chips of
// the 4000 series. Pins and function follow the data sheets of Texas
// Instruments; the chips are in src/chips, grouped by function.
//
// Control inputs have their usual value while they are not connected, so that
// nothing is cleared, loaded or disabled. The chips also work without supply,
// but with the wrong value at VCC (VDD) or GND (VSS) all outputs are X.
void registerChips(Registry &registry);

struct ChipPin {
  const char *name;    // "NC" for a pin that does nothing
  bool activeLow;      // drawn with a line above the name
  bool output;
  std::uint32_t index; // number of the pin in the engine
  bool canFloat;       // an output that is sometimes Z: three-state or open collector
  bool both;           // input and output at the same time
};
struct Chip {
  const char *id;
  std::span<const ChipPin> pins = {}; // in the order of the package, pin 1 first
};
std::span<const Chip> chips();

} // namespace core
