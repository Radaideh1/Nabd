// SPDX-License-Identifier: GPL-3.0-or-later
#include "symbols.h"

#include "core/components.h"
#include "symbol_drawing.h"

#include <QPainterPath>
#include <QTransform>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

namespace app {
namespace {

using core::Params;
using io::Point;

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

enum class Shape { And, Or, Xor };

// x of the back of a gate. The one of OR and XOR is curved.
template <Shape S> double backOf([[maybe_unused]] double y) {
  double back = -2;
  if constexpr (S != Shape::And) {
    const double t = (2 - y) / 4;
    if (std::abs(y) < 2) back += 2 * t * (1 - t);
  }
  return back;
}

// `InvertedInputs` draws the gate as De Morgan's laws rewrite it.
template <Shape S, bool Inverted, bool InvertedInputs = false>
void drawGate(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &) {
  const double tip = Inverted ? 1.5 : 2.0;
  for (std::uint32_t i = 0; i < p.inputs; ++i) {
    const double y = inputY(p, i);
    line(g, -3, y, InvertedInputs ? backOf<S>(y) - 0.7 : std::abs(y) < 2 ? -1.2 : -2, y);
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
  if (InvertedInputs)
    for (std::uint32_t i = 0; i < p.inputs; ++i) g.drawEllipse(QPointF(backOf<S>(inputY(p, i)) - 0.35, inputY(p, i)), 0.35, 0.35);
}

template <bool Inverted, bool InvertedInput = false>
void drawTriangle(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) {
  const double tip = Inverted ? 1.0 : 1.5;
  line(g, -3, 0, InvertedInput ? -2.2 : -1.5, 0);
  line(g, tip, 0, 3, 0);
  g.setBrush(colors.fill);
  g.drawPolygon(QPolygonF({{-1.5, -1.5}, {tip, 0}, {-1.5, 1.5}}));
  if (Inverted) g.drawEllipse(QPointF(tip + 0.35, 0), 0.35, 0.35);
  if (InvertedInput) g.drawEllipse(QPointF(-1.85, 0), 0.35, 0.35);
}

template <bool ActiveLow> void drawTristate(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  line(g, 0, 2, 0, ActiveLow ? 1.45 : 0.75);
  drawTriangle<false>(g, p, colors, state);
  if (ActiveLow) g.drawEllipse(QPointF(0, 1.1), 0.35, 0.35);
}

// The usual mark for an open collector: a diamond on a line.
void openMark(QPainter &g, double x) {
  g.drawPolygon(QPolygonF({{x, -0.55}, {x + 0.5, -0.05}, {x, 0.45}, {x - 0.5, -0.05}}));
  line(g, x - 0.5, 0.65, x + 0.5, 0.65);
}
template <Shape S, bool Inverted> void drawOpenGate(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  drawGate<S, Inverted>(g, p, colors, state);
  openMark(g, -0.2);
}
void drawOpenInverter(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  drawTriangle<true>(g, p, colors, state);
  g.save();
  g.translate(-0.7, 0);
  g.scale(0.75, 0.75);
  openMark(g, 0);
  g.restore();
}

// A resistor to plus or to ground.
std::vector<PinShape> pullPins(const Params &) { return {{{0, 3}, kDown}}; }
std::vector<PinShape> pullDownPins(const Params &) { return {{{0, -3}, kUp}}; }
QRectF pullBody(const Params &) { return {-1, -2.6, 2, 5.2}; }
template <bool Up> void drawPull(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) {
  const double side = Up ? 1 : -1; // of the open pin
  line(g, 0, 3 * side, 0, 1.4 * side);
  line(g, 0, -1.4 * side, 0, -2.2 * side);
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-0.5, -1.4, 1, 2.8));
  if (Up) {
    line(g, -0.8, -2.2, 0.8, -2.2);
  } else {
    line(g, -0.9, 2.2, 0.9, 2.2);
    line(g, -0.45, 2.55, 0.45, 2.55);
  }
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

template <Memory M>
void memoryIcon(QPainter &g, const SymbolColors &colors) {
  constexpr bool clocked = M == Memory::D || M == Memory::Jk || M == Memory::T;
  for (const double y : {-1.2, 1.2}) line(g, -3, y, 3, y);
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-2.1, -2.2, 4.2, 4.4));
  if (clocked) g.drawPolyline(QPolygonF({{-2.1, 0.6}, {-1.2, 1.2}, {-2.1, 1.8}}));
  drawText(g, M == Memory::SrLatch ? "SR" : M == Memory::Jk ? "JK" : M == Memory::T ? "T" : "D", {0.1, clocked ? -0.3 : 0}, 0, 20);
}

