// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/component_type.h"

namespace core {

// Adds components that remember a bit. All have the outputs Q and not Q.
//   srlatch   inputs S, R
//   dlatch    inputs D, E             follows D while E is 1
//   dff       inputs D, CLK, S, R     the flip-flops act on the rising edge
//   jkff      inputs J, CLK, K, S, R
//   tff       inputs T, CLK, S, R
//
// They start unknown (X). S and R of the flip-flops act at once, without the
// clock, and are inactive while they are not connected. S and R together are
// not allowed and give X.
void registerSequentialComponents(Registry &registry);

} // namespace core
