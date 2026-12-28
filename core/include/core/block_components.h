// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/component_type.h"

namespace core {

// Adds building blocks without memory. Bit 0 is the lowest one.
//   mux2         inputs I0, I1, S               output Y
//   mux4         inputs I0..I3, S0, S1          output Y
//   decoder2     inputs A0, A1, E               outputs Y0..Y3
//   decoder3     inputs A0..A2, E               outputs Y0..Y7
//   segdecoder   inputs D0..D3                  outputs a..g
//   segdisplay   inputs a..g, a segment is lit by 1 (common cathode)
//   segdisplayca inputs a..g, a segment is lit by 0 (common anode)
//   hexdisplay   inputs D0..D3
//
// The enable input E is on while it is not connected.
void registerBlockComponents(Registry &registry);

// Lit segments of a digit from 0 to 15 (9 is followed by A b C d E F).
// Bit 0 is segment a, bit 6 is segment g.
unsigned segmentsOf(unsigned digit);

} // namespace core
