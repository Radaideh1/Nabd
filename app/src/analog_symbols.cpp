// SPDX-License-Identifier: GPL-3.0-or-later
#include "symbol_drawing.h"

#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <initializer_list>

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
  const unsigned percent = percentOf(p, state);
  const double x = -kSliderEnd + 2 * kSliderEnd * percent / 100;
  g.drawPolyline(QPolygonF({{0, 3}, {0, 2}, {x, 2}, {x, 1.3}}));
  arrowHead(g, {x, 0.75}, 0.6);
}
std::optional<Choice> wiperAt(QPointF at) {
  const double steps = std::round((at.x() + kSliderEnd) / (2 * kSliderEnd) * 100 / kSliderStep);
  return Choice{static_cast<unsigned>(std::clamp(steps, 0.0, 100.0 / kSliderStep)) * kSliderStep};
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

// --- Diodes; the first pin is the anode ---

QRectF diodeBody(const Params &) { return {-1.4, -1.4, 2.8, 2.8}; }
void drawArrow(QPainter &g, const QBrush &fill, const QPolygonF &bar) { // the arrow shows where the current can go
  line(g, -3, 0, -0.9, 0);
  line(g, 0.9, 0, 3, 0);
  g.setBrush(fill);
  g.drawPolygon(QPolygonF({{-0.9, -1}, {-0.9, 1}, {0.9, 0}}));
  g.drawPolyline(bar);
}
void drawDiode(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) { drawArrow(g, colors.fill, QPolygonF({{0.9, -1}, {0.9, 1}})); }
void drawSchottky(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) {
  drawArrow(g, colors.fill, QPolygonF({{0.4, -0.6}, {0.4, -1}, {0.9, -1}, {0.9, 1}, {1.4, 1}, {1.4, 0.6}}));
}
void drawZener(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) {
  drawArrow(g, colors.fill, QPolygonF({{0.4, -1.35}, {0.9, -1}, {0.9, 1}, {1.4, 1.35}}));
}

// More energy for each electron means a higher voltage and bluer light.
QColor lightColor(double forwardVoltage) {
  if (forwardVoltage <= 2.05) return {0xFF, 0x3B, 0x30};
  if (forwardVoltage <= 2.2) return {0xFF, 0xC4, 0x00};
  if (forwardVoltage <= 2.7) return {0x2E, 0xD1, 0x4B};
  return {0x3D, 0x8B, 0xFF};
}
QRectF lightBody(const Params &) { return {-2, -2.4, 4, 4.4}; }
void drawLight(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  // The eye sees a tenth of the current as far more than a tenth of the light.
  const double bright = std::pow(std::clamp(state.load * 1.5, 0.0, 1.0), 0.4);
  const bool lit = bright > 0.1;
  QColor light = lightColor(state.values.empty() ? 2 : state.values[0]);
  const QPen pen = g.pen();
  if (lit) {
    light.setAlphaF(static_cast<float>(0.15 + 0.4 * bright));
    g.setPen(Qt::NoPen);
    g.setBrush(light);
    g.drawEllipse(QPointF(0, 0), 1.9, 1.9);
    light.setAlphaF(static_cast<float>(0.3 + 0.7 * bright));
    // Rays, so that "on" does not depend on the color. More light, longer rays.
    g.setPen(QPen(pen.color(), 0.14, Qt::SolidLine, Qt::RoundCap));
    for (const double angle : {40.0, 65.0, 90.0, 115.0, 140.0}) {
      const QTransform turn = QTransform().rotate(angle);
      g.drawLine(turn.map(QPointF(1.3, 0)), turn.map(QPointF(1.3 + 0.7 * bright, 0)));
    }
    g.setPen(pen);
  }
  drawArrow(g, lit ? light : colors.fill, QPolygonF({{0.9, -1}, {0.9, 1}}));
  for (const double x : {-0.1, 0.8}) { // light that leaves
    g.save();
    g.translate(x, -1.1);
    g.rotate(35);
    line(g, 0, 0, 0, -0.8);
    arrowHead(g, {0, -1.3}, 0.5);
    g.restore();
  }
}

std::vector<PinShape> bridgePins(const Params &) { return {{{0, -4}, kUp}, {{0, 4}, kDown}, {{4, 0}, kRight}, {{-4, 0}, kLeft}}; }
QRectF bridgeBody(const Params &) { return {-3, -3, 6, 6}; }
void drawBridge(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  line(g, 0, -4, 0, -3);
  line(g, 0, 4, 0, 3);
  line(g, -4, 0, 4, 0);
  g.setBrush(colors.fill);
  g.drawPolygon(QPolygonF({{0, -3}, {3, 0}, {0, 3}, {-3, 0}}));
  g.save();
  g.scale(0.7, 0.7);
  g.setClipRect(QRectF(-2.2, -2, 4.4, 4));
  drawArrow(g, colors.fill, QPolygonF({{0.9, -1}, {0.9, 1}}));
  g.restore();
  drawText(g, "~", {0, -1.7}, state.rotation, 16);
  drawText(g, "~", {0, 1.7}, state.rotation, 16);
  drawText(g, "+", {2.1, 0}, state.rotation, 14);
  drawText(g, "\u2212", {-2.1, 0}, state.rotation, 14);
}

// --- Transistors; the pins are base, collector, emitter or gate, drain, source.
// Those for the plus side have the emitter or source on top. ---

template <bool Plus> std::vector<PinShape> transistorPins(const Params &) {
  const PinShape top{{1, -3}, kUp}, bottom{{1, 3}, kDown};
  return {{{-3, 0}, kLeft}, Plus ? bottom : top, Plus ? top : bottom};
}
QRectF transistorBody(const Params &) { return {-1.9, -2.2, 4.4, 4.4}; }
void arrowTo(QPainter &g, QPointF tip, QPointF direction, double size) {
  g.save();
  g.translate(tip);
  g.rotate(std::atan2(direction.x(), -direction.y()) * 180 / 3.14159265358979);
  arrowHead(g, {0, 0}, size);
  g.restore();
}
template <bool Pnp> void drawBipolar(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) {
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0.3, 0), 2.1, 2.1);
  line(g, -3, 0, -0.6, 0);
  line(g, -0.6, -1.2, -0.6, 1.2);
  for (const double side : {-1.0, 1.0}) g.drawPolyline(QPolygonF({{-0.6, side * 0.5}, {1, side * 1.4}, {1, side * 3}}));
  // The arrow of the emitter shows the way of the current.
  const QPointF along(1.6, 0.9);
  if (Pnp) arrowTo(g, QPointF(-0.6, -0.5) + QPointF(along.x(), -along.y()) * 0.2, {-along.x(), along.y()}, 0.85);
  else arrowTo(g, QPointF(-0.6, 0.5) + along * 0.92, along, 0.85);
}
template <bool P> void drawField(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) {
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0.3, 0), 2.1, 2.1);
  line(g, -3, 0, -1.1, 0);
  line(g, -1.1, -1.1, -1.1, 1.1);
  // Three pieces: without a voltage at the gate there is no way through.
  for (const double y : {-1.0, 0.0, 1.0}) line(g, -0.55, y - 0.32, -0.55, y + 0.32);
  for (const double side : {-1.0, 1.0}) g.drawPolyline(QPolygonF({{-0.55, side}, {1, side}, {1, side * 3}}));
  g.drawPolyline(QPolygonF({{-0.55, 0}, {1, 0}, {1, P ? -1 : 1}})); // the body is at the source
  if (P) arrowTo(g, {0.75, 0}, {1, 0}, 0.75);
  else arrowTo(g, {-0.45, 0}, {-1, 0}, 0.75);
}

