// SPDX-License-Identifier: GPL-3.0-or-later
#include "symbol_drawing.h"

#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace app {
namespace {

using core::Params;

std::vector<PinShape> acrossPins(const Params &) { return {{{-3, 0}, kLeft}, {{3, 0}, kRight}}; }
std::vector<PinShape> uprightPins(const Params &) { return {{{0, -3}, kUp}, {{0, 3}, kDown}}; }

void arrowHead(QPainter &g, QPointF tip, double size) { // points up
  const QBrush before = g.brush();
  g.setBrush(g.pen().color());
  g.drawPolygon(QPolygonF({tip, tip + QPointF(-size * 0.6, size), tip + QPointF(size * 0.6, size)}));
  g.setBrush(before);
}

// --- Parts ---

std::vector<PinShape> groundPins(const Params &) { return {{{0, -2}, kUp}}; }
QRectF groundBody(const Params &) { return {-1.3, -1, 2.6, 2}; }
void drawGround(QPainter &g, const Params &, const SymbolColors &, const SymbolState &) {
  line(g, 0, -2, 0, -0.4);
  line(g, -1.2, -0.4, 1.2, -0.4);
  line(g, -0.75, 0.1, 0.75, 0.1);
  line(g, -0.3, 0.6, 0.3, 0.6);
}

QRectF resistorBody(const Params &) { return {-2, -0.8, 4, 1.6}; }
void drawResistor(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) {
  line(g, -3, 0, -2, 0);
  line(g, 2, 0, 3, 0);
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-2, -0.65, 4, 1.3));
}

QRectF capacitorBody(const Params &) { return {-1.2, -1.5, 2.4, 3}; }
void drawCapacitor(QPainter &g, const Params &, const SymbolColors &, const SymbolState &) {
  line(g, -3, 0, -0.4, 0);
  line(g, 0.4, 0, 3, 0);
  line(g, -0.4, -1.4, -0.4, 1.4);
  line(g, 0.4, -1.4, 0.4, 1.4);
}

QRectF inductorBody(const Params &) { return {-2.1, -1, 4.2, 1.5}; }
void drawInductor(QPainter &g, const Params &, const SymbolColors &, const SymbolState &) {
  line(g, -3, 0, -2, 0);
  line(g, 2, 0, 3, 0);
  for (int i = 0; i < 4; ++i) g.drawArc(QRectF(-2 + i, -0.6, 1, 1.2), 0, 180 * 16);
}

// The arrow stands where the slider stands.
constexpr double kSliderEnd = 1.7;
constexpr unsigned kSliderStep = 5; // percent
std::vector<PinShape> potentiometerPins(const Params &) { return {{{-3, 0}, kLeft}, {{3, 0}, kRight}, {{0, 3}, kDown}}; }
QRectF potentiometerBody(const Params &) { return {-2, -0.8, 4, 3}; }
void drawPotentiometer(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  drawResistor(g, p, colors, state);
  const unsigned percent = state.number.value_or(p.data.empty() ? 50 : p.data[0]);
  const double x = -kSliderEnd + 2 * kSliderEnd * percent / 100;
  g.drawPolyline(QPolygonF({{0, 3}, {0, 2}, {x, 2}, {x, 1.3}}));
  arrowHead(g, {x, 0.75}, 0.6);
}
std::optional<unsigned> sliderAt(QPointF at) {
  const double steps = std::round((at.x() + kSliderEnd) / (2 * kSliderEnd) * 100 / kSliderStep);
  return static_cast<unsigned>(std::clamp(steps, 0.0, 100.0 / kSliderStep)) * kSliderStep;
}

QRectF contactBody(const Params &) { return {-2, -1.6, 4, 2.3}; }
void drawContact(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  line(g, -3, 0, -1.5, 0);
  line(g, 1.5, 0, 3, 0);
  if (state.value.value_or(p.initial) == core::Logic::One) line(g, -1.5, 0, 1.5, 0);
  else line(g, -1.5, 0, 1.2, -1.3);
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(-1.5, 0), 0.25, 0.25);
  g.drawEllipse(QPointF(1.5, 0), 0.25, 0.25);
}

// --- Sources; the first pin, on top, is plus ---

QRectF batteryBody(const Params &) { return {-1.8, -2, 3.6, 4}; }
void drawBattery(QPainter &g, const Params &, const SymbolColors &, const SymbolState &state) {
  line(g, 0, -3, 0, -0.9);
  line(g, 0, 0.9, 0, 3);
  for (const double y : {-0.9, 0.3}) line(g, -1.4, y, 1.4, y);
  for (const double y : {-0.3, 0.9}) line(g, -0.7, y, 0.7, y);
  drawText(g, "+", {-1.1, -1.6}, state.rotation, 13);
}

QRectF sourceCircle(const Params &) { return {-1.8, -1.8, 3.6, 3.6}; }
void drawVoltageSource(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  line(g, 0, -3, 0, -1.8);
  line(g, 0, 1.8, 0, 3);
  g.setBrush(colors.fill);
  g.drawEllipse(sourceCircle(p));
  drawText(g, "+", {0, -0.9}, state.rotation, 14);
  drawText(g, "\u2212", {0, 0.9}, state.rotation, 14);
}
void drawCurrentSource(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &) {
  line(g, 0, -3, 0, -1.8);
  line(g, 0, 1.8, 0, 3);
  g.setBrush(colors.fill);
  g.drawEllipse(sourceCircle(p));
  line(g, 0, 1.1, 0, -0.4);
  arrowHead(g, {0, -1.1}, 0.8);
}

