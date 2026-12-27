// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/component_type.h"

namespace core {

inline constexpr std::uint32_t kMinGateInputs = 2;
inline constexpr std::uint32_t kMaxGateInputs = 8;

// Adds the components of the first version:
//   switch, button, clock, const0, const1    (one output)
//   led                                      (one input)
//   and, or, nand, nor, xor, xnor            (2 to 8 inputs, one output)
//   not, buffer                              (one input, one output)
//   tristate                                 (inputs: data, enable; one output)
void registerBasicComponents(Registry &registry);

} // namespace core