// A bar that is always a way through, with the gate on its side. The arrow of
// the gate points into an n-channel and out of a p-channel.
template <bool P> void drawJfet(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) {
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0.3, 0), 2.1, 2.1);
  line(g, -3, 0, -0.4, 0);
  line(g, -0.4, -1.3, -0.4, 1.3);
  for (const double side : {-1.0, 1.0}) g.drawPolyline(QPolygonF({{-0.4, side * 0.9}, {1, side * 0.9}, {1, side * 3}}));
  if (P) arrowTo(g, {-1.5, 0}, {-1, 0}, 0.75);
  else arrowTo(g, {-0.5, 0}, {1, 0}, 0.75);
}

// --- Transformer: two windings on one core; the dots go up together ---

std::vector<PinShape> transformerPins(const Params &) { return {{{-4, -3}, kLeft}, {{-4, 3}, kLeft}, {{4, -3}, kRight}, {{4, 3}, kRight}}; }
QRectF transformerBody(const Params &) { return {-2.6, -3.4, 5.2, 6.8}; }
void drawTransformer(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &) {
  g.setBrush(Qt::NoBrush);
  for (const double side : {-1.0, 1.0}) {
    g.drawPolyline(QPolygonF({{side * 4, -3}, {side * 1.6, -3}, {side * 1.6, -2.4}}));
    g.drawPolyline(QPolygonF({{side * 4, 3}, {side * 1.6, 3}, {side * 1.6, 2.4}}));
    for (int turn = 0; turn < 4; ++turn) g.drawArc(QRectF(side * 1.6 - 0.6, -2.4 + 1.2 * turn, 1.2, 1.2), side < 0 ? -90 * 16 : 90 * 16, 180 * 16);
    line(g, side * 0.25, -2.6, side * 0.25, 2.6);
  }
  g.setBrush(colors.line);
  for (const double side : {-1.0, 1.0}) g.drawEllipse(QPointF(side * 2.4, -2.2), 0.22, 0.22);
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
  static const char *const switches = QT_TRANSLATE_NOOP("Symbols", "Analog switches");
  static const char *const diodes = QT_TRANSLATE_NOOP("Symbols", "Analog diodes");
  static const char *const transistors = QT_TRANSLATE_NOOP("Symbols", "Analog transistors");
  static const char *const sources = QT_TRANSLATE_NOOP("Symbols", "Analog sources");
  static const char *const meters = QT_TRANSLATE_NOOP("Symbols", "Analog meters");
  const auto add = [&all](std::initializer_list<Symbol> list) { all.insert(all.end(), list); };
  add({
      {"ground", QT_TRANSLATE_NOOP("Symbols", "Ground"), parts, "analog reference zero volts earth gnd", false, groundPins, groundBody, drawGround},
      {"resistor", QT_TRANSLATE_NOOP("Symbols", "Resistor"), parts, "analog ohm resistance r", false, acrossPins, resistorBody, drawResistor},
      {"potentiometer", QT_TRANSLATE_NOOP("Symbols", "Potentiometer"), parts, "analog variable resistor slider pot", false, potentiometerPins, potentiometerBody, drawPotentiometer, nullptr, wiperAt},
      {"capacitor", QT_TRANSLATE_NOOP("Symbols", "Capacitor"), parts, "analog farad condenser c", false, acrossPins, capacitorBody, drawCapacitor},
      {"inductor", QT_TRANSLATE_NOOP("Symbols", "Inductor"), parts, "analog coil henry l", false, acrossPins, inductorBody, drawInductor},
      {"transformer", QT_TRANSLATE_NOOP("Symbols", "Transformer"), parts, "analog coupled coils windings turns mains isolation", false, transformerPins, transformerBody, drawTransformer},
  });
  add({
      {"contact", QT_TRANSLATE_NOOP("Symbols", "Switch in a line"), switches, "analog contact spst open close", false, acrossPins, contactBody, drawContact},
  });
  addSwitchSymbols(all, switches);
  add({
      {"diode", QT_TRANSLATE_NOOP("Symbols", "Diode"), diodes, "analog silicon rectifier d", false, acrossPins, diodeBody, drawDiode},
      {"schottky", QT_TRANSLATE_NOOP("Symbols", "Schottky diode"), diodes, "analog fast rectifier", false, acrossPins, diodeBody, drawSchottky},
      {"zener", QT_TRANSLATE_NOOP("Symbols", "Zener diode"), diodes, "analog voltage regulator reference", false, acrossPins, diodeBody, drawZener},
      {"lightdiode", QT_TRANSLATE_NOOP("Symbols", "LED with two pins"), diodes, "analog light emitting diode lamp red green blue", false, acrossPins, lightBody, drawLight},
      {"bridge", QT_TRANSLATE_NOOP("Symbols", "Bridge rectifier"), diodes, "analog graetz four diodes ac dc", false, bridgePins, bridgeBody, drawBridge},
      {"npn", QT_TRANSLATE_NOOP("Symbols", "NPN transistor"), transistors, "analog bipolar bjt switch amplifier 2n2222 2n3904 bc547", false, transistorPins<false>, transistorBody, drawBipolar<false>},
      {"pnp", QT_TRANSLATE_NOOP("Symbols", "PNP transistor"), transistors, "analog bipolar bjt switch amplifier 2n2907 2n3906 bc557", false, transistorPins<true>, transistorBody, drawBipolar<true>},
      {"nmos", QT_TRANSLATE_NOOP("Symbols", "N-channel MOSFET"), transistors, "analog nmos field effect fet switch 2n7000", false, transistorPins<false>, transistorBody, drawField<false>},
      {"pmos", QT_TRANSLATE_NOOP("Symbols", "P-channel MOSFET"), transistors, "analog pmos field effect fet switch", false, transistorPins<true>, transistorBody, drawField<true>},
      {"njfet", QT_TRANSLATE_NOOP("Symbols", "N-channel JFET"), transistors, "analog junction field effect fet amplifier 2n5457 j201 bf245", false, transistorPins<false>, transistorBody, drawJfet<false>},
      {"pjfet", QT_TRANSLATE_NOOP("Symbols", "P-channel JFET"), transistors, "analog junction field effect fet 2n5460", false, transistorPins<true>, transistorBody, drawJfet<true>},
  });
  addAnalogChipSymbols(all);
  add({
      {"battery", QT_TRANSLATE_NOOP("Symbols", "Battery"), sources, "analog voltage source cell dc", false, uprightPins, batteryBody, drawBattery},
      {"vsource", QT_TRANSLATE_NOOP("Symbols", "Voltage source"), sources, "analog dc volt supply", false, uprightPins, sourceCircle, drawVoltageSource},
      {"isource", QT_TRANSLATE_NOOP("Symbols", "Current source"), sources, "analog dc ampere supply", false, uprightPins, sourceCircle, drawCurrentSource},
      {"sine", QT_TRANSLATE_NOOP("Symbols", "Sine source"), sources, "analog ac voltage wave signal generator", false, uprightPins, sourceCircle, drawSine},
      {"square", QT_TRANSLATE_NOOP("Symbols", "Square wave source"), sources, "analog pulse voltage signal generator", false, uprightPins, sourceCircle, drawSquare},
      {"voltmeter", QT_TRANSLATE_NOOP("Symbols", "Voltmeter"), meters, "analog measure volt multimeter", false, meterPins, meterBody, drawMeter<'V'>, meterIcon<'V'>},
      {"ammeter", QT_TRANSLATE_NOOP("Symbols", "Ammeter"), meters, "analog measure current ampere multimeter", false, meterPins, meterBody, drawMeter<'A'>, meterIcon<'A'>},
  });
  addBoardSymbols(all);
  addModuleSymbols(all);
  addDisplaySymbols(all);
  addMotorSymbols(all);
  addNetworkSymbols(all);
  addSensorSymbols(all);
  addOutputSymbols(all);
}

} // namespace app
