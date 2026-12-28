// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>

namespace devices {

// What an LCD shows for a code: eight rows with five dots, the left one is 16.
std::array<std::uint8_t, 8> letterOf(std::uint8_t code);

} // namespace devices
