// SPDX-License-Identifier: GPL-3.0-or-later
#include "symbols.h"

#include "core/basic_components.h"

#include <QPainterPath>
#include <QTransform>

#include <algorithm>
#include <cmath>

namespace app {
namespace {

using core::Params;
using io::Point;

constexpr Point kLeft{-1, 0}, kRight{1, 0}, kDown{0, 1}, kUp{0, -1};

int inputY(const Params &p, std::uint32_t i) {
  return 2 * static_cast<int>(i) - (static_cast<int>(p.inputs) - 1);
}

std::vector<PinShape> gatePins(const Params &p) {
  std::vector<PinShape> pins;
  for (std::uint32_t i = 0; i < p.inputs; ++i) pins.push_back({{-3, inputY(p, i)}, kLeft});
  pins.push_back({{3, 0}, kRight});
  return pins;
}
std::vector<PinShape> singlePins(const Params &) { return {{{-3, 0}, kLeft}, {{3, 0}, kRight}}; }
std::vector<PinShape> tristatePins(const Params &) {
  return {{{-3, 0}, kLeft}, {{0, 2}, kDown}, {{3, 0}, kRight}};
}
std::vector<PinShape> sourcePins(const Params &) { return {{{2, 0}, kRight}}; }
std::vector<PinShape> ledPins(const Params &) { return {{{-2, 0}, kLeft}}; }

// Boxes with memory: inputs on the left, Q and not Q on the right. Flip-flops
// also have set on top and reset at the bottom.
std::vector<PinShape> latchPins(const Params &) {
  return {{{-4, -2}, kLeft}, {{-4, 2}, kLeft}, {{4, -2}, kRight}, {{4, 2}, kRight}};
}
std::vector<PinShape> flipFlopPins(const Params &) {
  return {{{-4, -2}, kLeft}, {{-4, 2}, kLeft}, {{0, -4}, kUp}, {{0, 4}, kDown}, {{4, -2}, kRight}, {{4, 2}, kRight}};
}
std::vector<PinShape> jkPins(const Params &) {
  return {{{-4, -2}, kLeft}, {{-4, 0}, kLeft}, {{-4, 2}, kLeft}, {{0, -4}, kUp}, {{0, 4}, kDown}, {{4, -2}, kRight}, {{4, 2}, kRight}};
}
QRectF boxBody(const Params &) { return {-3, -3, 6, 6}; }

QRectF gateBody(const Params &p) {
  const double half = std::max(2.0, static_cast<double>(p.inputs));
  return {-2.2, -half, 4.4, 2 * half};
}
QRectF singleBody(const Params &) { return {-1.7, -1.5, 3.4, 3}; }
QRectF sourceBody(const Params &) { return {-2, -1.2, 3.2, 2.4}; }
QRectF ledBody(const Params &) { return {-1.4, -1.4, 2.8, 2.8}; }

void line(QPainter &g, double x1, double y1, double x2, double y2) {
  g.drawLine(QPointF(x1, y1), QPointF(x2, y2));
}

enum class Shape { And, Or, Xor };

template <Shape S, bool Inverted>
void drawGate(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &) {
  const double tip = Inverted ? 1.5 : 2.0;
  for (std::uint32_t i = 0; i < p.inputs; ++i) {
    const double y = inputY(p, i);
    line(g, -3, y, std::abs(y) < 2 ? -1.2 : -2, y);
  }
  line(g, tip, 0, 3, 0);
  // More inputs than fit on the body: a bar carries them.
  const double reach = inputY(p, p.inputs - 1);
  if (reach > 2) {
    line(g, -2, -reach, -2, -2);
    line(g, -2, 2, -2, reach);
  }

  QPainterPath body;
  if constexpr (S == Shape::And) {
    body.moveTo(-2, -2);
    body.lineTo(tip - 2, -2);
    body.arcTo(QRectF(tip - 4, -2, 4, 4), 90, -180);
    body.lineTo(-2, 2);
  } else {
    body.moveTo(-2, -2);
    body.quadTo(0.6, -2, tip, 0);
    body.quadTo(0.6, 2, -2, 2);
    body.quadTo(-1, 0, -2, -2);
  }
  body.closeSubpath();
  g.setBrush(colors.fill);
  g.drawPath(body);
  if constexpr (S == Shape::Xor) {
    QPainterPath back;
    back.moveTo(-2.5, -2);
    back.quadTo(-1.5, 0, -2.5, 2);
    g.setBrush(Qt::NoBrush);
    g.drawPath(back);
    g.setBrush(colors.fill);
  }
  if (Inverted) g.drawEllipse(QPointF(tip + 0.35, 0), 0.35, 0.35);
}

template <bool Inverted>
void drawTriangle(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) {
  const double tip = Inverted ? 1.0 : 1.5;
  line(g, -3, 0, -1.5, 0);
  line(g, tip, 0, 3, 0);
  g.setBrush(colors.fill);
  g.drawPolygon(QPolygonF({{-1.5, -1.5}, {tip, 0}, {-1.5, 1.5}}));
  if (Inverted) g.drawEllipse(QPointF(tip + 0.35, 0), 0.35, 0.35);
}

void drawTristate(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  line(g, 0, 2, 0, 0.7);
  drawTriangle<false>(g, p, colors, state);
}

void sourceBox(QPainter &g, const SymbolColors &colors) {
  line(g, 1, 0, 2, 0);
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-2, -1.2, 3, 2.4), 0.3, 0.3);
}

