// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "mcu/board.h"

#include <map>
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
  std::string file = {}; // empty: the main one
  bool operator==(const Message &) const = default;
};

struct Program; // translated, see code.h

struct Compiled {
  std::shared_ptr<const Program> program = {}; // null if there are errors
  std::vector<Message> errors = {};
};

// The other files of a program by their names, which can have a folder: "src/motor.h".
using Files = std::map<std::string, std::string>;

// The names that stand in quotes after #include, in this order.
std::vector<std::string> includedFiles(std::string_view source);

// Translates an Arduino sketch. Headers of `files` are used where they are included,
// the others (.cpp, .ino) come after the main one. It never throws and never hangs, whatever the
// text is. The first error ends it: those after it are often only its result.
Compiled compile(std::string_view source, const Board &board, const Files &files = {});

} // namespace mcu