// Boxes with a named pin for every signal. The pins are listed as in core: the
// inputs on the left and below, then the outputs on the right.
struct Block {
  const char *title; // null for a display
  std::array<const char *, 12> left, below, right; // each ends with null; a '/' marks an active-low pin
};
constexpr const char *kClockPin = ">";

constexpr Block kMux2{"MUX", {"I0", "I1"}, {"S"}, {"Y"}};
constexpr Block kMux4{"MUX", {"I0", "I1", "I2", "I3"}, {"S0", "S1"}, {"Y"}};
constexpr Block kDecoder2{"DEC", {"A0", "A1"}, {"E"}, {"Y0", "Y1", "Y2", "Y3"}};
constexpr Block kDecoder3{"DEC", {"A0", "A1", "A2"}, {"E"}, {"Y0", "Y1", "Y2", "Y3", "Y4", "Y5", "Y6", "Y7"}};
constexpr Block kSegmentDecoder{"7SEG", {"D0", "D1", "D2", "D3"}, {}, {"a", "b", "c", "d", "e", "f", "g"}};
constexpr Block kRegister{"REG", {"D0", "D1", "D2", "D3", kClockPin}, {"E", "R"}, {"Q0", "Q1", "Q2", "Q3"}};
constexpr Block kCounter{"CTR", {"E", kClockPin}, {"R"}, {"Q0", "Q1", "Q2", "Q3", "C"}};
constexpr Block kSequencer{"DATA", {kClockPin, "R"}, {}, {"Q0", "Q1", "Q2", "Q3", "Q4", "Q5", "Q6", "Q7"}};
constexpr Block kRom{"ROM", {"A0", "A1", "A2", "A3", "A4"}, {"/E"}, {"D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7"}};
constexpr Block kRam{"RAM", {"A0", "A1", "A2", "A3", "A4", "A5", "A6", "A7", "A8", "A9"}, {"/CS", "/WE", "/OE"}, {"D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7"}};
constexpr Block kAsciiDisplay{nullptr, {"D0", "D1", "D2", "D3", "D4", "D5", "D6"}, {}, {}};
constexpr Block kSegmentDisplayAnode{"", {"a", "b", "c", "d", "e", "f", "g"}, {}, {}}; // lit by 0
constexpr Block kSegmentDisplay{nullptr, {"a", "b", "c", "d", "e", "f", "g"}, {}, {}};
constexpr Block kHexDisplay{nullptr, {"D0", "D1", "D2", "D3"}, {}, {}};

int count(const std::array<const char *, 12> &names) {
  return static_cast<int>(std::find(names.begin(), names.end(), nullptr) - names.begin());
}
// Three names below need a row of their own.
int halfHeight(const Block &b) { return std::max({count(b.left), count(b.right), 3}) + (count(b.below) > 2 ? 1 : 0); }

template <const Block &B> QRectF blockBody(const Params &) {
  const double half = halfHeight(B);
  return {-4, -half, 8, 2 * half};
}

template <const Block &B> std::vector<PinShape> blockPins(const Params &) {
  std::vector<PinShape> pins;
  const auto place = [](int i, int n) { return 2 * i - (n - 1); };
  for (int i = 0, n = count(B.left); i < n; ++i) pins.push_back({{-5, place(i, n)}, kLeft});
  for (int i = 0, n = count(B.below); i < n; ++i) pins.push_back({{place(i, n), halfHeight(B) + 1}, kDown});
  for (int i = 0, n = count(B.right); i < n; ++i) pins.push_back({{5, place(i, n)}, kRight});
  return pins;
}

