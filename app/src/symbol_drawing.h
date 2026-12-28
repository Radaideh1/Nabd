// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "symbols.h"

// Shared by the files that draw symbols. All lengths are in grid steps.
namespace app {

inline constexpr io::Point kLeft{-1, 0}, kRight{1, 0}, kDown{0, 1}, kUp{0, -1};

void line(QPainter &g, double x1, double y1, double x2, double y2);
// UTF-8 text, upright for any rotation of the component, given in quarter turns.
void drawText(QPainter &g, const char *text, QPointF center, int rotation, int size = 20, bool overline = false);

// One symbol for each of core::chips(), in palette order.
void addChipSymbols(std::vector<Symbol> &all);
// One for each of analog::partTypes(), with those below.
void addAnalogSymbols(std::vector<Symbol> &all);
void addSwitchSymbols(std::vector<Symbol> &all, const char *category);
void addAnalogChipSymbols(std::vector<Symbol> &all);
void addBoardSymbols(std::vector<Symbol> &all);
void addSensorSymbols(std::vector<Symbol> &all);
void addOutputSymbols(std::vector<Symbol> &all);

} // namespace app