// The plus sign is outside, because the wave needs the room.
void drawWaveSource(QPainter &g, const SymbolColors &colors, const SymbolState &state, const QPainterPath &wave) {
  line(g, 0, -3, 0, -1.8);
  line(g, 0, 1.8, 0, 3);
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0, 0), 1.8, 1.8);
  g.setBrush(Qt::NoBrush);
  g.save();
  g.rotate(-90 * state.rotation); // always along the time from left to right
  g.drawPath(wave);
  g.restore();
  drawText(g, "+", {-0.7, -2.4}, state.rotation, 13);
}
void drawSine(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  QPainterPath wave({-1.1, 0});
  wave.cubicTo({-0.7, -1.3}, {-0.4, -1.3}, {0, 0});
  wave.cubicTo({0.4, 1.3}, {0.7, 1.3}, {1.1, 0});
  drawWaveSource(g, colors, state, wave);
}
void drawSquare(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  QPainterPath wave;
  wave.addPolygon(QPolygonF({{-1.1, 0.6}, {-0.55, 0.6}, {-0.55, -0.6}, {0, -0.6}, {0, 0.6}, {0.55, 0.6}, {0.55, -0.6}, {1.1, -0.6}}));
  drawWaveSource(g, colors, state, wave);
}

// --- Meters ---

std::vector<PinShape> meterPins(const Params &) { return {{{-4, 0}, kLeft}, {{4, 0}, kRight}}; }
QRectF meterBody(const Params &) { return {-2.8, -2.8, 5.6, 5.6}; }
template <char Letter> void drawMeter(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  line(g, -4, 0, -2.8, 0);
  line(g, 2.8, 0, 4, 0);
  g.setBrush(colors.fill);
  g.drawRoundedRect(meterBody(p), 0.6, 0.6);
  drawText(g, "+", {-3.4, -0.7}, state.rotation, 12);
  // Letter above and number below, for every rotation.
  const auto upright = [&](double y) { return QTransform().rotate(-90 * state.rotation).map(QPointF(0, y)); };
  constexpr char kName[] = {Letter, 0};
  drawText(g, kName, upright(-1.1), state.rotation, 18);
  drawText(g, state.reading.empty() ? "\u2013" : state.reading.c_str(), upright(1.1), state.rotation, 11);
}
template <char Letter> void meterIcon(QPainter &g, const SymbolColors &colors) {
  line(g, -3.4, 0, 3.4, 0);
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0, 0), 2.1, 2.1);
  constexpr char kName[] = {Letter, 0};
  drawText(g, kName, {0, 0}, 0, 22);
}

} // namespace

void addAnalogSymbols(std::vector<Symbol> &all) {
  static const char *const parts = QT_TRANSLATE_NOOP("Symbols", "Analog parts");
  static const char *const sources = QT_TRANSLATE_NOOP("Symbols", "Analog sources");
  static const char *const meters = QT_TRANSLATE_NOOP("Symbols", "Analog meters");
  const Symbol list[] = {
      {"ground", QT_TRANSLATE_NOOP("Symbols", "Ground"), parts, "analog reference zero volts earth gnd", false, groundPins, groundBody, drawGround},
      {"resistor", QT_TRANSLATE_NOOP("Symbols", "Resistor"), parts, "analog ohm resistance r", false, acrossPins, resistorBody, drawResistor},
      {"potentiometer", QT_TRANSLATE_NOOP("Symbols", "Potentiometer"), parts, "analog variable resistor slider pot", false, potentiometerPins, potentiometerBody, drawPotentiometer, nullptr, sliderAt},
      {"capacitor", QT_TRANSLATE_NOOP("Symbols", "Capacitor"), parts, "analog farad condenser c", false, acrossPins, capacitorBody, drawCapacitor},
      {"inductor", QT_TRANSLATE_NOOP("Symbols", "Inductor"), parts, "analog coil henry l", false, acrossPins, inductorBody, drawInductor},
      {"contact", QT_TRANSLATE_NOOP("Symbols", "Switch in a line"), parts, "analog contact spst open close", false, acrossPins, contactBody, drawContact},
      {"battery", QT_TRANSLATE_NOOP("Symbols", "Battery"), sources, "analog voltage source cell dc", false, uprightPins, batteryBody, drawBattery},
      {"vsource", QT_TRANSLATE_NOOP("Symbols", "Voltage source"), sources, "analog dc volt supply", false, uprightPins, sourceCircle, drawVoltageSource},
      {"isource", QT_TRANSLATE_NOOP("Symbols", "Current source"), sources, "analog dc ampere supply", false, uprightPins, sourceCircle, drawCurrentSource},
      {"sine", QT_TRANSLATE_NOOP("Symbols", "Sine source"), sources, "analog ac voltage wave signal generator", false, uprightPins, sourceCircle, drawSine},
      {"square", QT_TRANSLATE_NOOP("Symbols", "Square wave source"), sources, "analog pulse voltage signal generator", false, uprightPins, sourceCircle, drawSquare},
      {"voltmeter", QT_TRANSLATE_NOOP("Symbols", "Voltmeter"), meters, "analog measure volt multimeter", false, meterPins, meterBody, drawMeter<'V'>, meterIcon<'V'>},
      {"ammeter", QT_TRANSLATE_NOOP("Symbols", "Ammeter"), meters, "analog measure current ampere multimeter", false, meterPins, meterBody, drawMeter<'A'>, meterIcon<'A'>},
  };
  all.insert(all.end(), std::begin(list), std::end(list));
}

} // namespace app