template <const Block &B>
void drawBlock(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRect(blockBody<B>(p));
  std::vector<const char *> names;
  for (const auto *side : {&B.left, &B.below, &B.right}) names.insert(names.end(), side->begin(), side->begin() + count(*side));
  const auto pins = blockPins<B>(p);
  for (std::size_t i = 0; i < pins.size(); ++i) {
    const Point end = pins[i].position - pins[i].direction;
    line(g, pins[i].position.x, pins[i].position.y, end.x, end.y);
    if (names[i] == kClockPin) g.drawPolyline(QPolygonF({{-4, end.y - 0.6}, {-3, static_cast<double>(end.y)}, {-4, end.y + 0.6}}));
    else drawText(g, names[i] + (*names[i] == '/'), QPointF(end.x - 0.95 * pins[i].direction.x, end.y - 0.85 * pins[i].direction.y), state.rotation, 12, *names[i] == '/');
  }
  if (B.title) drawText(g, B.title, {0, count(B.below) > 0 ? -0.6 : 0}, state.rotation, 14);
}

// Pins for both directions come first in the engine.
std::vector<PinShape> ramPins(const Params &p) {
  std::vector<PinShape> pins = blockPins<kRam>(p);
  std::rotate(pins.begin(), pins.end() - count(kRam.right), pins.end());
  return pins;
}

template <const Block &B> void blockIcon(QPainter &g, const SymbolColors &colors) {
  for (const double y : {-1.0, 1.0}) line(g, -3.4, y, 3.4, y);
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-2.5, -2, 5, 4));
  drawText(g, B.title, {0, 0}, 0, 16);
}

// Lit segments are filled, unknown ones hatched and dark ones faint.
void drawDigit(QPainter &g, const SymbolColors &colors, const QColor &lit, const std::array<std::optional<core::Logic>, 7> &segments, double size) {
  // Ends of the segments a to g on a digit of 2 by 4.
  static constexpr double kEnds[7][4] = {{-1, -2, 1, -2}, {1, -2, 1, 0}, {1, 0, 1, 2}, {-1, 2, 1, 2}, {-1, 0, -1, 2}, {-1, -2, -1, 0}, {-1, 0, 1, 0}};
  g.save();
  g.scale(size, size);
  QPen pen = g.pen();
  // Lit ones last, so that their outline is on top.
  for (const bool lights : {false, true})
    for (std::size_t i = 0; i < segments.size(); ++i) {
      if ((segments[i] == core::Logic::One) != lights) continue;
      const bool dark = !segments[i] || segments[i] == core::Logic::Zero;
      QColor edge = colors.line;
      if (dark) edge.setAlpha(70);
      pen.setColor(edge);
      pen.setWidthF(0.08);
      g.setPen(pen);
      g.setBrush(lights ? QBrush(lit) : dark ? QBrush(Qt::NoBrush) : QBrush(colors.line, Qt::Dense5Pattern));
      const auto &e = kEnds[i];
      const QPointF from(e[0], e[1]), to(e[2], e[3]), along = (to - from) / 2, across(along.y(), -along.x());
      constexpr double t = 0.22, gap = 0.06;
      const QPointF a = from + gap * along, b = to - gap * along;
      g.drawPolygon(QPolygonF({a, a + t * (along + across), b - t * (along - across), b, b - t * (along + across), a + t * (along - across)}));
    }
  g.restore();
}

template <const Block &B>
void drawDisplay(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  drawBlock<B>(g, p, colors, state);
  std::array<std::optional<core::Logic>, 7> segments;
  if (state.pins.size() == 7) {
    constexpr bool litByZero = &B == &kSegmentDisplayAnode;
    for (std::size_t i = 0; i < 7; ++i) segments[i] = litByZero ? core::invert(state.pins[i]) : core::asInput(state.pins[i]);
    if (litByZero) drawText(g, "CA", {3.2, halfHeight(B) - 0.8}, state.rotation, 9);
  } else if (state.pins.size() == 4) {
    unsigned digit = 0;
    bool known = true;
    for (std::size_t i = 0; i < 4; ++i) {
      known = known && core::asInput(state.pins[i]) != core::Logic::X;
      if (state.pins[i] == core::Logic::One) digit |= 1u << i;
    }
    for (std::size_t i = 0; i < 7; ++i) segments[i] = known ? core::fromBool((core::segmentsOf(digit) >> i & 1) != 0) : core::Logic::X;
  }
  g.translate(0.9, 0);
  g.rotate(-90 * state.rotation); // stays readable
  drawDigit(g, colors, state.lit, segments, 1.3);
}

void displayIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-1.9, -2.3, 3.8, 4.6));
  std::array<std::optional<core::Logic>, 7> two;
  for (std::size_t i = 0; i < 7; ++i) two[i] = core::fromBool((core::segmentsOf(2) >> i & 1) != 0);
  drawDigit(g, colors, colors.line, two, 0.85);
}

// The value of the seven bits as text; empty if a bit is unknown.
std::string asciiText(std::span<const core::Logic> pins) {
  unsigned code = 0;
  for (std::size_t i = 0; i < pins.size(); ++i) {
    if (core::asInput(pins[i]) == core::Logic::X) return {};
    if (pins[i] == core::Logic::One) code |= 1u << i;
  }
  if (code > 32 && code < 127) return {static_cast<char>(code)};
  static constexpr char kDigits[] = "0123456789ABCDEF";
  return {kDigits[code >> 4], kDigits[code & 15]}; // a control character or a space
}
void drawAscii(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  drawBlock<kAsciiDisplay>(g, p, colors, state);
  g.drawRect(QRectF(-1.6, -3, 5, 6));
  if (state.pins.empty()) return;
  const std::string text = asciiText(state.pins);
  drawText(g, text.empty() ? "?" : text.c_str(), {0.9, 0}, state.rotation, text.size() == 2 ? 16 : 44);
}
void asciiIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-1.9, -2.3, 3.8, 4.6));
  drawText(g, "A", {0, 0}, 0, 30);
}

// Shows its value as a letter: 0, 1, Z or X.
void drawLogicDisplay(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  line(g, -2, 0, -1.2, 0);
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-1.2, -1.2, 2.4, 2.4));
  static constexpr const char *kNames[] = {"0", "1", "Z", "X"};
  drawText(g, state.value ? kNames[static_cast<int>(*state.value)] : "L", {0, 0}, state.rotation, 20);
}

// Red on top, green below; a light that is on also has rays.
std::vector<PinShape> stoplightPins(const Params &) { return {{{-3, -3}, kLeft}, {{-3, 0}, kLeft}, {{-3, 3}, kLeft}}; }
QRectF stoplightBody(const Params &) { return {-2, -4.7, 4, 9.4}; }
void drawStoplight(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  for (const int y : {-3, 0, 3}) line(g, -3, y, -2, y);
  g.setBrush(colors.fill);
  g.drawRoundedRect(stoplightBody(p), 0.6, 0.6);
  static constexpr QRgb kColors[] = {0xFFE53935, 0xFFFDD835, 0xFF43A047};
  for (int i = 0; i < 3; ++i) {
    const QPointF center(0, 3 * (i - 1));
    const auto value = static_cast<std::size_t>(i) < state.pins.size() ? core::asInput(state.pins[static_cast<std::size_t>(i)]) : core::Logic::Zero;
    const bool on = value == core::Logic::One;
    g.setBrush(on ? QBrush(QColor(kColors[i])) : QBrush(Qt::NoBrush));
    g.drawEllipse(center, 0.95, 0.95);
    if (value == core::Logic::X) drawText(g, "?", center, state.rotation, 15);
    for (int ray = 0; on && ray < 8; ++ray) {
      const QTransform turn = QTransform().translate(center.x(), center.y()).rotate(45 * ray + 22.5);
      g.drawLine(turn.map(QPointF(1.15, 0)), turn.map(QPointF(1.4, 0)));
    }
  }
}

