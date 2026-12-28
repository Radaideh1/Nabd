// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/component_type.h"

namespace core {

// Adds components with memory. The first ones hold a bit and have the outputs
// Q and not Q.
//   srlatch   inputs S, R
//   dlatch    inputs D, E             follows D while E is 1
//   dff       inputs D, CLK, S, R     the flip-flops act on the rising edge
//   jkff      inputs J, CLK, K, S, R
//   tff       inputs T, CLK, S, R
//   register4 inputs D0..D3, CLK, E, R   outputs Q0..Q3; loads while E is 1
//   counter4  inputs E, CLK, R           outputs Q0..Q3, C; C is 1 when E and
//                                        all of Q are, for the E of a next one
//
// They start unknown (X). S and R of the flip-flops act at once, without the
// clock, and are inactive while they are not connected. S and R together are
// not allowed and give X. The enable input E is on while it is not connected.
void registerSequentialComponents(Registry &registry);

} // namespace core
