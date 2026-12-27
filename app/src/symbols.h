// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "io/document.h"

#include <QPainter>
#include <QString>

#include <vector>

namespace app {

// Looks of the component types. A type of core::Registry becomes usable in the
// editor by adding one entry in symbols.cpp.

struct SymbolColors {
  QColor line;
  QColor fill;
};

struct PinShape {
  io::Point position;  // relative to the component, not rotated
  io::Point direction; // unit step that leads away from the body
};

struct Symbol {
  const char *type; // id in core::Registry
  const char *name;
  const char *category;
  const char *keywords; // extra words for the search
  bool variableInputs;
  std::vector<PinShape> (*pins)(const core::Params &); // order as in core
  QRectF (*body)(const core::Params &);                // in grid steps
  // Draws in grid steps. `rotation` is only needed to keep text upright.
  void (*draw)(QPainter &, const core::Params &, const SymbolColors &, int rotation);
};

const std::vector<Symbol> &symbols();              // in palette order
const Symbol *findSymbol(const std::string &type); // null if unknown

// Line width of symbols and wires, in grid steps.
inline constexpr double kLineWidth = 0.18;

} // namespace app
