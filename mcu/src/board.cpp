// SPDX-License-Identifier: GPL-3.0-or-later
#include "mcu/board.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace mcu {
namespace {

// --- ESP32 ---

// After the data sheets of Espressif, and the names of its package for Arduino.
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
    {"RX1", 26}, {"TX1", 27}, {"RX2", 4}, {"TX2", 25},
    {"T0", 4}, {"T1", 0}, {"T2", 2}, {"T3", 15}, {"T4", 13}, {"T5", 12}, {"T6", 14}, {"T7", 27}, {"T8", 33}, {"T9", 32}, {"ARDUINO_RUNNING_CORE", 1},
};
constexpr int kEsp32Touch[] = {0, 2, 4, 12, 13, 14, 15, 27, 32, 33}, kLaterTouch[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14};
constexpr std::string_view kEsp32Macros[] = {"ESP32", "ARDUINO_ARCH_ESP32", "ARDUINO_ESP32_DEV", "CONFIG_IDF_TARGET_ESP32"};
constexpr Board kEsp32{.name = "ESP32", .volts = 3.3, .pins = kEsp32Pins, .constants = kEsp32Constants, .macros = kEsp32Macros, .flash = {6, 11}, .channels = 16, .buses = 2, .ports = 3, .cores = 2, .touch = kEsp32Touch};

// --- The newer ones, where neighbours are alike ---

constexpr bool within(int number, int first, int last) { return number >= first && number <= last; }

template <std::size_t N> constexpr std::array<Gpio, N> pinsWhere(bool (*exists)(int), Gpio (*pin)(int)) {
  std::array<Gpio, N> all{};
  std::size_t count = 0;
  for (int number = 0; count < N; ++number)
    if (exists(number)) all[count++] = pin(number);
  return all;
}

constexpr auto kS3Pins = pinsWhere<36>([](int n) { return within(n, 0, 21) || within(n, 35, 48); }, [](int n) { return Gpio{n, true, true, within(n, 1, 20)}; });
constexpr auto kS2Pins = pinsWhere<37>([](int n) { return within(n, 0, 21) || n == 26 || within(n, 33, 46); },
                                       [](int n) { return Gpio{n, n != 46, n != 46, within(n, 1, 20), within(n, 17, 18)}; });
constexpr auto kC3Pins = pinsWhere<15>([](int n) { return within(n, 0, 10) || within(n, 18, 21); }, [](int n) { return Gpio{n, true, true, n <= 5}; });
constexpr auto kC6Pins = pinsWhere<23>([](int n) { return within(n, 0, 13) || within(n, 15, 23); }, [](int n) { return Gpio{n, true, true, n <= 6}; });

// Arduino gives an RGB LED a number behind those of all pins, so that
// digitalWrite() can tell it from the pin itself.
constexpr int kS3Light = 49 + 48, kS2Light = 47 + 18, kC3Light = 22 + 8, kC6Light = 31 + 8;

