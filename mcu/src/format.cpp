// SPDX-License-Identifier: GPL-3.0-or-later
#include "format.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <clocale>
#include <cmath>
#include <cstdio>

namespace mcu {
namespace {

bool isDigit(char c) { return c >= '0' && c <= '9'; }

std::string_view withoutSpaces(std::string_view text) {
  while (!text.empty() && (text[0] == ' ' || (text[0] >= '\t' && text[0] <= '\r'))) text.remove_prefix(1);
  return text;
}

template <typename Number> std::string withFormat(const std::string &format, Number value) {
  std::array<char, 1500> buffer;
  const int length = std::snprintf(buffer.data(), buffer.size(), format.c_str(), value);
  return {buffer.data(), static_cast<std::size_t>(std::clamp(length, 0, static_cast<int>(buffer.size()) - 1))};
}

} // namespace

std::string printed(std::int64_t value, Form form, int base) {
  if (base < 2 || base > 36) base = 10;
  std::array<char, 70> buffer;
  std::to_chars_result end{};
  if (form == Form::U64) end = std::to_chars(buffer.data(), buffer.data() + buffer.size(), static_cast<std::uint64_t>(value), base);
  else if (base == 10) end = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  else end = std::to_chars(buffer.data(), buffer.data() + buffer.size(), form == Form::I64 ? static_cast<std::uint64_t>(value) : static_cast<std::uint32_t>(value), base);
  std::string text(buffer.data(), end.ptr);
  for (char &c : text)
    if (c >= 'a') c = static_cast<char>(c - 'a' + 'A');
  return text;
}

std::string printed(double value, int digits) {
  if (std::isnan(value)) return "nan";
  if (std::isinf(value)) return value < 0 ? "-inf" : "inf";
  if (std::fabs(value) > 4294967040.0) return "ovf"; // too large for the function of Arduino
  digits = std::clamp(digits, 0, 20);
  std::string text = value < 0 ? "-" : "";
  double rest = std::fabs(value) + 0.5 * std::pow(10.0, -digits);
  const auto whole = static_cast<std::uint64_t>(rest);
  text += std::to_string(whole);
  rest -= static_cast<double>(whole);
  if (digits > 0) text += '.';
  for (; digits > 0; --digits) {
    rest *= 10;
    const int digit = std::min(9, static_cast<int>(rest));
    text += static_cast<char>('0' + digit);
    rest -= digit;
  }
  return text;
}

std::string formatted(std::string_view format, std::string_view kinds, std::span<const Cell> values,
                      const std::function<std::string(std::uint32_t)> &read, const std::function<void(std::string)> &complain) {
  constexpr int kMaxWidth = 1000;
  std::string result;
  std::size_t next = 0;
  const auto wholeValue = [&](std::string_view what) -> std::int64_t {
    if (next >= values.size()) return complain("printf: there is no value for " + std::string(what) + "."), 0;
    const char kind = kinds[next];
    const Cell cell = values[next++];
    if (kind != 'd') return cell.whole;
    complain("printf: " + std::string(what) + " is for whole numbers, but the value is a float. Use %f.");
    return std::isfinite(cell.real) && std::fabs(cell.real) < 9e18 ? static_cast<std::int64_t>(cell.real) : 0;
  };
  for (std::size_t i = 0; i < format.size(); ++i) {
    if (format[i] != '%') {
      result += format[i];
      continue;
    }
    const std::size_t start = i++;
    std::string flags;
    while (i < format.size() && std::string_view("-+ #0").find(format[i]) != std::string_view::npos) {
      if (flags.find(format[i]) == std::string::npos) flags += format[i];
      ++i;
    }
    const auto number = [&](std::string_view what) {
      int n = 0;
      if (i < format.size() && format[i] == '*') return ++i, static_cast<int>(std::clamp<std::int64_t>(wholeValue(what), -kMaxWidth, kMaxWidth));
      for (; i < format.size() && isDigit(format[i]); ++i) n = std::min(kMaxWidth, n * 10 + (format[i] - '0'));
      return n;
    };
    int width = number("*");
    if (width < 0) width = -width, flags += '-';
    int precision = -1;
    if (i < format.size() && format[i] == '.') ++i, precision = number("*");
    precision = std::min(precision, 300);
    int longs = 0, halves = 0;
    for (; i < format.size() && std::string_view("hlzjtL").find(format[i]) != std::string_view::npos; ++i) longs += format[i] == 'l' || format[i] == 'j', halves += format[i] == 'h';
    if (i >= format.size()) {
      complain("printf: a letter is missing after %. To show a %, write %%.");
      break;
    }
    const char type = format[i];
    const std::string what(format.substr(start, i - start + 1));
    std::string shape = "%" + flags + (width ? std::to_string(width) : "") + (precision >= 0 ? "." + std::to_string(precision) : "");
    switch (type) {
    case '%': result += '%'; break;
    case 'd':
    case 'i':
    case 'u':
    case 'x':
    case 'X':
    case 'o': {
      std::int64_t v = wholeValue(what);
      const bool isSigned = type == 'd' || type == 'i';
      if (longs < 2) {
        v = isSigned ? static_cast<std::int64_t>(static_cast<std::int32_t>(v)) : static_cast<std::int64_t>(static_cast<std::uint32_t>(v));
        if (halves == 1) v = isSigned ? static_cast<std::int64_t>(static_cast<std::int16_t>(v)) : static_cast<std::int64_t>(static_cast<std::uint16_t>(v));
        if (halves > 1) v = isSigned ? static_cast<std::int64_t>(static_cast<std::int8_t>(v)) : static_cast<std::int64_t>(static_cast<std::uint8_t>(v));
      }
      if (isSigned) result += withFormat(shape + "lld", static_cast<long long>(v));
      else result += withFormat(shape + "ll" + type, static_cast<unsigned long long>(v));
      break;
    }
    case 'p': result += "0x" + withFormat("%llx", static_cast<unsigned long long>(static_cast<std::uint32_t>(wholeValue(what)))); break;
    case 'c': {
      std::string c(1, static_cast<char>(wholeValue(what)));
      if (static_cast<int>(c.size()) < width) flags.find('-') != std::string::npos ? c.append(static_cast<std::size_t>(width) - 1, ' ') : c.insert(0, static_cast<std::size_t>(width) - 1, ' ');
      result += c;
      break;
    }
    case 'f':
    case 'F':
    case 'e':
    case 'E':
    case 'g':
    case 'G': {
      double v = 0;
      if (next >= values.size()) {
        complain("printf: there is no value for " + what + ".");
      } else if (kinds[next] == 'd') {
        v = values[next++].real;
      } else {
        complain("printf: " + what + " is for floats, but the value is a whole number. Use %d.");
        v = static_cast<double>(values[next++].whole);
      }
      std::string text = withFormat(shape + type, v);
      // Independent of the language of the computer.
      if (const std::string point = std::localeconv()->decimal_point; point != ".")
        if (const std::size_t at = text.find(point); at != std::string::npos) text.replace(at, point.size(), ".");
      result += text;
      break;
    }
    case 's': {
      std::string text;
      if (next >= values.size()) complain("printf: there is no value for " + what + ".");
      else if (kinds[next] == 's') text = read(static_cast<std::uint32_t>(values[next++].whole));
      else complain("printf: " + what + " is for texts, but the value is a number."), ++next;
      if (precision >= 0) text.resize(std::min(text.size(), static_cast<std::size_t>(precision)));
      if (text.size() < static_cast<std::size_t>(width)) {
        const std::size_t spaces = static_cast<std::size_t>(width) - text.size();
        flags.find('-') != std::string::npos ? text.append(spaces, ' ') : text.insert(0, spaces, ' ');
      }
      result += text;
      break;
    }
    default: complain("printf: " + what + " is unknown."); result += what;
    }
    if (result.size() > 100'000) break;
  }
  if (next < values.size()) complain("printf: there are more values than places with % in the text.");
  return result;
}

std::int64_t wholeIn(std::string_view text) {
  text = withoutSpaces(text);
  const bool negative = text.starts_with('-');
  if (negative || text.starts_with('+')) text.remove_prefix(1);
  std::int64_t value = 0;
  for (std::size_t i = 0; i < text.size() && isDigit(text[i]); ++i) value = std::min<std::int64_t>(value * 10 + (text[i] - '0'), INT64_C(1) << 40);
  return std::clamp<std::int64_t>(negative ? -value : value, INT32_MIN, INT32_MAX);
}

double realIn(std::string_view text) {
  text = withoutSpaces(text);
  if (text.starts_with('+')) text.remove_prefix(1);
  double value = 0;
  if (std::from_chars(text.data(), text.data() + text.size(), value).ec != std::errc()) return 0;
  return value;
}

} // namespace mcu
