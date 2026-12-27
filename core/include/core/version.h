// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace core {

// Version of the engine, as set in the top-level CMakeLists.txt.
std::string_view version() noexcept;

} // namespace core