constexpr Constant kS3Constants[] = {
    {"LED_BUILTIN", kS3Light}, {"BUILTIN_LED", kS3Light}, {"RGB_BUILTIN", kS3Light}, {"RGB_BRIGHTNESS", 64}, {"PIN_RGB_LED", 48},
    {"TX", 43}, {"RX", 44}, {"RX1", 15}, {"TX1", 16}, {"RX2", 19}, {"TX2", 20}, {"SDA", 8}, {"SCL", 9}, {"SS", 10}, {"MOSI", 11}, {"MISO", 13}, {"SCK", 12},
    {"A0", 1}, {"A1", 2}, {"A2", 3}, {"A3", 4}, {"A4", 5}, {"A5", 6}, {"A6", 7}, {"A7", 8}, {"A8", 9}, {"A9", 10},
    {"A10", 11}, {"A11", 12}, {"A12", 13}, {"A13", 14}, {"A14", 15}, {"A15", 16}, {"A16", 17}, {"A17", 18}, {"A18", 19}, {"A19", 20},
    {"T1", 1}, {"T2", 2}, {"T3", 3}, {"T4", 4}, {"T5", 5}, {"T6", 6}, {"T7", 7}, {"T8", 8}, {"T9", 9}, {"T10", 10}, {"T11", 11}, {"T12", 12}, {"T13", 13}, {"T14", 14}, {"ARDUINO_RUNNING_CORE", 1},
};
constexpr Constant kS2Constants[] = {
    {"LED_BUILTIN", kS2Light}, {"BUILTIN_LED", kS2Light}, {"RGB_BUILTIN", kS2Light}, {"RGB_BRIGHTNESS", 64}, {"PIN_RGB_LED", 18},
    {"TX", 43}, {"RX", 44}, {"RX1", 4}, {"TX1", 5}, {"SDA", 8}, {"SCL", 9}, {"SS", 34}, {"MOSI", 35}, {"MISO", 37}, {"SCK", 36},
    {"A0", 1}, {"A1", 2}, {"A2", 3}, {"A3", 4}, {"A4", 5}, {"A5", 6}, {"A6", 7}, {"A7", 8}, {"A8", 9}, {"A9", 10},
    {"A10", 11}, {"A11", 12}, {"A12", 13}, {"A13", 14}, {"A14", 15}, {"A15", 16}, {"A16", 17}, {"A17", 18}, {"A18", 19}, {"A19", 20},
    {"DAC1", 17}, {"DAC2", 18},
    {"T1", 1}, {"T2", 2}, {"T3", 3}, {"T4", 4}, {"T5", 5}, {"T6", 6}, {"T7", 7}, {"T8", 8}, {"T9", 9}, {"T10", 10}, {"T11", 11}, {"T12", 12}, {"T13", 13}, {"T14", 14}, {"ARDUINO_RUNNING_CORE", 0},
};
constexpr Constant kC3Constants[] = {
    {"LED_BUILTIN", kC3Light}, {"BUILTIN_LED", kC3Light}, {"RGB_BUILTIN", kC3Light}, {"RGB_BRIGHTNESS", 64}, {"PIN_RGB_LED", 8},
    {"TX", 21}, {"RX", 20}, {"RX1", 18}, {"TX1", 19}, {"SDA", 8}, {"SCL", 9}, {"SS", 7}, {"MOSI", 6}, {"MISO", 5}, {"SCK", 4},
    {"A0", 0}, {"A1", 1}, {"A2", 2}, {"A3", 3}, {"A4", 4}, {"A5", 5},
    {"ARDUINO_RUNNING_CORE", 0},
};
constexpr Constant kMiniConstants[] = {
    {"LED_BUILTIN", 8}, {"BUILTIN_LED", 8}, {"TX", 21}, {"RX", 20}, {"RX1", 18}, {"TX1", 19}, {"SDA", 8}, {"SCL", 9}, {"SS", 7}, {"MOSI", 6}, {"MISO", 5}, {"SCK", 4},
    {"A0", 0}, {"A1", 1}, {"A2", 2}, {"A3", 3}, {"A4", 4}, {"A5", 5},
    {"ARDUINO_RUNNING_CORE", 0},
};
constexpr Constant kC6Constants[] = {
    {"LED_BUILTIN", kC6Light}, {"BUILTIN_LED", kC6Light}, {"RGB_BUILTIN", kC6Light}, {"RGB_BRIGHTNESS", 64}, {"PIN_RGB_LED", 8},
    {"TX", 16}, {"RX", 17}, {"RX1", 4}, {"TX1", 5}, {"SDA", 23}, {"SCL", 22}, {"SS", 18}, {"MOSI", 19}, {"MISO", 20}, {"SCK", 21},
    {"A0", 0}, {"A1", 1}, {"A2", 2}, {"A3", 3}, {"A4", 4}, {"A5", 5}, {"A6", 6},
    {"ARDUINO_RUNNING_CORE", 0},
};

