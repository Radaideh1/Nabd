// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "code.h"
#include "mcu/board.h"
#include "mcu/program.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace mcu {

// Thrown inside of compile() only.
struct Mistake {
  Message message;
};
[[noreturn]] void fail(int line, std::string text);

struct Token {
  enum class Kind : std::uint8_t { Name, Whole, Real, Character, Text, Sign, End };
  Kind kind = Kind::End;
  int line = 0;
  std::string text = {}; // name, sign, or the content of a text
  std::uint64_t whole = 0;
  double real = 0;
  bool isUnsigned = false, isLong = false, isFloat = false; // endings U, LL and F
  bool spaced = false; // there is a space before it

  bool is(std::string_view sign) const { return kind == Kind::Sign && text == sign; }
  bool isName(std::string_view name) const { return kind == Kind::Name && text == name; }
};

// Splits the source and does what lines with # say. Ends with an End token.
std::vector<Token> tokenize(std::string_view source, const Board &board, const Files &files);

} // namespace mcu
