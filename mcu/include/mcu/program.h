// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "mcu/board.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mcu {

// Something to tell the user about a program. The text is English and has no
// line number in it.
struct Message {
  int line = 0; // from 1; 0 if it belongs to no line
  std::string text = {};
  bool operator==(const Message &) const = default;
};

struct Program; // translated, see code.h

struct Compiled {
  std::shared_ptr<const Program> program = {}; // null if there are errors
  std::vector<Message> errors = {};
};

// Translates an Arduino sketch. It never throws and never hangs, whatever the
// text is. The first error ends it: those after it are often only its result.
Compiled compile(std::string_view source, const Board &board);

} // namespace mcu