constexpr std::string_view kS3Macros[] = {"ESP32", "ARDUINO_ARCH_ESP32", "ARDUINO_ESP32S3_DEV", "CONFIG_IDF_TARGET_ESP32S3"};
constexpr std::string_view kS2Macros[] = {"ESP32", "ARDUINO_ARCH_ESP32", "ARDUINO_ESP32S2_DEV", "CONFIG_IDF_TARGET_ESP32S2"};
constexpr std::string_view kC3Macros[] = {"ESP32", "ARDUINO_ARCH_ESP32", "ARDUINO_ESP32C3_DEV", "CONFIG_IDF_TARGET_ESP32C3"};
constexpr std::string_view kMiniMacros[] = {"ESP32", "ARDUINO_ARCH_ESP32", "ARDUINO_MAKERGO_C3_SUPERMINI", "CONFIG_IDF_TARGET_ESP32C3"};
constexpr std::string_view kC6Macros[] = {"ESP32", "ARDUINO_ARCH_ESP32", "ARDUINO_ESP32C6_DEV", "CONFIG_IDF_TARGET_ESP32C6"};

constexpr Board kS3{.name = "ESP32-S3", .volts = 3.3, .pins = kS3Pins, .constants = kS3Constants, .macros = kS3Macros, .flash = {26, 32}, .channels = 8, .colorPin = 48, .colorNumber = kS3Light, .buses = 2, .ports = 3, .cores = 2, .touch = kLaterTouch, .touchRises = true};
constexpr Board kS2{.name = "ESP32-S2", .volts = 3.3, .pins = kS2Pins, .constants = kS2Constants, .macros = kS2Macros, .flash = {27, 32}, .channels = 8, .colorPin = 18, .colorNumber = kS2Light, .buses = 2, .touch = kLaterTouch, .touchRises = true};
constexpr Board kC3{.name = "ESP32-C3", .volts = 3.3, .pins = kC3Pins, .constants = kC3Constants, .macros = kC3Macros, .flash = {11, 17}, .channels = 6, .colorPin = 8, .colorNumber = kC3Light};
constexpr Board kC3Mini{.name = "ESP32-C3", .volts = 3.3, .pins = kC3Pins, .constants = kMiniConstants, .macros = kMiniMacros, .flash = {11, 17}, .channels = 6};
constexpr Board kC6{.name = "ESP32-C6", .volts = 3.3, .pins = kC6Pins, .constants = kC6Constants, .macros = kC6Macros, .flash = {24, 30}, .channels = 6, .colorPin = 8, .colorNumber = kC6Light};

} // namespace

const Gpio *Board::find(std::int64_t number) const {
  const auto it = std::find_if(pins.begin(), pins.end(), [number](const Gpio &g) { return g.number == number; });
  return it == pins.end() ? nullptr : &*it;
}

std::int64_t Board::constant(std::string_view wanted) const {
  const auto it = std::find_if(constants.begin(), constants.end(), [wanted](const Constant &c) { return c.name == wanted; });
  return it == constants.end() ? -1 : it->value;
}

std::string Board::list(bool Gpio::*what) const {
  std::vector<int> numbers;
  for (const Gpio &pin : pins)
    if (pin.*what) numbers.push_back(pin.number);
  return list(numbers);
}

std::string Board::list(const std::vector<int> &numbers) {
  std::vector<std::string> parts;
  for (std::size_t i = 0; i < numbers.size(); ++i) {
    std::size_t last = i;
    while (last + 1 < numbers.size() && numbers[last + 1] == numbers[last] + 1) ++last;
    if (last < i + 2) last = i;
    parts.push_back(std::to_string(numbers[i]) + (last > i ? " to " + std::to_string(numbers[last]) : ""));
    i = last;
  }
  std::string text;
  for (std::size_t i = 0; i < parts.size(); ++i) text += (i == 0 ? "" : i + 1 == parts.size() ? " and " : ", ") + parts[i];
  return text;
}

const Board &esp32() { return kEsp32; }
const Board &esp32s3() { return kS3; }
const Board &esp32s2() { return kS2; }
const Board &esp32c3() { return kC3; }
const Board &esp32c3mini() { return kC3Mini; }
const Board &esp32c6() { return kC6; }

} // namespace mcu
