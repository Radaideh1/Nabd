// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/component_type.h"

namespace core {

// Sources, displays and memories that help to try out a circuit.
//
//   hexkey         D0 to D3; Simulator::setNumber() chooses 0 to 15
//   pulser         Q, not Q: one pulse for each rise of setInput()
//   sequencer      clock, reset | Q0 to Q7: the bytes of Params::data in turn
//   rom            A0 to A4, not E | D0 to D7: 32 bytes from Params::data
//   ram            D0 to D7 (both directions), A0 to A9, not CS, not WE, not OE
//   logicdisplay, asciidisplay (7 bits), stoplight (red, yellow, green)
void registerInstrumentComponents(Registry &registry);

inline constexpr std::size_t kMaxData = 256; // bytes in Params::data
inline constexpr std::size_t kRomBytes = 32;
inline constexpr std::size_t kRamBytes = 1024;
inline constexpr Tick kPulseLength = 100;

} // namespace core
