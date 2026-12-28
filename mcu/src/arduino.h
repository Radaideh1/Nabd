// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

namespace mcu {

// Our own libraries for programs. They are Arduino programs, too: the files in
// mcu/arduino, which the build puts into the program.
std::optional<std::string_view> arduinoSource(std::string_view header); // empty if there is none

// The library that a name of a program belongs to, such as DHT.h, or empty.
std::string_view headerOf(std::string_view name);

} // namespace mcu