void drawSwitch(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  sourceBox(g, colors);
  // A slider: left is 0, right is 1.
  g.drawRoundedRect(QRectF(-1.5, -0.55, 2, 1.1), 0.55, 0.55);
  g.setBrush(colors.line);
  g.drawEllipse(QPointF(state.value.value_or(p.initial) == core::Logic::One ? -0.05 : -0.95, 0), 0.3, 0.3);
}

void drawButton(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  sourceBox(g, colors);
  g.drawEllipse(QPointF(-0.5, 0), 0.8, 0.8);
  const bool pressed = state.value == core::Logic::One;
  if (pressed) g.setBrush(state.lit);
  g.drawEllipse(QPointF(-0.5, 0), pressed ? 0.6 : 0.45, pressed ? 0.6 : 0.45);
}

void drawClock(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) {
  sourceBox(g, colors);
  g.drawPolyline(QPolygonF({{-1.6, 0.5}, {-1.1, 0.5}, {-1.1, -0.5}, {-0.5, -0.5}, {-0.5, 0.5}, {0.1, 0.5}, {0.1, -0.5}, {0.6, -0.5}}));
}

void drawText(QPainter &g, const char *text, QPointF center, int rotation, int size = 20, bool overline = false) {
  g.save();
  g.translate(center);
  g.rotate(-90 * rotation);
  QFont font = g.font();
  font.setOverline(overline);
  font.setPixelSize(size); // drawn at a tenth of the size: tiny fonts are inexact
  g.setFont(font);
  g.scale(0.1, 0.1);
  g.drawText(QRectF(-15, -15, 30, 30), Qt::AlignCenter, QString::fromLatin1(text));
  g.restore();
}

enum class Memory { SrLatch, DLatch, D, Jk, T };

template <Memory M>
void drawMemory(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  constexpr bool clocked = M == Memory::D || M == Memory::Jk || M == Memory::T;
  for (const PinShape &pin : M == Memory::Jk ? jkPins(p) : clocked ? flipFlopPins(p) : latchPins(p)) {
    const Point end = pin.position - pin.direction;
    line(g, pin.position.x, pin.position.y, end.x, end.y);
  }
  g.setBrush(colors.fill);
  g.drawRect(boxBody(p));
  const auto name = [&](const char *text, double x, double y, bool overline = false) {
    drawText(g, text, {x, y}, state.rotation, 15, overline);
  };
  name("Q", 2.1, -2);
  name("Q", 2.1, 2, true); // not Q
  if constexpr (M == Memory::SrLatch) name("S", -2.2, -2), name("R", -2.2, 2);
  if constexpr (M == Memory::DLatch) name("D", -2.2, -2), name("E", -2.2, 2);
  if constexpr (M == Memory::D) name("D", -2.2, -2);
  if constexpr (M == Memory::T) name("T", -2.2, -2);
  if constexpr (M == Memory::Jk) name("J", -2.2, -2), name("K", -2.2, 2);
  if constexpr (clocked) {
    name("S", 0, -2.1);
    name("R", 0, 2.1);
    const double y = M == Memory::Jk ? 0 : 2; // the usual mark for "on the edge"
    g.drawPolyline(QPolygonF({{-3, y - 0.6}, {-2, y}, {-3, y + 0.6}}));
  }
}

template <bool One>
void drawConstant(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  sourceBox(g, colors);
  drawText(g, One ? "1" : "0", {-0.5, 0}, state.rotation);
}

void drawLed(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  line(g, -2, 0, -1, 0);
  g.setBrush(colors.fill);
  if (state.value == core::Logic::One) g.setBrush(state.lit);
  g.drawEllipse(QPointF(0, 0), 1, 1);
  if (state.value == core::Logic::One) {
    // Rays, so that "on" does not depend on the color.
    for (int i = 0; i < 8; ++i) {
      if (i == 4) continue; // the pin is there
      const QTransform turn = QTransform().rotate(45 * i);
      g.drawLine(turn.map(QPointF(1.35, 0)), turn.map(QPointF(1.8, 0)));
    }
  } else if (state.value && *state.value != core::Logic::Zero) {
    drawText(g, "?", {0, 0}, state.rotation); // Z or X
  } else {
    g.drawArc(QRectF(-0.6, -0.6, 1.2, 1.2), 100 * 16, 70 * 16); // reflection
  }
}

} // namespace

