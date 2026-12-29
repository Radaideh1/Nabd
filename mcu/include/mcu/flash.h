// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace mcu {

// The part of the flash memory where a program keeps values with names, for its next
// start: that of Preferences.h and EEPROM.h.
struct Flash {
  // Numbered as in Preferences.h.
  enum class Kind : std::uint8_t { I8, U8, I16, U16, I32, U32, I64, U64, Text, Bytes };
  struct Value {
    Kind kind = Kind::Bytes;
    std::vector<std::uint8_t> bytes = {}; // of a number the lowest first; a text without the 0 at its end
    bool operator==(const Value &) const = default;
  };
  using Space = std::map<std::string, Value>;
  std::map<std::string, Space> spaces = {};
  bool operator==(const Flash &) const = default;

  static constexpr std::size_t kEntries = 504;     // each has 32 bytes
  static constexpr std::size_t kLongestName = 15;  // of a value or of a space
  std::size_t used() const;                        // entries
  static std::size_t entriesOf(const Value &value);

  // For a project file. Damaged bytes give an empty one.
  std::vector<std::uint8_t> bytes() const;
  static Flash from(std::span<const std::uint8_t> bytes);
};

} // namespace mcu
