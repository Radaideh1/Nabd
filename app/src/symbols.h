// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "devices/device.h"
#include "io/document.h"
#include "net/mqtt.h"

#include <QPainter>
#include <QString>

#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace app {

// Looks of the component types. A type of core::Registry becomes usable in the
// editor by adding one entry in symbols.cpp, or in chip_symbols.cpp for a chip.
// Those of analog::partTypes() are in analog_symbols.cpp, device_symbols.cpp,
// board_symbols.cpp, module_symbols.cpp, display_symbols.cpp, motor_symbols.cpp and network_symbols.cpp.

struct SymbolColors {
  QColor line = {};
  QColor fill = {};
};

struct SymbolState {
  int rotation = 0; // only needed to keep text upright
  // Position of a switch or button, or the value at the pin of an LED.
  std::optional<core::Logic> value = {};
  QColor lit = {}; // fill of an LED or button that is on
  std::span<const core::Logic> pins = {}; // values, or empty while not simulated
  std::span<const unsigned> numbers = {}; // chosen on a key pad or on each slider
  std::string reading = {};               // of a meter or motor, UTF-8
  double load = 0;                   // of an LED: 1 is the most it stands
  std::span<const double> values = {};    // of the parameters of an analog part
  std::string chosen = {};           // what the sliders of a sensor stand for, one in a line, UTF-8
  bool moved = false;                // the contacts of a relay, or a fuse that melted
  double turn = 0;                   // degrees, of a motor
  std::span<const double> currents = {}; // into each pin, the average since the last frame
  double light = 0;                  // of the LED on a board or module
  const devices::Picture *picture = nullptr; // of a display that has power
  const std::map<std::string, std::string> *texts = nullptr; // see io::Component::texts
  const net::Widget *widget = nullptr; // of a part of the dashboard, while simulated
  double now = 0;                    // for its curve
};

// A key of a key pad, or where one of the sliders is to stand, in percent.
struct Choice {
  unsigned number = 0;
  std::size_t slider = 0;
  bool again = false; // chosen once more, it goes back to 0
  int by = 0;         // not a place, but so much on from where it stands, around and around
};

struct PinShape {
  io::Point position = {};  // relative to the component, not rotated
  io::Point direction = {}; // unit step that leads away from the body
};

struct Symbol {
  const char *type; // id in core::Registry or of an analog::PartType
  const char *name;
  const char *category;
  const char *keywords; // extra words for the search
  bool variableInputs;
  std::vector<PinShape> (*pins)(const core::Params &); // order as in core
  QRectF (*body)(const core::Params &);                // in grid steps
  void (*draw)(QPainter &, const core::Params &, const SymbolColors &, const SymbolState &); // in grid steps
  // For the palette, about 7 by 5 grid steps. Null: use draw().
  void (*icon)(QPainter &, const SymbolColors &) = nullptr;
  // For parts with a number to choose: the one at a point of the symbol.
  std::optional<Choice> (*numberAt)(QPointF) = nullptr;
  // For a switch that is only a part of the symbol: whether a point is on it.
  bool (*toggleAt)(QPointF) = nullptr;
  bool showsLoad = false; // whether draw() uses SymbolState::load
};

const std::vector<Symbol> &symbols();              // in palette order
// Chips of a usual course in digital logic, in the order they are taught. The
// palette shows them once more in a group of their own.
std::span<const char *const> labKit();
const Symbol *findSymbol(const std::string &type); // null if unknown

// What the palette offers: a type and, for gates, the number of inputs.
// Written as text, for example "led", "and" or "and:3".
struct Variant {
  const Symbol *symbol = nullptr; // null if the text names no component
  core::Params params = {};
};
Variant findVariant(const std::string &text);

// Line width of symbols and wires, in grid steps.
inline constexpr double kLineWidth = 0.18;

} // namespace app
