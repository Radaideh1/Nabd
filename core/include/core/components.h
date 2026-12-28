// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/basic_components.h"
#include "core/block_components.h"
#include "core/chips.h"
#include "core/instrument_components.h"
#include "core/sequential_components.h"

namespace core {

// Everything the engine offers.
inline void registerComponents(Registry &registry) {
  registerBasicComponents(registry);
  registerSequentialComponents(registry);
  registerBlockComponents(registry);
  registerInstrumentComponents(registry);
  registerChips(registry);
}

} // namespace core
