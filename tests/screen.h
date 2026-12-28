// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "devices/device.h"
#include "devices/letters.h"

#include <string>

// What can be read on a display, for tests.
namespace test {

inline int dot(const devices::Picture &p, int x, int y) { return p.dots.at(static_cast<std::size_t>(y * p.width + x)); }
// Reads the letters of an LCD from their dots. A ? is none of ASCII.
inline std::string lines(const devices::Picture &p) {
  std::string all;
  for (int row = 0; row < p.height / 8; ++row, all += '|')
    for (int column = 0; column < p.width / 5; ++column) {
      char found = '?';
      for (int code = 0x7E; code >= 0x20; --code) {
        const auto rows = devices::letterOf(static_cast<std::uint8_t>(code));
        bool same = true;
        for (int y = 0; y < 8; ++y)
          for (int x = 0; x < 5; ++x) same = same && dot(p, column * 5 + x, row * 8 + y) == (rows[static_cast<std::size_t>(y)] >> (4 - x) & 1);
        if (same) found = static_cast<char>(code);
      }
      all += found;
    }
  return all;
}

} // namespace test