// Sixteen keys; the chosen one is filled.
std::vector<PinShape> keyPins(const Params &) { return {{{5, -3}, kRight}, {{5, -1}, kRight}, {{5, 1}, kRight}, {{5, 3}, kRight}}; }
QRectF keyBody(const Params &) { return {-4, -4, 8, 8}; }
QRectF keyArea(int key) { return {-3.7 + 1.45 * (key % 4), -3.5 + 1.8 * (key / 4), 1.25, 1.6}; }
constexpr const char *kKeyNames[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "A", "B", "C", "D", "E", "F"};
void drawKeyPad(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRect(keyBody(p));
  static constexpr const char *kPins[] = {"D0", "D1", "D2", "D3"};
  for (int i = 0; i < 4; ++i) {
    line(g, 5, 2 * i - 3, 4, 2 * i - 3);
    drawText(g, kPins[i], {3.05, 2.0 * i - 3}, state.rotation, 12);
  }
  const QPen pen = g.pen();
  const unsigned chosen = !state.numbers.empty() ? state.numbers[0] : p.data.empty() ? 0 : p.data[0];
  for (int key = 0; key < 16; ++key) {
    const bool on = static_cast<unsigned>(key) == chosen;
    g.setBrush(on ? colors.line : colors.fill);
    g.drawRoundedRect(keyArea(key), 0.2, 0.2);
    if (on) g.setPen(colors.fill);
    drawText(g, kKeyNames[key], keyArea(key).center(), state.rotation, 11);
    g.setPen(pen);
  }
}
std::optional<Choice> keyAt(QPointF at) {
  for (int key = 0; key < 16; ++key)
    if (keyArea(key).contains(at)) return Choice{static_cast<unsigned>(key)};
  return std::nullopt;
}
void keyIcon(QPainter &g, const SymbolColors &colors) {
  line(g, 2.2, 0, 3.3, 0);
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-2.2, -2.2, 4.4, 4.4));
  g.setBrush(colors.line);
  for (int i = 0; i < 9; ++i) g.drawRect(QRectF(-1.5 + 1.2 * (i % 3), -1.5 + 1.2 * (i / 3), 0.5, 0.5));
}

