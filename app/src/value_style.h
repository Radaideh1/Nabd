// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/logic.h"

#include <QPen>

#include <optional>

class QPalette;

namespace app {

// How a signal value looks: always a color together with a line pattern, so
// that nobody has to tell values apart by color alone.
//   0 thin line, 1 thick line, Z dotted, X dashed
// Without a value (nothing is simulated) the line is plain.
QPen valuePen(std::optional<core::Logic> value, const QPalette &palette);
// Behind wires that keep changing.
// Fill of an LED that is on, bright in both themes.
QColor litColor();
QColor unstableColor(const QPalette &palette);

QString valueName(core::Logic value); // "0", "1", "Z" or "X"
QString valueDescription(core::Logic value);

} // namespace app
