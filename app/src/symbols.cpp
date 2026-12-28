// SPDX-License-Identifier: GPL-3.0-or-later
#include "symbols.h"

#include "core/components.h"

#include <QPainterPath>
#include <QTransform>

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <utility>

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
  g.drawText(QRectF(-30, -15, 60, 30), Qt::AlignCenter, QString::fromLatin1(text));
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
  std::array<const char *, 9> left, below, right; // each ends with null
};
constexpr const char *kClockPin = ">";

constexpr Block kMux2{"MUX", {"I0", "I1"}, {"S"}, {"Y"}};
constexpr Block kMux4{"MUX", {"I0", "I1", "I2", "I3"}, {"S0", "S1"}, {"Y"}};
constexpr Block kDecoder2{"DEC", {"A0", "A1"}, {"E"}, {"Y0", "Y1", "Y2", "Y3"}};
constexpr Block kDecoder3{"DEC", {"A0", "A1", "A2"}, {"E"}, {"Y0", "Y1", "Y2", "Y3", "Y4", "Y5", "Y6", "Y7"}};
constexpr Block kSegmentDecoder{"7SEG", {"D0", "D1", "D2", "D3"}, {}, {"a", "b", "c", "d", "e", "f", "g"}};
constexpr Block kRegister{"REG", {"D0", "D1", "D2", "D3", kClockPin}, {"E", "R"}, {"Q0", "Q1", "Q2", "Q3"}};
constexpr Block kCounter{"CTR", {"E", kClockPin}, {"R"}, {"Q0", "Q1", "Q2", "Q3", "C"}};
constexpr Block kSegmentDisplayAnode{"", {"a", "b", "c", "d", "e", "f", "g"}, {}, {}}; // lit by 0
constexpr Block kSegmentDisplay{nullptr, {"a", "b", "c", "d", "e", "f", "g"}, {}, {}};
constexpr Block kHexDisplay{nullptr, {"D0", "D1", "D2", "D3"}, {}, {}};

int count(const std::array<const char *, 9> &names) {
  return static_cast<int>(std::find(names.begin(), names.end(), nullptr) - names.begin());
}
int halfHeight(const Block &b) { return std::max({count(b.left), count(b.right), 3}); }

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
    else drawText(g, names[i], QPointF(end.x - 0.95 * pins[i].direction.x, end.y - 0.85 * pins[i].direction.y), state.rotation, 12);
  }
  if (B.title) drawText(g, B.title, {0, count(B.below) > 0 ? -0.6 : 0}, state.rotation, 14);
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

// --- Chips, seen from above: pin 1 at the top left ---

template <std::size_t I> const core::Chip &chip() { return core::chips()[I]; }

template <std::size_t I> QRectF chipBody(const Params &) {
  const double half = static_cast<double>(chip<I>().pins.size()) / 2;
  return {-6, -half, 12, 2 * half};
}

Point chipPin(std::size_t place, std::size_t count) { // place 0 is pin 1
  const int side = static_cast<int>(count) / 2, i = static_cast<int>(place);
  return i < side ? Point{-7, 2 * i - (side - 1)} : Point{7, (side - 1) - 2 * (i - side)};
}

template <std::size_t I> std::vector<PinShape> chipPins(const Params &) {
  const auto package = chip<I>().pins;
  std::vector<PinShape> pins(package.size());
  for (std::size_t i = 0; i < package.size(); ++i) {
    const Point at = chipPin(i, package.size());
    pins[package[i].index] = {at, at.x < 0 ? kLeft : kRight};
  }
  return pins;
}

