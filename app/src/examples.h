// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "io/document.h"

#include <vector>

namespace app {

// A finished circuit to look at, try and change.
struct Example {
  const char *group;
  const char *name;
  const char *description; // what it does and what to try
  io::Document (*build)();
};

const std::vector<Example> &examples(); // by group, easy ones first

} // namespace app
