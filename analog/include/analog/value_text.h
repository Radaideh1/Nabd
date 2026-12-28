// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace analog {

// Reads a value as it is written on a drawing: "10k", "4.7 u", "4,7u", "4k7",
// "12V", "1e3". The unit may be left out. "m" is milli and "M" or "meg" is
// mega. Empty if the text is anything else.
std::optional<double> parseValue(std::string_view text, std::string_view unit);

// "10 kΩ", UTF-8, with up to six digits and without needless zeros.
std::string formatValue(double value, std::string_view unit);
// "4.500 V": always four digits, for meters.
std::string formatReading(double value, std::string_view unit);
// "3160 lx": three digits that count, and never a prefix.
std::string formatPlain(double value, std::string_view unit);

} // namespace analog
