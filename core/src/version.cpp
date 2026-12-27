// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/version.h"

namespace core {

std::string_view version() noexcept { return CORE_VERSION; }

} // namespace core