template <std::size_t I>
void drawChip(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  const QRectF body = chipBody<I>(p);
  g.setBrush(colors.fill);
  g.drawRect(body);
  g.drawArc(QRectF(-0.8, body.top() - 0.8, 1.6, 1.6), 180 * 16, 180 * 16); // the notch
  // The names turn with the chip, or they would not fit beside each other.
  const int turn = state.rotation >= 2 ? 2 : 0;
  const auto package = chip<I>().pins;
  for (std::size_t i = 0; i < package.size(); ++i) {
    const Point at = chipPin(i, package.size());
    const int out = at.x < 0 ? -1 : 1;
    line(g, at.x, at.y, at.x - out, at.y);
    drawText(g, std::to_string(i + 1).c_str(), QPointF(at.x - 0.45 * out, at.y - 0.65), turn, 7);
    const double width = 0.62 * static_cast<double>(std::string_view(package[i].name).size());
    drawText(g, package[i].name, QPointF(at.x - out * (1.4 + width / 2), at.y), turn, 11, package[i].activeLow);
  }
  drawText(g, chip<I>().id, {0, 0}, turn, 15);
}

template <std::size_t I> void chipIcon(QPainter &g, const SymbolColors &colors) {
  for (const double y : {-1.5, -0.5, 0.5, 1.5}) line(g, -3.3, y, 3.3, y);
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-2.7, -2.2, 5.4, 4.4));
  g.drawArc(QRectF(-0.5, -2.7, 1, 1), 180 * 16, 180 * 16);
  drawText(g, chip<I>().id, {0, 0.2}, 0, std::string_view(chip<I>().id).size() > 4 ? 15 : 18);
}