std::vector<PinShape> pulserPins(const Params &) { return {{{3, -1}, kRight}, {{3, 1}, kRight}}; }
QRectF pulserBody(const Params &) { return {-3, -2, 5, 4}; }
void drawPulser(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  line(g, 2, -1, 3, -1);
  line(g, 2, 1, 3, 1);
  g.setBrush(colors.fill);
  g.drawRoundedRect(pulserBody(p), 0.3, 0.3);
  g.drawEllipse(QPointF(-1.7, 0), 0.9, 0.9);
  const bool pressed = state.value == core::Logic::One;
  if (pressed) g.setBrush(state.lit);
  g.drawEllipse(QPointF(-1.7, 0), pressed ? 0.7 : 0.5, pressed ? 0.7 : 0.5);
  g.drawPolyline(QPolygonF({{-0.4, 0.6}, {-0.05, 0.6}, {-0.05, -0.6}, {0.55, -0.6}, {0.55, 0.6}, {0.9, 0.6}}));
  drawText(g, "Q", {1.45, -1}, state.rotation, 11);
  drawText(g, "Q", {1.45, 1}, state.rotation, 11, true);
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
  static const char *const open = QT_TRANSLATE_NOOP("Symbols", "Gates, open collector");
  static const char *const deMorgan = QT_TRANSLATE_NOOP("Symbols", "Gates, De Morgan symbols");
  static const char *const memory = QT_TRANSLATE_NOOP("Symbols", "Memory");
  static const char *const counters = QT_TRANSLATE_NOOP("Symbols", "Registers and counters");
  static const char *const storage = QT_TRANSLATE_NOOP("Symbols", "ROM and RAM");
  static const char *const selectors = QT_TRANSLATE_NOOP("Symbols", "Multiplexers and decoders");
  static const std::vector<Symbol> all = [] {
    std::vector<Symbol> list = {
      {"switch", "Switch", in, "input toggle", false, sourcePins, sourceBody, drawSwitch},
      {"button", "Push button", in, "input press", false, sourcePins, sourceBody, drawButton},
      {"clock", "Clock", in, "input oscillator pulse", false, sourcePins, sourceBody, drawClock},
      {"const0", "Constant 0", in, "input low ground zero", false, sourcePins, sourceBody, drawConstant<false>},
      {"const1", "Constant 1", in, "input high power one", false, sourcePins, sourceBody, drawConstant<true>},
      {"pulser", "Pulser", in, "input button single pulse one shot", false, pulserPins, pulserBody, drawPulser},
      {"hexkey", "Hex key pad", in, "input keyboard number digit hexadecimal", false, keyPins, keyBody, drawKeyPad, keyIcon, keyAt},
      {"sequencer", "Data sequencer", in, "input pattern word generator bytes signal", false, blockPins<kSequencer>, blockBody<kSequencer>, drawBlock<kSequencer>, blockIcon<kSequencer>},
      {"pullup", "Pull-up resistor", in, "high plus open collector bus", false, pullPins, pullBody, drawPull<true>},
      {"pulldown", "Pull-down resistor", in, "low ground bus", false, pullDownPins, pullBody, drawPull<false>},
      {"led", "LED", out, "output light lamp", false, ledPins, ledBody, drawLed},
      {"hexdisplay", "Digit display", out, "output hexadecimal number 7-segment seven", false, blockPins<kHexDisplay>, blockBody<kHexDisplay>, drawDisplay<kHexDisplay>, displayIcon},
      {"segdisplay", "7-segment display", out, "output digit seven number", false, blockPins<kSegmentDisplay>, blockBody<kSegmentDisplay>, drawDisplay<kSegmentDisplay>, displayIcon},
      {"segdisplayca", "7-segment display, active low", out, "output digit seven number common anode 7447", false, blockPins<kSegmentDisplayAnode>, blockBody<kSegmentDisplayAnode>, drawDisplay<kSegmentDisplayAnode>, displayIcon},
      {"logicdisplay", "Logic display", out, "output value probe 0 1 z x", false, ledPins, ledBody, drawLogicDisplay},
      {"asciidisplay", "ASCII display", out, "output text letter character", false, blockPins<kAsciiDisplay>, blockBody<kAsciiDisplay>, drawAscii, asciiIcon},
      {"stoplight", "Traffic light", out, "output stoplight red yellow green", false, stoplightPins, stoplightBody, drawStoplight},
      {"and", "AND", gates, "gate", true, gatePins, gateBody, drawGate<Shape::And, false>},
      {"or", "OR", gates, "gate", true, gatePins, gateBody, drawGate<Shape::Or, false>},
      {"not", "NOT", gates, "gate inverter", false, singlePins, singleBody, drawTriangle<true>},
      {"nand", "NAND", gates, "gate", true, gatePins, gateBody, drawGate<Shape::And, true>},
      {"nor", "NOR", gates, "gate", true, gatePins, gateBody, drawGate<Shape::Or, true>},
      {"xor", "XOR", gates, "gate exclusive", true, gatePins, gateBody, drawGate<Shape::Xor, false>},
      {"xnor", "XNOR", gates, "gate exclusive", true, gatePins, gateBody, drawGate<Shape::Xor, true>},
      {"buffer", "Buffer", buffers, "gate driver", false, singlePins, singleBody, drawTriangle<false>},
      {"tristate", "Tri-state buffer", buffers, "gate driver bus enable three", false, tristatePins, singleBody, drawTristate<false>},
      {"tristaten", "Tri-state buffer, active-low enable", buffers, "gate driver bus three", false, tristatePins, singleBody, drawTristate<true>},
      {"andoc", "AND, open collector", open, "gate wired", true, gatePins, gateBody, drawOpenGate<Shape::And, false>},
      {"nandoc", "NAND, open collector", open, "gate wired", true, gatePins, gateBody, drawOpenGate<Shape::And, true>},
      {"notoc", "NOT, open collector", open, "gate wired inverter", false, singlePins, singleBody, drawOpenInverter},
      {"xoroc", "XOR, open collector", open, "gate wired exclusive", true, gatePins, gateBody, drawOpenGate<Shape::Xor, false>},
      {"xnoroc", "XNOR, open collector", open, "gate wired exclusive", true, gatePins, gateBody, drawOpenGate<Shape::Xor, true>},
      {"anddm", "AND as inverted NOR", deMorgan, "gate de morgan", true, gatePins, gateBody, drawGate<Shape::Or, true, true>},
      {"ordm", "OR as inverted NAND", deMorgan, "gate de morgan", true, gatePins, gateBody, drawGate<Shape::And, true, true>},
      {"nanddm", "NAND as inverted OR", deMorgan, "gate de morgan", true, gatePins, gateBody, drawGate<Shape::Or, false, true>},
      {"nordm", "NOR as inverted AND", deMorgan, "gate de morgan", true, gatePins, gateBody, drawGate<Shape::And, false, true>},
      {"notdm", "NOT, bubble at the input", deMorgan, "gate de morgan inverter", false, singlePins, singleBody, drawTriangle<false, true>},
      {"srlatch", "SR latch", memory, "set reset bit store", false, latchPins, boxBody, drawMemory<Memory::SrLatch>, memoryIcon<Memory::SrLatch>},
      {"dlatch", "D latch", memory, "data enable bit store", false, latchPins, boxBody, drawMemory<Memory::DLatch>, memoryIcon<Memory::DLatch>},
      {"dff", "D flip-flop", memory, "data clock edge register bit store", false, flipFlopPins, boxBody, drawMemory<Memory::D>, memoryIcon<Memory::D>},
      {"jkff", "JK flip-flop", memory, "clock edge toggle bit store", false, jkPins, boxBody, drawMemory<Memory::Jk>, memoryIcon<Memory::Jk>},
      {"tff", "T flip-flop", memory, "clock edge toggle counter bit store", false, flipFlopPins, boxBody, drawMemory<Memory::T>, memoryIcon<Memory::T>},
      {"register4", "4-bit register", counters, "data store load clock", false, blockPins<kRegister>, blockBody<kRegister>, drawBlock<kRegister>, blockIcon<kRegister>},
      {"counter4", "4-bit counter", counters, "count number clock", false, blockPins<kCounter>, blockBody<kCounter>, drawBlock<kCounter>, blockIcon<kCounter>},
      {"rom", "ROM, 32 bytes", storage, "prom memory read only program data", false, blockPins<kRom>, blockBody<kRom>, drawBlock<kRom>, blockIcon<kRom>},
      {"ram", "RAM, 1024 bytes", storage, "memory read write data", false, ramPins, blockBody<kRam>, drawBlock<kRam>, blockIcon<kRam>},
      {"mux2", "Multiplexer 2 to 1", selectors, "mux select data", false, blockPins<kMux2>, blockBody<kMux2>, drawBlock<kMux2>, blockIcon<kMux2>},
      {"mux4", "Multiplexer 4 to 1", selectors, "mux select data", false, blockPins<kMux4>, blockBody<kMux4>, drawBlock<kMux4>, blockIcon<kMux4>},
      {"decoder2", "Decoder 2 to 4", selectors, "demultiplexer demux address", false, blockPins<kDecoder2>, blockBody<kDecoder2>, drawBlock<kDecoder2>, blockIcon<kDecoder2>},
      {"decoder3", "Decoder 3 to 8", selectors, "demultiplexer demux address", false, blockPins<kDecoder3>, blockBody<kDecoder3>, drawBlock<kDecoder3>, blockIcon<kDecoder3>},
      {"segdecoder", "7-segment decoder", selectors, "digit display seven bcd hexadecimal", false, blockPins<kSegmentDecoder>, blockBody<kSegmentDecoder>, drawBlock<kSegmentDecoder>, blockIcon<kSegmentDecoder>},
    };
    addAnalogSymbols(list);
    addChipSymbols(list);
    return list;
  }();
  return all;
}

std::span<const char *const> labKit() {
  static constexpr const char *kTypes[] = {"7408", "7432", "7400", "7404", "7402", "7486", "74151", "74153", "74157", "74138",
                                           "74139", "74148", "74147", "7474", "7476", "74283", "74194", "74190", "74160", "74163"};
  return kTypes;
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

} // namespace app
