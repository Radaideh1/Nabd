// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "symbols.h"

// Shared by the files that draw symbols. All lengths are in grid steps.
namespace app {

inline constexpr io::Point kLeft{-1, 0}, kRight{1, 0}, kDown{0, 1}, kUp{0, -1};

void line(QPainter &g, double x1, double y1, double x2, double y2);
// UTF-8 text, upright for any rotation of the component, given in quarter turns.
void drawText(QPainter &g, const char *text, QPointF center, int rotation, int size = 20, bool overline = false);

inline constexpr double kThin = 0.12; // for lines inside a symbol
// For words: on a symbol that stands upright they run along it, so that they
// do not cover each other.
inline int along(const SymbolState &state) { return state.rotation + state.rotation % 2; }

// Of a module: on while it has its supply.
void drawPowerLight(QPainter &g, QPointF center, const SymbolState &state);

// A line with a knob, and what it stands for below.
unsigned percentOf(const core::Params &p, const SymbolState &state, std::size_t slider = 0);
void drawSlider(QPainter &g, const core::Params &p, const SymbolColors &colors, const SymbolState &state, QPointF center, std::size_t slider = 0);
// Only near the line, so that a click on the symbol can also just select it.
std::optional<Choice> sliderAt(QPointF at, QPointF center, std::size_t slider = 0);

// One symbol for each of core::chips(), in palette order.
void addChipSymbols(std::vector<Symbol> &all);
// One for each of analog::partTypes(), with those below.
void addAnalogSymbols(std::vector<Symbol> &all);
void addSwitchSymbols(std::vector<Symbol> &all, const char *category);
void addAnalogChipSymbols(std::vector<Symbol> &all);
void addBoardSymbols(std::vector<Symbol> &all);
void addModuleSymbols(std::vector<Symbol> &all);
// In the group that the modules of their kind are in.
Symbol loadCellSymbol(const char *group);
Symbol encoderSymbol(const char *group);
Symbol anemometerSymbol(const char *group);
Symbol rainGaugeSymbol(const char *group);
void addDisplaySymbols(std::vector<Symbol> &all);
void addMotorSymbols(std::vector<Symbol> &all);
void addNetworkSymbols(std::vector<Symbol> &all);
void addSensorSymbols(std::vector<Symbol> &all);
void addOutputSymbols(std::vector<Symbol> &all);

} // namespace app
