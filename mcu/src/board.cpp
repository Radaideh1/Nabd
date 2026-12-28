// SPDX-License-Identifier: GPL-3.0-or-later
#include "mcu/board.h"

#include <algorithm>

namespace mcu {
namespace {

// After the ESP32 data sheet. 6 to 11 belong to the flash memory of the module.
constexpr Gpio kEsp32Pins[] = {
    {0, true, true, true},   {1},                       {2, true, true, true},   {3},
    {4, true, true, true},   {5},                       {12, true, true, true},  {13, true, true, true},
    {14, true, true, true},  {15, true, true, true},    {16},                    {17},
    {18},                    {19},                      {21},                    {22},
    {23},                    {25, true, true, true, true}, {26, true, true, true, true}, {27, true, true, true},
    {32, true, true, true},  {33, true, true, true},    {34, false, false, true}, {35, false, false, true},
    {36, false, false, true}, {39, false, false, true},
};

constexpr Constant kEsp32Constants[] = {
    {"LED_BUILTIN", 2}, {"BUILTIN_LED", 2}, {"TX", 1}, {"RX", 3}, {"SDA", 21}, {"SCL", 22}, {"SS", 5}, {"MOSI", 23}, {"MISO", 19}, {"SCK", 18},
    {"A0", 36}, {"A3", 39}, {"A4", 32}, {"A5", 33}, {"A6", 34}, {"A7", 35}, {"A10", 4}, {"A11", 0}, {"A12", 2}, {"A13", 15},
    {"A14", 13}, {"A15", 12}, {"A16", 14}, {"A17", 27}, {"A18", 25}, {"A19", 26}, {"DAC1", 25}, {"DAC2", 26},
};
constexpr std::string_view kEsp32Macros[] = {"ESP32", "ARDUINO_ARCH_ESP32", "ARDUINO_ESP32_DEV"};

constexpr Board kEsp32{"ESP32", 3.3, kEsp32Pins, kEsp32Constants, kEsp32Macros};

} // namespace

const Gpio *Board::find(std::int64_t number) const {
  const auto it = std::find_if(pins.begin(), pins.end(), [number](const Gpio &g) { return g.number == number; });
  return it == pins.end() ? nullptr : &*it;
}

const Board &esp32() { return kEsp32; }

} // namespace mcu
