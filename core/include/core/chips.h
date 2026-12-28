// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/component_type.h"

#include <span>

namespace core {

// Integrated circuits of the 74 series in their DIP package: 7400, 7402, 7404,
// 7408, 7432, 7474, 7476, 7486, 7447, 74138, 74153, 74161, 74164 and 74193.
// Pins and function follow the data sheets of Texas Instruments.
//
// Control inputs have their usual value while they are not connected, so that
// nothing is cleared, loaded or disabled. The chips also work without VCC and
// GND, but with the wrong value there all outputs are X.
void registerChips(Registry &registry);

struct ChipPin {
  const char *name;
  bool activeLow;      // drawn with a line above the name
  bool output;
  std::uint32_t index; // number of the pin in the engine
};
struct Chip {
  const char *id;
  std::span<const ChipPin> pins; // in the order of the package, pin 1 first
};
std::span<const Chip> chips();

} // namespace core
