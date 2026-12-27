// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace app {

enum class Theme { System, Light, Dark };

// Changes the whole program at once.
void applyTheme(Theme theme);

// The user's choice, kept between runs.
Theme savedTheme();
void saveTheme(Theme theme);

} // namespace app
