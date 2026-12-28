// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace mcu {

// What a program can do with one pin of the processor.
struct Gpio {
  int number;
  bool output = true;
  bool pulls = true;  // it has pull-up and pull-down resistors
  bool analog = false; // analogRead()
  bool dac = false;    // dacWrite()
};

struct Constant {
  std::string_view name;
  std::int64_t value;
};

struct Board {
  std::string_view name;
  double volts;              // of a pin that is HIGH
  std::span<const Gpio> pins;
  std::span<const Constant> constants; // names for the program, such as LED_BUILTIN
  std::span<const std::string_view> macros; // defined as 1, for #ifdef

  const Gpio *find(std::int64_t number) const; // null if there is no such pin
};

const Board &esp32();

} // namespace mcu
