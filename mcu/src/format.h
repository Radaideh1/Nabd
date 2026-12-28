// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "code.h"

#include <functional>
#include <span>
#include <string>
#include <string_view>

namespace mcu {

// As Serial.print() writes them.
std::string printed(std::int64_t value, Form form, int base);
std::string printed(double value, int digits);

// printf(). `kinds` has a letter for each value: i u l L whole with 32 and 64 bits,
// d real, s text, p pointer. `read` gives the text at an address, `complain` gets
// what does not fit together.
std::string formatted(std::string_view format, std::string_view kinds, std::span<const Cell> values,
                      const std::function<std::string(std::uint32_t)> &read, const std::function<void(std::string)> &complain);

// The number at the start of a text; 0 if there is none.
std::int64_t wholeIn(std::string_view text);
double realIn(std::string_view text);

} // namespace mcu
