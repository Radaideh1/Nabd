// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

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
  std::string_view name = {};
  std::int64_t value;
};

struct Board {
  std::string_view name = {};
  double volts;              // of a pin that is HIGH
  std::span<const Gpio> pins = {};
  std::span<const Constant> constants = {}; // names for the program, such as LED_BUILTIN
  std::span<const std::string_view> macros = {}; // defined as 1, for #ifdef
  struct Range {
    int first, last;
  } flash;       // pins that belong to the memory of the module
  int channels;  // of ledc
  // An LED with a chip of its own that gives it any color: the pin, and the
  // number that stands for it in digitalWrite() and rgbLedWrite().
  int colorPin = -1, colorNumber = -1;
  int buses = 1; // for I2C
  int ports = 2; // for serial data, with the one of the USB
  int cores = 1; // processors that work at the same time
  std::span<const int> touch = {}; // pins for touchRead()
  bool touchRises = false; // a touch makes its number larger, not smaller

  std::int64_t constant(std::string_view name) const; // -1 if there is none

  const Gpio *find(std::int64_t number) const; // null if there is no such pin
  static std::string list(const std::vector<int> &numbers);
  std::string list(bool Gpio::*what) const;    // their numbers, such as "0, 2 and 12 to 15"
};

const Board &esp32();
const Board &esp32s3();
const Board &esp32s2();
const Board &esp32c3();
const Board &esp32c3mini(); // the small one, with a plain LED
const Board &esp32c6();

} // namespace mcu