struct ChipName {
  const char *type, *name, *keywords, *category;
};
constexpr const char *kGateChips = QT_TRANSLATE_NOOP("Symbols", "74 series: gates and buffers");
constexpr const char *kRegisterChips = QT_TRANSLATE_NOOP("Symbols", "74 series: flip-flops and registers");
constexpr const char *kCounterChips = QT_TRANSLATE_NOOP("Symbols", "74 series: counters");
constexpr const char *kSelectorChips = QT_TRANSLATE_NOOP("Symbols", "74 series: selectors and decoders");
constexpr const char *kArithmeticChips = QT_TRANSLATE_NOOP("Symbols", "74 series: arithmetic");
constexpr const char *kCmosChips = QT_TRANSLATE_NOOP("Symbols", "4000 series (CMOS)");
// In palette order.
constexpr ChipName kChipNames[] = {
    {"7400", QT_TRANSLATE_NOOP("Symbols", "7400 quad NAND"), "gate", kGateChips},
    {"7402", QT_TRANSLATE_NOOP("Symbols", "7402 quad NOR"), "gate", kGateChips},
    {"7404", QT_TRANSLATE_NOOP("Symbols", "7404 hex inverter"), "gate not", kGateChips},
    {"7408", QT_TRANSLATE_NOOP("Symbols", "7408 quad AND"), "gate", kGateChips},
    {"7410", QT_TRANSLATE_NOOP("Symbols", "7410 triple NAND, 3 inputs"), "gate", kGateChips},
    {"7411", QT_TRANSLATE_NOOP("Symbols", "7411 triple AND, 3 inputs"), "gate", kGateChips},
    {"7420", QT_TRANSLATE_NOOP("Symbols", "7420 dual NAND, 4 inputs"), "gate", kGateChips},
    {"7427", QT_TRANSLATE_NOOP("Symbols", "7427 triple NOR, 3 inputs"), "gate", kGateChips},
    {"7430", QT_TRANSLATE_NOOP("Symbols", "7430 NAND, 8 inputs"), "gate", kGateChips},
    {"7432", QT_TRANSLATE_NOOP("Symbols", "7432 quad OR"), "gate", kGateChips},
    {"7486", QT_TRANSLATE_NOOP("Symbols", "7486 quad XOR"), "gate exclusive", kGateChips},
    {"74125", QT_TRANSLATE_NOOP("Symbols", "74125 quad tri-state buffer"), "bus driver three", kGateChips},
    {"74244", QT_TRANSLATE_NOOP("Symbols", "74244 octal tri-state buffer"), "bus driver three 8-bit", kGateChips},
    {"7474", QT_TRANSLATE_NOOP("Symbols", "7474 dual D flip-flop"), "memory clock", kRegisterChips},
    {"7476", QT_TRANSLATE_NOOP("Symbols", "7476 dual JK flip-flop"), "memory clock", kRegisterChips},
    {"74112", QT_TRANSLATE_NOOP("Symbols", "74112 dual JK flip-flop"), "memory clock", kRegisterChips},
    {"74174", QT_TRANSLATE_NOOP("Symbols", "74174 6-bit register"), "memory clock hex d flip-flop", kRegisterChips},
    {"74175", QT_TRANSLATE_NOOP("Symbols", "74175 4-bit register with inverted outputs"), "memory clock quad d flip-flop", kRegisterChips},
    {"74273", QT_TRANSLATE_NOOP("Symbols", "74273 8-bit register"), "memory clock octal d flip-flop", kRegisterChips},
    {"74373", QT_TRANSLATE_NOOP("Symbols", "74373 8-bit latch, tri-state"), "memory octal bus", kRegisterChips},
    {"74374", QT_TRANSLATE_NOOP("Symbols", "74374 8-bit register, tri-state"), "memory clock octal bus d flip-flop", kRegisterChips},
    {"74164", QT_TRANSLATE_NOOP("Symbols", "74164 8-bit shift register"), "clock serial in parallel out", kRegisterChips},
    {"74165", QT_TRANSLATE_NOOP("Symbols", "74165 8-bit shift register, parallel in"), "clock serial out load", kRegisterChips},
    {"74194", QT_TRANSLATE_NOOP("Symbols", "74194 universal shift register"), "clock left right 4-bit bidirectional", kRegisterChips},
    {"74595", QT_TRANSLATE_NOOP("Symbols", "74595 8-bit shift register with storage"), "clock serial in parallel out latch", kRegisterChips},
    {"7490", QT_TRANSLATE_NOOP("Symbols", "7490 decade counter, ripple"), "clock count bcd", kCounterChips},
    {"7493", QT_TRANSLATE_NOOP("Symbols", "7493 4-bit counter, ripple"), "clock count binary", kCounterChips},
    {"74160", QT_TRANSLATE_NOOP("Symbols", "74160 decade counter"), "clock count bcd", kCounterChips},
    {"74161", QT_TRANSLATE_NOOP("Symbols", "74161 4-bit counter"), "clock count binary", kCounterChips},
    {"74162", QT_TRANSLATE_NOOP("Symbols", "74162 decade counter, clocked clear"), "clock count bcd synchronous reset", kCounterChips},
    {"74163", QT_TRANSLATE_NOOP("Symbols", "74163 4-bit counter, clocked clear"), "clock count binary synchronous reset", kCounterChips},
    {"74190", QT_TRANSLATE_NOOP("Symbols", "74190 decade up/down counter"), "clock count bcd", kCounterChips},
    {"74191", QT_TRANSLATE_NOOP("Symbols", "74191 4-bit up/down counter"), "clock count binary", kCounterChips},
    {"74192", QT_TRANSLATE_NOOP("Symbols", "74192 decade up/down counter, two clocks"), "count bcd", kCounterChips},
    {"74193", QT_TRANSLATE_NOOP("Symbols", "74193 4-bit up/down counter, two clocks"), "count binary", kCounterChips},
    {"74138", QT_TRANSLATE_NOOP("Symbols", "74138 decoder 3 to 8"), "demultiplexer", kSelectorChips},
    {"74139", QT_TRANSLATE_NOOP("Symbols", "74139 dual decoder 2 to 4"), "demultiplexer", kSelectorChips},
    {"7442", QT_TRANSLATE_NOOP("Symbols", "7442 decoder BCD to decimal"), "demultiplexer 4 to 10", kSelectorChips},
    {"74147", QT_TRANSLATE_NOOP("Symbols", "74147 priority encoder 10 to 4"), "keyboard bcd", kSelectorChips},
    {"74148", QT_TRANSLATE_NOOP("Symbols", "74148 priority encoder 8 to 3"), "octal", kSelectorChips},
    {"74151", QT_TRANSLATE_NOOP("Symbols", "74151 multiplexer 8 to 1"), "mux", kSelectorChips},
    {"74153", QT_TRANSLATE_NOOP("Symbols", "74153 dual multiplexer 4 to 1"), "mux", kSelectorChips},
    {"74157", QT_TRANSLATE_NOOP("Symbols", "74157 quad multiplexer 2 to 1"), "mux", kSelectorChips},
    {"7447", QT_TRANSLATE_NOOP("Symbols", "7447 7-segment decoder, active low"), "display driver bcd common anode", kSelectorChips},
    {"7448", QT_TRANSLATE_NOOP("Symbols", "7448 7-segment decoder"), "display driver bcd common cathode", kSelectorChips},
    {"7483", QT_TRANSLATE_NOOP("Symbols", "7483 4-bit adder"), "sum carry", kArithmeticChips},
    {"74283", QT_TRANSLATE_NOOP("Symbols", "74283 4-bit adder"), "sum carry", kArithmeticChips},
    {"7485", QT_TRANSLATE_NOOP("Symbols", "7485 4-bit comparator"), "magnitude compare greater equal less", kArithmeticChips},
    {"4001", QT_TRANSLATE_NOOP("Symbols", "4001 quad NOR"), "gate", kCmosChips},
    {"4011", QT_TRANSLATE_NOOP("Symbols", "4011 quad NAND"), "gate", kCmosChips},
    {"4069", QT_TRANSLATE_NOOP("Symbols", "4069 hex inverter"), "gate not", kCmosChips},
    {"4070", QT_TRANSLATE_NOOP("Symbols", "4070 quad XOR"), "gate exclusive", kCmosChips},
    {"4071", QT_TRANSLATE_NOOP("Symbols", "4071 quad OR"), "gate", kCmosChips},
    {"4077", QT_TRANSLATE_NOOP("Symbols", "4077 quad XNOR"), "gate exclusive", kCmosChips},
    {"4081", QT_TRANSLATE_NOOP("Symbols", "4081 quad AND"), "gate", kCmosChips},
    {"4013", QT_TRANSLATE_NOOP("Symbols", "4013 dual D flip-flop"), "memory clock", kCmosChips},
    {"4027", QT_TRANSLATE_NOOP("Symbols", "4027 dual JK flip-flop"), "memory clock", kCmosChips},
    {"4017", QT_TRANSLATE_NOOP("Symbols", "4017 decade counter, ten outputs"), "clock count ring johnson", kCmosChips},
    {"4040", QT_TRANSLATE_NOOP("Symbols", "4040 12-bit counter, ripple"), "clock count binary divider", kCmosChips},
    {"4511", QT_TRANSLATE_NOOP("Symbols", "4511 7-segment decoder with latch"), "display driver bcd common cathode", kCmosChips},
};