const std::vector<Symbol> &symbols() {
  static const char *const in = QT_TRANSLATE_NOOP("Symbols", "Inputs");
  static const char *const out = QT_TRANSLATE_NOOP("Symbols", "Outputs");
  static const char *const gates = QT_TRANSLATE_NOOP("Symbols", "Gates");
  static const char *const buffers = QT_TRANSLATE_NOOP("Symbols", "Buffers");
  static const char *const memory = QT_TRANSLATE_NOOP("Symbols", "Memory");
  static const std::vector<Symbol> all = {
      {"switch", "Switch", in, "input toggle", false, sourcePins, sourceBody, drawSwitch},
      {"button", "Push button", in, "input press", false, sourcePins, sourceBody, drawButton},
      {"clock", "Clock", in, "input oscillator pulse", false, sourcePins, sourceBody, drawClock},
      {"const0", "Constant 0", in, "input low ground zero", false, sourcePins, sourceBody, drawConstant<false>},
      {"const1", "Constant 1", in, "input high power one", false, sourcePins, sourceBody, drawConstant<true>},
      {"led", "LED", out, "output light lamp", false, ledPins, ledBody, drawLed},
      {"and", "AND", gates, "gate", true, gatePins, gateBody, drawGate<Shape::And, false>},
      {"or", "OR", gates, "gate", true, gatePins, gateBody, drawGate<Shape::Or, false>},
      {"not", "NOT", gates, "gate inverter", false, singlePins, singleBody, drawTriangle<true>},
      {"nand", "NAND", gates, "gate", true, gatePins, gateBody, drawGate<Shape::And, true>},
      {"nor", "NOR", gates, "gate", true, gatePins, gateBody, drawGate<Shape::Or, true>},
      {"xor", "XOR", gates, "gate exclusive", true, gatePins, gateBody, drawGate<Shape::Xor, false>},
      {"xnor", "XNOR", gates, "gate exclusive", true, gatePins, gateBody, drawGate<Shape::Xor, true>},
      {"buffer", "Buffer", buffers, "gate driver", false, singlePins, singleBody, drawTriangle<false>},
      {"tristate", "Tri-state buffer", buffers, "gate driver bus enable three", false, tristatePins, singleBody, drawTristate},
      {"srlatch", "SR latch", memory, "set reset bit store", false, latchPins, boxBody, drawMemory<Memory::SrLatch>},
      {"dlatch", "D latch", memory, "data enable bit store", false, latchPins, boxBody, drawMemory<Memory::DLatch>},
      {"dff", "D flip-flop", memory, "data clock edge register bit store", false, flipFlopPins, boxBody, drawMemory<Memory::D>},
      {"jkff", "JK flip-flop", memory, "clock edge toggle bit store", false, jkPins, boxBody, drawMemory<Memory::Jk>},
      {"tff", "T flip-flop", memory, "clock edge toggle counter bit store", false, flipFlopPins, boxBody, drawMemory<Memory::T>},
  };
  return all;
}

const Symbol *findSymbol(const std::string &type) {
  for (const Symbol &s : symbols())
    if (type == s.type) return &s;
  return nullptr;
}

Variant findVariant(const std::string &text) {
  const std::size_t colon = text.find(':');
  Variant variant{findSymbol(text.substr(0, colon)), {}};
  if (colon == std::string::npos || !variant.symbol) return variant;
  const std::string number = text.substr(colon + 1);
  const int inputs = number.size() == 1 ? number[0] - '0' : 0;
  if (!variant.symbol->variableInputs || inputs < static_cast<int>(core::kMinGateInputs) || inputs > static_cast<int>(core::kMaxGateInputs))
    return {};
  variant.params.inputs = static_cast<std::uint32_t>(inputs);
  return variant;
}

const std::vector<WideGates> &wideGates() {
  static const std::vector<WideGates> all = {
      {QT_TRANSLATE_NOOP("Symbols", "Gates with 3 inputs"), 3},
      {QT_TRANSLATE_NOOP("Symbols", "Gates with 4 inputs"), 4},
      {QT_TRANSLATE_NOOP("Symbols", "Gates with 6 inputs"), 6},
      {QT_TRANSLATE_NOOP("Symbols", "Gates with 8 inputs"), 8},
  };
  return all;
}

} // namespace app
