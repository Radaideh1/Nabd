// SPDX-License-Identifier: GPL-3.0-or-later
#include "analog/value_text.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>

namespace analog {
namespace {

struct Prefix {
  std::string_view text = {};
  int exponent;
};
// The first name of each power is the one that is written.
constexpr Prefix kPrefixes[] = {{"p", -12}, {"n", -9}, {"µ", -6}, {"u", -6}, {"μ", -6}, {"m", -3}, {"", 0},
                                {"k", 3},   {"K", 3},  {"M", 6},  {"meg", 6}, {"MEG", 6}, {"Meg", 6}, {"G", 9}};

bool isUnit(std::string_view text, std::string_view unit) {
  if (text.empty() || text == unit) return true;
  if (unit == "Ω") // two characters of Unicode look the same
    for (const std::string_view name : {"\xE2\x84\xA6", "ohm", "Ohm", "ohms", "R"})
      if (text == name) return true;
  return false;
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }

std::string format(double value, std::string_view unit, int digits, bool trim, double nothing) {
  const auto write = [&](double number, int decimals) {
    std::array<char, 64> buffer{};
    const auto end = std::to_chars(buffer.data(), buffer.data() + buffer.size(), number, std::chars_format::fixed, decimals).ptr;
    return std::string(buffer.data(), end);
  };
  int power = 0;
  if (std::abs(value) <= nothing) value = 0;
  else power = std::clamp(static_cast<int>(std::floor(std::log10(std::abs(value)) / 3)) * 3, -12, 9);
  // Capacitors are written as 1000 µF and not as 1 mF.
  const bool largeCapacitor = unit == "F" && power == -3;
  if (largeCapacitor) power = -6;
  std::string text;
  for (;; power += 3) {
    const double number = value / std::pow(10, power);
    const int whole = number == 0 ? 1 : std::max(1, static_cast<int>(std::floor(std::log10(std::abs(number)))) + 1);
    text = write(number, std::max(0, digits - whole));
    double rounded = 0;
    std::from_chars(text.data(), text.data() + text.size(), rounded);
    if (std::abs(rounded) < 1000 || power == 9 || largeCapacitor) break; // 999.99 became 1000: next prefix
  }
  if (trim && text.find('.') != std::string::npos) {
    text.erase(text.find_last_not_of('0') + 1);
    if (text.back() == '.') text.pop_back();
  }
  for (const Prefix &prefix : kPrefixes)
    if (prefix.exponent == power) {
      if (!unit.empty() || !prefix.text.empty()) text += ' ';
      return text.append(prefix.text).append(unit);
    }
  return text;
}

} // namespace

std::optional<double> parseValue(std::string_view text, std::string_view unit) {
  std::string clean;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] != ' ' && text[i] != '\t') clean += text[i] == ',' ? '.' : text[i];
    else if (i > 0 && isDigit(text[i - 1]) && i + 1 < text.size() && isDigit(text[i + 1])) return std::nullopt; // two numbers
  }
  if (!clean.empty() && clean[0] == '+') clean.erase(0, 1);
  double number = 0;
  const auto [stop, error] = std::from_chars(clean.data(), clean.data() + clean.size(), number);
  if (error != std::errc{} || !std::isfinite(number)) return std::nullopt;
  std::string digits(clean.data(), static_cast<std::size_t>(stop - clean.data()));
  std::string rest = clean.substr(digits.size());

  // 4k7 and 4R7: the prefix or unit stands in the place of the point.
  if (const std::size_t first = rest.find_first_of("0123456789"); first != std::string::npos && digits.find_first_of(".eE") == std::string::npos) {
    std::size_t last = first;
    while (last < rest.size() && isDigit(rest[last])) ++last;
    digits += '.' + rest.substr(first, last - first);
    rest.erase(first, last - first);
  }
  for (const Prefix &prefix : kPrefixes)
    if (rest.starts_with(prefix.text) && isUnit(std::string_view(rest).substr(prefix.text.size()), unit)) {
      // Read again with the power of ten, which gives the nearest number.
      if (digits.find_first_of("eE") == std::string::npos) digits += 'e' + std::to_string(prefix.exponent);
      else if (prefix.exponent != 0) return std::nullopt; // 1e3k
      const auto result = std::from_chars(digits.data(), digits.data() + digits.size(), number);
      return result.ec == std::errc{} ? std::optional(number) : std::nullopt;
    }
  return std::nullopt;
}

std::string formatValue(double value, std::string_view unit) { return format(value, unit, 6, true, 0); }
std::string formatPlain(double value, std::string_view unit) {
  if (std::abs(value) < 5e-4) value = 0;
  const int power = value == 0 ? 0 : static_cast<int>(std::floor(std::log10(std::abs(value) * (1 + 1e-12))));
  const double step = std::pow(10, power == 3 ? 0 : power - 2); // 1015 hPa, not 1020
  std::array<char, 64> buffer{};
  const auto end = std::to_chars(buffer.data(), buffer.data() + buffer.size(), std::round(value / step) * step, std::chars_format::fixed, std::max(0, 2 - power)).ptr;
  std::string text(buffer.data(), end);
  if (text.find('.') != std::string::npos) {
    text.erase(text.find_last_not_of('0') + 1);
    if (text.back() == '.') text.pop_back();
  }
  return unit == "°" ? text.append(unit) : text.append(" ").append(unit);
}
// Below a tenth of a nanovolt there is only the rounding of the computer.
std::string formatReading(double value, std::string_view unit) { return format(value, unit, 4, false, 1e-10); }

} // namespace analog