template <std::size_t... I> void addChips(std::vector<Symbol> &all, std::index_sequence<I...>) {
  // One entry for each core::chips(), in that order.
  const Symbol shapes[] = {{chip<I>().id, "", "", "", false, chipPins<I>, chipBody<I>, drawChip<I>, chipIcon<I>}...};
  for (const ChipName &entry : kChipNames)
    for (const Symbol &shape : shapes)
      if (std::string_view(shape.type) == entry.type) {
        Symbol symbol = shape;
        symbol.name = entry.name;
        symbol.keywords = entry.keywords;
        symbol.category = entry.category;
        all.push_back(symbol);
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
  static const char *const counters = QT_TRANSLATE_NOOP("Symbols", "Registers and counters");
  static const char *const selectors = QT_TRANSLATE_NOOP("Symbols", "Multiplexers and decoders");
  static const std::vector<Symbol> all = [] {
    std::vector<Symbol> list = {
      {"switch", "Switch", in, "input toggle", false, sourcePins, sourceBody, drawSwitch},
      {"button", "Push button", in, "input press", false, sourcePins, sourceBody, drawButton},
      {"clock", "Clock", in, "input oscillator pulse", false, sourcePins, sourceBody, drawClock},
      {"const0", "Constant 0", in, "input low ground zero", false, sourcePins, sourceBody, drawConstant<false>},
      {"const1", "Constant 1", in, "input high power one", false, sourcePins, sourceBody, drawConstant<true>},
      {"led", "LED", out, "output light lamp", false, ledPins, ledBody, drawLed},
      {"hexdisplay", "Digit display", out, "output hexadecimal number 7-segment seven", false, blockPins<kHexDisplay>, blockBody<kHexDisplay>, drawDisplay<kHexDisplay>, displayIcon},
      {"segdisplay", "7-segment display", out, "output digit seven number", false, blockPins<kSegmentDisplay>, blockBody<kSegmentDisplay>, drawDisplay<kSegmentDisplay>, displayIcon},
      {"segdisplayca", "7-segment display, active low", out, "output digit seven number common anode 7447", false, blockPins<kSegmentDisplayAnode>, blockBody<kSegmentDisplayAnode>, drawDisplay<kSegmentDisplayAnode>, displayIcon},
      {"and", "AND", gates, "gate", true, gatePins, gateBody, drawGate<Shape::And, false>},
      {"or", "OR", gates, "gate", true, gatePins, gateBody, drawGate<Shape::Or, false>},
      {"not", "NOT", gates, "gate inverter", false, singlePins, singleBody, drawTriangle<true>},
      {"nand", "NAND", gates, "gate", true, gatePins, gateBody, drawGate<Shape::And, true>},
      {"nor", "NOR", gates, "gate", true, gatePins, gateBody, drawGate<Shape::Or, true>},
      {"xor", "XOR", gates, "gate exclusive", true, gatePins, gateBody, drawGate<Shape::Xor, false>},
      {"xnor", "XNOR", gates, "gate exclusive", true, gatePins, gateBody, drawGate<Shape::Xor, true>},
      {"buffer", "Buffer", buffers, "gate driver", false, singlePins, singleBody, drawTriangle<false>},
      {"tristate", "Tri-state buffer", buffers, "gate driver bus enable three", false, tristatePins, singleBody, drawTristate},
      {"srlatch", "SR latch", memory, "set reset bit store", false, latchPins, boxBody, drawMemory<Memory::SrLatch>, memoryIcon<Memory::SrLatch>},
      {"dlatch", "D latch", memory, "data enable bit store", false, latchPins, boxBody, drawMemory<Memory::DLatch>, memoryIcon<Memory::DLatch>},
      {"dff", "D flip-flop", memory, "data clock edge register bit store", false, flipFlopPins, boxBody, drawMemory<Memory::D>, memoryIcon<Memory::D>},
      {"jkff", "JK flip-flop", memory, "clock edge toggle bit store", false, jkPins, boxBody, drawMemory<Memory::Jk>, memoryIcon<Memory::Jk>},
      {"tff", "T flip-flop", memory, "clock edge toggle counter bit store", false, flipFlopPins, boxBody, drawMemory<Memory::T>, memoryIcon<Memory::T>},
      {"register4", "4-bit register", counters, "data store load clock", false, blockPins<kRegister>, blockBody<kRegister>, drawBlock<kRegister>, blockIcon<kRegister>},
      {"counter4", "4-bit counter", counters, "count number clock", false, blockPins<kCounter>, blockBody<kCounter>, drawBlock<kCounter>, blockIcon<kCounter>},
      {"mux2", "Multiplexer 2 to 1", selectors, "mux select data", false, blockPins<kMux2>, blockBody<kMux2>, drawBlock<kMux2>, blockIcon<kMux2>},
      {"mux4", "Multiplexer 4 to 1", selectors, "mux select data", false, blockPins<kMux4>, blockBody<kMux4>, drawBlock<kMux4>, blockIcon<kMux4>},
      {"decoder2", "Decoder 2 to 4", selectors, "demultiplexer demux address", false, blockPins<kDecoder2>, blockBody<kDecoder2>, drawBlock<kDecoder2>, blockIcon<kDecoder2>},
      {"decoder3", "Decoder 3 to 8", selectors, "demultiplexer demux address", false, blockPins<kDecoder3>, blockBody<kDecoder3>, drawBlock<kDecoder3>, blockIcon<kDecoder3>},
      {"segdecoder", "7-segment decoder", selectors, "digit display seven bcd hexadecimal", false, blockPins<kSegmentDecoder>, blockBody<kSegmentDecoder>, drawBlock<kSegmentDecoder>, blockIcon<kSegmentDecoder>},
    };
    addChips(list, std::make_index_sequence<std::size(kChipNames)>());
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
