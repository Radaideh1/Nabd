// SPDX-License-Identifier: GPL-3.0-or-later
// Parts that something moves: a load cell, a rotary encoder, the cups of an anemometer
// and the bucket of a rain gauge.
#include "symbol_drawing.h"

#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <span>

namespace app {
namespace {

using core::Params;

void usePen(QPainter &g, double width) {
  QPen pen = g.pen();
  pen.setWidthF(width);
  g.setPen(pen);
}
// On the left side, one below the other, with their names.
std::vector<PinShape> leftPins(int count) {
  std::vector<PinShape> all;
  for (int i = 0; i < count; ++i) all.push_back({{-5, 2 * i - (count - 1)}, kLeft});
  return all;
}
void drawLeftPins(QPainter &g, std::span<const char *const> names, const SymbolState &state) {
  const int count = static_cast<int>(names.size());
  for (int i = 0; i < count; ++i) {
    const double y = 2 * i - (count - 1);
    line(g, -5, y, -4, y);
    drawText(g, names[static_cast<std::size_t>(i)], {-2.9, y}, state.rotation, 10);
  }
}

// --- Load cell ---

constexpr const char *kCellPins[] = {"E+", "E\u2212", "A+", "A\u2212"};
constexpr QPointF kCellSlider{2.6, 2.9};
std::vector<PinShape> cellPins(const Params &) { return leftPins(4); }
QRectF cellBody(const Params &) { return {-4, -5, 10, 9.8}; }
void drawCell(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(cellBody(p), 0.4, 0.4);
  drawLeftPins(g, kCellPins, state);
  // A bar that is held at one end and bends under the weight at the other one.
  const double part = percentOf(p, state) / 100.0, down = 0.9 * part;
  g.save();
  usePen(g, kThin);
  QPainterPath bar({-0.6, -0.6});
  bar.cubicTo({1.4, -0.6}, {3.4, -0.6 + 0.4 * down}, {5.2, -0.6 + down});
  bar.lineTo(5.2, 0.4 + down);
  bar.cubicTo({3.4, 0.4 + 0.4 * down}, {1.4, 0.4}, {-0.6, 0.4});
  bar.closeSubpath();
  g.drawPath(bar);
  g.setBrush(colors.line);
  g.drawRect(QRectF(-1, -1, 0.5, 1.8));
  if (part > 0) { // the weight
    const double size = 0.9 + 1.3 * part, bottom = -0.65 + 0.9 * down;
    g.drawPolygon(QPolygonF({{4.2 - 0.35 * size, bottom - size}, {4.2 + 0.35 * size, bottom - size}, {4.2 + 0.55 * size, bottom}, {4.2 - 0.55 * size, bottom}}));
    g.setBrush(Qt::NoBrush);
    g.drawEllipse(QPointF(4.2, bottom - size - 0.2), 0.25, 0.25);
  }
  g.restore();
  drawText(g, "Load cell", {0.6, -4.1}, along(state), 11);
  drawSlider(g, p, colors, state, kCellSlider);
}
std::optional<Choice> weightAt(QPointF at) { return at.x() < 0.4 ? std::nullopt : sliderAt(at, kCellSlider); }

// --- Rotary encoder ---

constexpr const char *kKnobPins[] = {"CLK", "DT", "SW", "+", "GND"};
constexpr QPointF kKnob{2.2, -0.9};
constexpr double kArrowY = 3.6;
std::vector<PinShape> knobPins(const Params &) { return leftPins(5); }
QRectF knobBody(const Params &) { return {-4, -5.8, 9.4, 10.8}; }
void drawKnob(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(knobBody(p), 0.4, 0.4);
  drawLeftPins(g, kKnobPins, state);
  drawText(g, "KY-040", {0.7, -4.9}, along(state), 11);
  const bool pressed = percentOf(p, state, 1) >= 50;
  const double radius = pressed ? 1.8 : 2.1;
  g.save();
  usePen(g, kThin);
  g.drawEllipse(kKnob, 2.6, 2.6);
  g.translate(kKnob);
  g.rotate(state.turn);
  for (int i = 0; i < 20; ++i) { // one for each step of a turn
    g.drawLine(QPointF(0, -radius), QPointF(0, -radius + 0.25));
    g.rotate(18);
  }
  if (pressed) g.setBrush(colors.line);
  g.drawEllipse(QPointF(0, 0), radius, radius);
  g.setBrush(pressed ? colors.fill : colors.line);
  g.drawEllipse(QPointF(0, -1.3), 0.32, 0.32);
  g.restore();
  // Each click at an arrow turns it by one step.
  g.save();
  usePen(g, kThin);
  for (const double side : {-1.0, 1.0}) {
    const double x = kKnob.x() + 1.4 * side;
    g.setBrush(colors.fill);
    g.drawRoundedRect(QRectF(x - 1.1, kArrowY - 0.8, 2.2, 1.6), 0.4, 0.4);
    g.setBrush(colors.line);
    g.drawPolygon(QPolygonF({{x + 0.5 * side, kArrowY}, {x - 0.35 * side, kArrowY - 0.5}, {x - 0.35 * side, kArrowY + 0.5}}));
  }
  g.restore();
}
std::optional<Choice> knobAt(QPointF at) {
  at -= kKnob;
  if (std::hypot(at.x(), at.y()) < 2.4) return Choice{100, 1, true};
  if (std::abs(at.x()) > 2.6 || std::abs(at.y() + kKnob.y() - kArrowY) > 0.9) return std::nullopt;
  return Choice{.by = at.x() < 0 ? -1 : 1};
}

// --- Wind and rain: a contact between two wires ---

constexpr QPointF kContactSlider{0, 4};
std::vector<PinShape> contactPins(const Params &) { return {{{-4, 0}, kLeft}, {{4, 0}, kRight}}; }
QRectF contactBody(const Params &) { return {-3, -3.4, 6, 9.2}; }
void drawBox(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state, const char *name) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(contactBody(p), 0.4, 0.4);
  line(g, -4, 0, -3, 0);
  line(g, 3, 0, 4, 0);
  drawText(g, name, {0, 2.7}, along(state), 10);
  drawSlider(g, p, colors, state, kContactSlider);
}
void drawAnemometer(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  drawBox(g, p, colors, state, "wind");
  g.save();
  usePen(g, kThin);
  g.translate(0, -0.5);
  g.rotate(state.turn);
  for (int cup = 0; cup < 3; ++cup) {
    g.drawLine(QPointF(0, 0), QPointF(0, -1.6));
    g.setBrush(cup == 0 ? colors.line : colors.fill); // so that one can see it turn
    g.drawChord(QRectF(-0.7, -2.5, 1.4, 1.4), 90 * 16, 180 * 16);
    g.rotate(120);
  }
  g.setBrush(colors.line);
  g.drawEllipse(QPointF(0, 0), 0.3, 0.3);
  g.restore();
}
void drawRainGauge(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  drawBox(g, p, colors, state, "rain");
  g.save();
  usePen(g, kThin);
  g.drawPolyline(QPolygonF({{-2.2, -1.6}, {-0.35, -0.3}, {-0.35, 0.3}}));
  g.drawPolyline(QPolygonF({{2.2, -1.6}, {0.35, -0.3}, {0.35, 0.3}}));
  g.drawPolygon(QPolygonF({{-1.6, 0.5}, {0, 1}, {1.5, 1.1}, {0, 1.9}})); // the bucket, on one side
  g.setBrush(colors.line);
  const int drops = static_cast<int>(std::lround(percentOf(p, state) / 100.0 * 5));
  for (int i = 0; i < drops; ++i) g.drawEllipse(QPointF(0.8 * (i % 2 == 0 ? i / 2 : -(i + 1) / 2), i % 2 == 0 ? -2.6 : -2), 0.12, 0.24);
  g.restore();
}
std::optional<Choice> contactAt(QPointF at) { return sliderAt(at, kContactSlider); }

} // namespace

Symbol loadCellSymbol(const char *group) {
  return {"loadcell", QT_TRANSLATE_NOOP("Symbols", "Load cell, for a scale"), group, "analog iot sensor weight kg gram force bridge strain gauge hx711", false, cellPins, cellBody, drawCell, nullptr, weightAt};
}
Symbol encoderSymbol(const char *group) {
  return {"encoder", QT_TRANSLATE_NOOP("Symbols", "Rotary encoder"), group, "analog iot ky-040 knob turn steps menu quadrature button", false, knobPins, knobBody, drawKnob, nullptr, knobAt};
}
Symbol anemometerSymbol(const char *group) {
  return {"anemometer", QT_TRANSLATE_NOOP("Symbols", "Anemometer, wind speed"), group, "analog iot sensor weather station pulses reed", false, contactPins, contactBody, drawAnemometer, nullptr, contactAt};
}
Symbol rainGaugeSymbol(const char *group) {
  return {"raingauge", QT_TRANSLATE_NOOP("Symbols", "Rain gauge"), group, "analog iot sensor weather station pulses reed tipping bucket water", false, contactPins, contactBody, drawRainGauge, nullptr, contactAt};
}

} // namespace app
