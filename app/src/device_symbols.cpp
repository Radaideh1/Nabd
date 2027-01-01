// SPDX-License-Identifier: GPL-3.0-or-later
// Sensors, switches, lamps, motors and analog chips.
#include "symbol_drawing.h"

#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace app {
namespace {

using core::Params;

bool isOn(const Params &p, const SymbolState &state) { return state.value.value_or(p.initial) == core::Logic::One; }

void setWidth(QPainter &g, double width) {
  QPen pen = g.pen();
  pen.setWidthF(width);
  g.setPen(pen);
}

void arrow(QPainter &g, QPointF from, QPointF to, double size = 0.5) {
  g.save();
  setWidth(g, kThin);
  g.drawLine(from, to);
  g.translate(to);
  g.rotate(std::atan2(to.x() - from.x(), from.y() - to.y()) * 180 / 3.14159265358979);
  g.setBrush(g.pen().color());
  g.drawPolygon(QPolygonF({{0, 0}, {-size * 0.5, size}, {size * 0.5, size}}));
  g.restore();
}

// Light that falls on something at this point, from the upper left.
void lightAt(QPainter &g, QPointF at) {
  for (const double shift : {-0.45, 0.45}) arrow(g, at + QPointF(shift - 0.8, -1.2), at + QPointF(shift, 0));
}

// --- Sliders ---

template <int XTenths, int YTenths> std::optional<Choice> sliderNear(QPointF at) { return sliderAt(at, {XTenths / 10.0, YTenths / 10.0}); }

// --- Sensors with two pins ---

std::vector<PinShape> acrossPins(const Params &) { return {{{-3, 0}, kLeft}, {{3, 0}, kRight}}; }
constexpr double kBelow = 1.7; // the slider
QRectF sensorBody(const Params &) { return {-2.1, -1.9, 4.2, 5.2}; }

void resistorBox(QPainter &g, const SymbolColors &colors) {
  line(g, -3, 0, -2, 0);
  line(g, 2, 0, 3, 0);
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-2, -0.6, 4, 1.2));
}

enum class Feels { Light, Cold, Warm, Force, Bend };
template <Feels What> void drawResistive(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  resistorBox(g, colors);
  if constexpr (What == Feels::Light) lightAt(g, {0, -0.7});
  if constexpr (What == Feels::Cold || What == Feels::Warm) {
    g.save();
    setWidth(g, kThin);
    g.drawPolyline(QPolygonF({{-1.7, 1}, {-1.1, 1}, {0.7, -1.1}}));
    g.restore();
    drawText(g, What == Feels::Cold ? "\u2212t\u00B0" : "+t\u00B0", {1.45, -1.25}, state.rotation, 11);
  }
  if constexpr (What == Feels::Force) {
    arrow(g, {0, -1.8}, {0, -0.65}, 0.6);
    drawText(g, "F", {0.8, -1.3}, state.rotation, 11);
  }
  if constexpr (What == Feels::Bend) {
    QPainterPath bend({-1.4, -0.9});
    bend.quadTo({0, -2.3}, {1.4, -0.9});
    g.setBrush(Qt::NoBrush);
    g.drawPath(bend);
  }
  drawSlider(g, p, colors, state, {0, kBelow});
}

void drawPhotoDiode(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  line(g, -3, 0, -0.8, 0);
  line(g, 0.8, 0, 3, 0);
  g.setBrush(colors.fill);
  g.drawPolygon(QPolygonF({{-0.8, -0.85}, {-0.8, 0.85}, {0.8, 0}}));
  line(g, 0.8, -0.85, 0.8, 0.85);
  lightAt(g, {0.1, -0.7});
  drawSlider(g, p, colors, state, {0, kBelow});
}

std::vector<PinShape> photoTransistorPins(const Params &) { return {{{1, -3}, kUp}, {{1, 3}, kDown}}; }
QRectF photoTransistorBody(const Params &) { return {-5.4, -2.2, 7.9, 4.6}; }
constexpr int kLeftSlider = -34, kLeftSliderY = 8; // tenths
void drawPhotoTransistor(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0.3, 0), 2.1, 2.1);
  line(g, -0.6, -1.2, -0.6, 1.2);
  for (const double side : {-1.0, 1.0}) g.drawPolyline(QPolygonF({{-0.6, side * 0.5}, {1, side * 1.4}, {1, side * 3}}));
  arrow(g, {-0.6, 0.5}, {0.85, 1.31}, 0.8);
  lightAt(g, {-1.7, -0.6});
  drawSlider(g, p, colors, state, {kLeftSlider / 10.0, kLeftSliderY / 10.0});
}

void drawMicrophone(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  line(g, -3, 0, -1.2, 0);
  line(g, 1.2, 0, 3, 0);
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0, 0), 1.2, 1.2);
  line(g, -1.2, -1.3, 1.2, -1.3);
  drawText(g, "+", {-1.8, -0.7}, state.rotation, 11);
  drawSlider(g, p, colors, state, {0, kBelow});
}

// --- Contacts ---

void openContact(QPainter &g, const SymbolColors &colors, bool closed) {
  line(g, -3, 0, -1.3, 0);
  line(g, 1.3, 0, 3, 0);
  if (closed) line(g, -1.3, 0, 1.3, 0);
  else line(g, -1.3, 0, 1.1, -0.9);
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(-1.3, 0), 0.22, 0.22);
  g.drawEllipse(QPointF(1.3, 0), 0.22, 0.22);
}

QRectF contactBody(const Params &) { return {-2.2, -2.3, 4.4, 3.4}; }
void drawMagnet(QPainter &g, const SymbolState &state, double y, const SymbolColors &colors) {
  g.save();
  setWidth(g, kThin);
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-1.3, y - 0.4, 2.6, 0.8));
  line(g, 0, y - 0.4, 0, y + 0.4);
  drawText(g, "N", {-0.65, y}, state.rotation, 7);
  drawText(g, "S", {0.65, y}, state.rotation, 7);
  g.restore();
}
void drawReed(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-2, -1.05, 4, 1.9), 0.95, 0.95);
  openContact(g, colors, isOn(p, state));
  if (isOn(p, state)) drawMagnet(g, state, -1.75, colors); // comes near
}
void drawTilt(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  const bool on = isOn(p, state);
  line(g, -3, 0, -1.6, 0);
  line(g, 1.6, 0, 3, 0);
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-1.9, -1, 3.8, 2), 0.4, 0.4);
  for (const double y : {-0.45, 0.45}) line(g, 0.9, y, 1.6, y); // two wires that a ball joins
  line(g, 1.6, -0.45, 1.6, 0.45);
  g.setBrush(colors.line);
  g.drawEllipse(QPointF(on ? 0.45 : -1.1, 0), 0.45, 0.45);
  if (on) line(g, -1.6, 0, 0, 0);
}
void drawVibration(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  openContact(g, colors, isOn(p, state));
  g.setBrush(Qt::NoBrush);
  setWidth(g, kThin);
  for (const double y : {-1.9, -1.4}) { // a trembling line
    QPainterPath wave({-1.2, y});
    for (int i = 0; i < 4; ++i) wave.quadTo({-0.9 + 0.6 * i, y + (i % 2 ? 0.45 : -0.45)}, {-0.6 + 0.6 * i, y});
    g.drawPath(wave);
  }
}
void drawPushContact(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  const double y = isOn(p, state) ? 0 : -0.8;
  line(g, -3, 0, -1.3, 0);
  line(g, 1.3, 0, 3, 0);
  line(g, -1.4, y, 1.4, y);
  line(g, 0, y, 0, y - 1);
  line(g, -0.6, y - 1, 0.6, y - 1);
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(-1.3, 0), 0.22, 0.22);
  g.drawEllipse(QPointF(1.3, 0), 0.22, 0.22);
}

std::vector<PinShape> changeoverPins(const Params &) { return {{{-3, 0}, kLeft}, {{3, -1}, kRight}, {{3, 1}, kRight}}; }
QRectF changeoverBody(const Params &) { return {-2, -1.6, 4, 3.2}; }
void drawChangeover(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  const double y = isOn(p, state) ? -1 : 1;
  line(g, -3, 0, -1.3, 0);
  for (const double side : {-1.0, 1.0}) line(g, 1.3, side, 3, side);
  line(g, -1.3, 0, 1.2, y);
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(-1.3, 0), 0.22, 0.22);
  for (const double side : {-1.0, 1.0}) g.drawEllipse(QPointF(1.3, side), 0.22, 0.22);
}

std::vector<PinShape> relayPins(const Params &) { return {{{-3, -4}, kUp}, {{-3, 4}, kDown}, {{2, 4}, kDown}, {{3, -4}, kUp}, {{1, -4}, kUp}}; }
QRectF relayBody(const Params &) { return {-4.3, -3, 8.6, 6}; }
void drawRelay(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(relayBody(p), 0.4, 0.4);
  line(g, -3, -4, -3, -1.1);
  line(g, -3, 1.1, -3, 4);
  g.drawRect(QRectF(-3.9, -1.1, 1.8, 2.2));
  line(g, -3.9, 0.6, -2.1, -0.6);
  const double x = state.moved ? 3 : 1;
  line(g, 2, 4, 2, 1.3);
  line(g, 3, -4, 3, -1.3);
  line(g, 1, -4, 1, -1.3);
  line(g, 2, 1.3, x, -1.2);
  g.save();
  g.setPen(QPen(g.pen().color(), kThin, Qt::DashLine));
  line(g, -2.1, 0, (2 + x) / 2, 0);
  g.restore();
  for (const QPointF at : {QPointF(2, 1.3), QPointF(3, -1.3), QPointF(1, -1.3)}) g.drawEllipse(at, 0.22, 0.22);
}

QRectF fuseBody(const Params &) { return {-2, -0.8, 4, 1.6}; }
void drawFuse(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  resistorBox(g, colors);
  if (!state.moved) return line(g, -2, 0, 2, 0);
  line(g, -2, 0, -0.9, 0); // the wire is gone in the middle
  line(g, 0.9, 0, 2, 0);
  for (const double side : {-1.0, 1.0}) line(g, -0.35, -0.35 * side, 0.35, 0.35 * side);
}

// --- Modules: plus on top, the output on the right, minus at the bottom ---

std::vector<PinShape> modulePins(const Params &) { return {{{0, -4}, kUp}, {{4, 0}, kRight}, {{0, 4}, kDown}}; }
QRectF moduleBody(const Params &) { return {-3, -3, 6, 6}; }
void moduleBox(QPainter &g, const SymbolColors &colors, const SymbolState &state, const char *name) {
  line(g, 0, -4, 0, -3);
  line(g, 0, 3, 0, 4);
  line(g, 3, 0, 4, 0);
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-3, -3, 6, 6), 0.4, 0.4);
  drawText(g, "+", {-0.7, -3.5}, state.rotation, 11);
  drawText(g, "\u2212", {-0.7, 3.5}, state.rotation, 11);
  drawText(g, name, {0, -2}, along(state), 12);
}
constexpr int kInside = 9; // tenths: the slider in a module

enum class Shows { Warmth, Moisture, Level, Rain, Gas };
void drop(QPainter &g, QPointF top, double size) {
  QPainterPath path(top);
  path.cubicTo(top + QPointF(size * 0.2, size * 0.5), top + QPointF(size * 0.55, size * 0.7), top + QPointF(0, size * 1.3));
  path.cubicTo(top + QPointF(-size * 0.55, size * 0.7), top + QPointF(-size * 0.2, size * 0.5), top);
  g.drawPath(path);
}
template <Shows What> void drawModule(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  static constexpr const char *kNames[] = {"", "SOIL", "LEVEL", "RAIN", "GAS"};
  moduleBox(g, colors, state, kNames[static_cast<int>(What)]);
  g.save();
  setWidth(g, kThin);
  if constexpr (What == Shows::Moisture) drop(g, {0, -1.3}, 0.9);
  if constexpr (What == Shows::Rain)
    for (const double x : {-0.9, 0.0, 0.9}) drop(g, {x, -1.2}, 0.7);
  if constexpr (What == Shows::Level) {
    line(g, -1.1, -1.3, -1.1, -0.1);
    line(g, 1.1, -1.3, 1.1, -0.1);
    line(g, -1.1, -0.1, 1.1, -0.1);
    const double y = -0.1 - 1.1 * percentOf(p, state) / 100;
    g.fillRect(QRectF(-1.1, y, 2.2, -0.1 - y), QColor(0x3D, 0x8B, 0xFF, 160));
  }
  if constexpr (What == Shows::Gas)
    for (const QPointF at : {QPointF(-0.8, -0.5), QPointF(0, -1), QPointF(0.8, -0.5)}) g.drawEllipse(at, 0.3, 0.3);
  g.restore();
  drawSlider(g, p, colors, state, {0, kInside / 10.0});
}
template <bool Cold> void drawThermometer(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  moduleBox(g, colors, state, Cold ? "TMP36" : "LM35");
  g.save();
  setWidth(g, kThin);
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-0.8, -1, 1.6, 0.5), 0.25, 0.25); // a small thermometer that lies down
  g.setBrush(QColor(0xFF, 0x3B, 0x30));
  g.drawEllipse(QPointF(-0.9, -0.75), 0.4, 0.4);
  g.fillRect(QRectF(-0.7, -0.87, 0.1 + 1.3 * percentOf(p, state) / 100, 0.24), QColor(0xFF, 0x3B, 0x30));
  g.restore();
  drawSlider(g, p, colors, state, {0, kInside / 10.0});
}

void drawHall(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  moduleBox(g, colors, state, "HALL");
  const bool on = isOn(p, state);
  g.drawRect(QRectF(-0.7, 1, 1.4, 1.2));
  if (on) drawMagnet(g, state, 0.2, colors);
  else drawText(g, "no magnet", {0, -0.2}, along(state), 9);
}
void drawTouch(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  moduleBox(g, colors, state, "TOUCH");
  const bool on = isOn(p, state);
  for (const double r : {1.5, 1.0}) g.drawEllipse(QPointF(0, 0.7), r, r);
  if (on) g.setBrush(state.lit);
  g.drawEllipse(QPointF(0, 0.7), 0.5, 0.5);
}
void drawMotion(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  moduleBox(g, colors, state, "PIR");
  const bool on = isOn(p, state);
  if (on) g.setBrush(state.lit);
  g.drawEllipse(QPointF(0, -0.5), 0.45, 0.45); // a person
  g.drawPolygon(QPolygonF({{-0.7, 1.9}, {-0.5, 0.2}, {0.5, 0.2}, {0.7, 1.9}}));
  if (!on) return;
  g.setBrush(Qt::NoBrush);
  for (const double r : {1.3, 1.9}) {
    g.drawArc(QRectF(-r, 0.6 - r, 2 * r, 2 * r), -30 * 16, 60 * 16);
    g.drawArc(QRectF(-r, 0.6 - r, 2 * r, 2 * r), 150 * 16, 60 * 16);
  }
}

// --- Lamps, motors, sound ---

// Light behind a symbol; `bright` from 0 to 1.
void glow(QPainter &g, QColor color, double bright, double radius) {
  g.save();
  g.setPen(Qt::NoPen);
  color.setAlphaF(static_cast<float>(0.12 + 0.45 * bright));
  g.setBrush(color);
  g.drawEllipse(QPointF(0, 0), radius, radius);
  g.restore();
}
void rays(QPainter &g, double from, double length) {
  g.save();
  setWidth(g, kThin);
  for (int i = 0; i < 8; ++i) {
    const QTransform turn = QTransform().rotate(22.5 + 45 * i);
    g.drawLine(turn.map(QPointF(from, 0)), turn.map(QPointF(from + length, 0)));
  }
  g.restore();
}

QRectF lampBody(const Params &) { return {-2.2, -2.2, 4.4, 4.4}; }
void drawLamp(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  const double bright = std::pow(std::clamp(state.load * 2, 0.0, 1.0), 0.7);
  const bool lit = bright > 0.05;
  if (lit) glow(g, QColor(0xFF, 0xC4, 0x00), bright, 2.2);
  line(g, -3, 0, -1.3, 0);
  line(g, 1.3, 0, 3, 0);
  QColor inside(0xFF, 0xD0, 0x30);
  inside.setAlphaF(static_cast<float>(bright));
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0, 0), 1.3, 1.3);
  if (lit) g.setBrush(inside);
  g.drawEllipse(QPointF(0, 0), 1.3, 1.3);
  for (const double side : {-1.0, 1.0}) line(g, -0.92, -0.92 * side, 0.92, 0.92 * side);
  if (lit) rays(g, 1.55, 0.2 + 0.45 * bright);
}

std::vector<PinShape> colorPins(const Params &) { return {{{-4, -2}, kLeft}, {{-4, 0}, kLeft}, {{-4, 2}, kLeft}, {{4, 0}, kRight}}; }
void drawColors(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-3, -3, 6, 6), 0.4, 0.4);
  line(g, 3, 0, 4, 0);
  const auto part = [&state](std::size_t pin) { // of the light
    if (pin >= state.currents.size() || state.values.empty()) return 0.0;
    return std::pow(std::clamp(state.currents[pin] / state.values[0], 0.0, 1.0), 0.4);
  };
  const double red = part(0), green = part(1), blue = part(2), most = std::max({red, green, blue});
  constexpr const char *kNames[] = {"R", "G", "B"};
  for (int i = 0; i < 3; ++i) {
    line(g, -4, 2 * i - 2, -3, 2 * i - 2);
    drawText(g, kNames[i], {-2.4, 2.0 * i - 2}, state.rotation, 11);
  }
  drawText(g, "\u2212", {2.4, 0}, state.rotation, 12);
  if (most > 0.1) {
    const auto level = [most](double v) { return static_cast<int>(std::lround(255 * v / most)); };
    const QColor light(level(red), level(green), level(blue));
    g.save();
    g.translate(0.1, 0);
    glow(g, light, most, 2);
    QColor inside = light;
    inside.setAlphaF(static_cast<float>(0.3 + 0.7 * most));
    g.setBrush(inside);
    g.drawEllipse(QPointF(0, 0), 1.1, 1.1);
    rays(g, 1.3, 0.2 + 0.4 * most);
    g.restore();
  } else {
    g.drawEllipse(QPointF(0.1, 0), 1.1, 1.1);
  }
}

QRectF buzzerBody(const Params &) { return {-2, -2.4, 4, 3.8}; }
void drawBuzzer(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  line(g, -3, 0, -1.2, 0);
  line(g, 1.2, 0, 3, 0);
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0, 0), 1.2, 1.2);
  g.setBrush(colors.line);
  g.drawEllipse(QPointF(0, 0), 0.25, 0.25);
  drawText(g, "+", {-1.9, -0.7}, state.rotation, 12);
  if (state.load * 1.6 < 0.6) return; // too little to make it sound
  g.setBrush(Qt::NoBrush);
  for (const double r : {1.65, 2.15}) g.drawArc(QRectF(-r, -r, 2 * r, 2 * r), 50 * 16, 80 * 16);
}

constexpr int kMotorSlider = 26; // tenths
QRectF motorBody(const Params &) { return {-2.1, -1.8, 4.2, 6}; }
void drawMotor(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  line(g, -3, 0, -1.7, 0);
  line(g, 1.7, 0, 3, 0);
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0, 0), 1.7, 1.7);
  drawText(g, "M", {0, 0}, state.rotation, 15);
  g.save();
  g.rotate(state.turn);
  g.setBrush(colors.line);
  g.drawEllipse(QPointF(0, -1.25), 0.22, 0.22); // a mark on the shaft
  g.restore();
  drawText(g, "+", {-2.4, -0.7}, state.rotation, 12);
  SymbolState below = state;
  below.chosen = state.reading;
  drawSlider(g, p, colors, below, {0, kMotorSlider / 10.0});
}
QRectF turnerBody(const Params &) { return {-2.1, -2, 4.2, 5}; }
template <bool Pump> void drawTurner(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  line(g, -3, 0, -1.9, 0);
  line(g, 1.9, 0, 3, 0);
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0, 0), 1.9, 1.9);
  g.save();
  g.rotate(state.turn);
  for (int blade = 0; blade < (Pump ? 4 : 3); ++blade) {
    QPainterPath path({0, 0});
    if constexpr (Pump) path.quadTo({0.9, -0.7}, {0.5, -1.6});
    else path.cubicTo({0.1, -1.2}, {1.1, -1.7}, {1.2, -0.9}), path.closeSubpath();
    g.drawPath(path);
    g.rotate(Pump ? 90 : 120);
  }
  g.setBrush(colors.line);
  g.drawEllipse(QPointF(0, 0), 0.3, 0.3);
  g.restore();
  drawText(g, "+", {-2.5, -0.7}, state.rotation, 12);
  drawText(g, state.reading.c_str(), {0, 2.5}, along(state), 11);
}

QRectF solenoidBody(const Params &) { return {-2.2, -2.3, 5, 2.9}; }
void drawSolenoid(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  line(g, -3, 0, -2, 0);
  line(g, 2, 0, 3, 0);
  g.setBrush(Qt::NoBrush);
  for (int i = 0; i < 4; ++i) g.drawArc(QRectF(-2 + i, -0.6, 1, 1.2), 0, 180 * 16);
  const double x = state.load * 1.6 > 0.6 ? -1.6 : -0.6; // it pulls its core in
  g.setBrush(colors.fill);
  g.drawRect(QRectF(x, -1.7, 3.2, 0.7));
}

// --- Chips ---

std::vector<PinShape> amplifierPins(const Params &) { return {{{-4, 1}, kLeft}, {{-4, -1}, kLeft}, {{4, 0}, kRight}, {{0, -4}, kUp}, {{0, 4}, kDown}}; }
QRectF amplifierBody(const Params &) { return {-3, -3, 6, 6}; }
template <bool Comparator> void drawAmplifier(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  line(g, 0, -4, 0, -1.5);
  line(g, 0, 1.5, 0, 4);
  for (const double y : {-1.0, 1.0}) line(g, -4, y, -3, y);
  line(g, 3, 0, 4, 0);
  g.setBrush(colors.fill);
  g.drawPolygon(QPolygonF({{-3, -3}, {3, 0}, {-3, 3}}));
  drawText(g, "\u2212", {-2.3, -1}, state.rotation, 14);
  drawText(g, "+", {-2.3, 1}, state.rotation, 14);
  drawText(g, "+", {0.7, -3.2}, state.rotation, 11);
  drawText(g, "\u2212", {0.7, 3.2}, state.rotation, 11);
  if constexpr (Comparator) { // it knows only two values
    setWidth(g, kThin);
    g.drawPolyline(QPolygonF({{-1.2, 0.5}, {-0.4, 0.5}, {-0.4, -0.5}, {0.4, -0.5}}));
  }
}

std::vector<PinShape> couplerPins(const Params &) { return {{{-4, -2}, kLeft}, {{-4, 2}, kLeft}, {{4, -2}, kRight}, {{4, 2}, kRight}}; }
void drawCoupler(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-3, -3, 6, 6), 0.4, 0.4);
  g.drawPolyline(QPolygonF({{-4, -2}, {-1.9, -2}, {-1.9, 2}, {-4, 2}}));
  g.drawPolygon(QPolygonF({{-2.6, -0.6}, {-1.2, -0.6}, {-1.9, 0.6}}));
  line(g, -2.6, 0.6, -1.2, 0.6);
  line(g, 0.9, -1, 0.9, 1);
  g.drawPolyline(QPolygonF({{0.9, -0.4}, {2, -1.2}, {2, -2}, {4, -2}}));
  g.drawPolyline(QPolygonF({{0.9, 0.4}, {2, 1.2}, {2, 2}, {4, 2}}));
  arrow(g, {0.9, 0.4}, {1.95, 1.16}, 0.7);
  for (const double y : {-0.4, 0.3}) arrow(g, {-0.9, y}, {0.6, y}, 0.45);
  if (state.load > 0.02) drawText(g, "on", {-0.1, -1.4}, state.rotation, 9);
}

std::vector<PinShape> driverPins(const Params &) {
  std::vector<PinShape> pins;
  for (int i = 0; i < 8; ++i) pins.push_back({{-5, 2 * i - 7}, kLeft});
  for (int i = 0; i < 8; ++i) pins.push_back({{5, 7 - 2 * i}, kRight});
  return pins;
}
QRectF driverBody(const Params &) { return {-4, -8, 8, 16}; }
void drawDriver(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(driverBody(p), 0.4, 0.4);
  drawText(g, "ULN2003", {0, 0}, state.rotation + 1, 14);
  for (int i = 0; i < 8; ++i) {
    const double y = 2 * i - 7;
    line(g, -5, y, -4, y);
    line(g, 4, y, 5, y);
    const std::string number = std::to_string(i + 1);
    drawText(g, i < 7 ? ("I" + number).c_str() : "\u2212", {-3.2, y}, state.rotation, 11);
    drawText(g, i < 7 ? ("O" + number).c_str() : "COM", {i < 7 ? 3.1 : 2.8, y}, state.rotation, i < 7 ? 11 : 9);
  }
}
void driverIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-2, -2.2, 4, 4.4));
  for (int i = 0; i < 4; ++i)
    for (const double side : {-1.0, 1.0}) line(g, 2 * side, i * 1.1 - 1.65, 2.8 * side, i * 1.1 - 1.65);
  drawText(g, "ULN", {0, 0}, 0, 14);
}

// GND, TRIG, OUT, RESET, CTRL, THR, DIS, VCC: placed as schematics usually do.
std::vector<PinShape> timerPins(const Params &) {
  return {{{-2, 7}, kDown}, {{-6, 3}, kLeft}, {{6, 0}, kRight}, {{2, -7}, kUp}, {{2, 7}, kDown}, {{-6, 0}, kLeft}, {{-6, -3}, kLeft}, {{-2, -7}, kUp}};
}
QRectF timerBody(const Params &) { return {-4.5, -5.5, 9, 11}; }
void drawTimer(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(timerBody(p), 0.4, 0.4);
  drawText(g, "555", {0.6, 1.8}, state.rotation, 18);
  for (const double y : {-3.0, 0.0, 3.0}) line(g, -6, y, -4.5, y);
  line(g, 4.5, 0, 6, 0);
  for (const double x : {-2.0, 2.0}) line(g, x, -7, x, -5.5), line(g, x, 7, x, 5.5);
  drawText(g, "DIS", {-3.1, -3}, state.rotation, 11);
  drawText(g, "THR", {-3.1, 0}, state.rotation, 11);
  drawText(g, "TRIG", {-2.8, 3}, state.rotation, 11);
  drawText(g, "OUT", {3.1, 0}, state.rotation, 11);
  drawText(g, "VCC", {-2, -4.4}, state.rotation, 11);
  drawText(g, "RST", {2, -4.4}, state.rotation, 11);
  drawText(g, "GND", {-2, 4.4}, state.rotation, 11);
  drawText(g, "CTL", {2, 4.4}, state.rotation, 11);
}
void timerIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-2.4, -2.2, 4.8, 4.4));
  for (int i = 0; i < 4; ++i)
    for (const double side : {-1.0, 1.0}) line(g, 2.4 * side, i * 1.1 - 1.65, 3.2 * side, i * 1.1 - 1.65);
  drawText(g, "555", {0, 0}, 0, 16);
}

std::vector<PinShape> regulatorPins(const Params &) { return {{{-4, 0}, kLeft}, {{4, 0}, kRight}, {{0, 3}, kDown}}; }
QRectF regulatorBody(const Params &) { return {-3, -2, 6, 4}; }
enum class Holds { Five, Twelve, ThreePointThree, Any };
template <Holds What> void drawRegulator(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  static constexpr const char *kNames[] = {"7805", "7812", "AMS1117", "LM317"}, *const kVolts[] = {"5 V", "12 V", "3.3 V", "adjust"};
  line(g, -4, 0, -3, 0);
  line(g, 3, 0, 4, 0);
  line(g, 0, 2, 0, 3);
  g.setBrush(colors.fill);
  g.drawRoundedRect(regulatorBody(p), 0.4, 0.4);
  drawText(g, kNames[static_cast<int>(What)], {0, -0.9}, along(state), What == Holds::ThreePointThree ? 11 : 13);
  drawText(g, kVolts[static_cast<int>(What)], {0, 0.8}, along(state), 11);
}

template <std::size_t Count> void append(std::vector<Symbol> &all, const Symbol (&list)[Count]) { all.insert(all.end(), std::begin(list), std::end(list)); }

} // namespace

void addSwitchSymbols(std::vector<Symbol> &all, const char *category) {
  append(all, {
      {"pushcontact", QT_TRANSLATE_NOOP("Symbols", "Push button in a line"), category, "analog contact momentary press", false, acrossPins, contactBody, drawPushContact},
      {"changeover", QT_TRANSLATE_NOOP("Symbols", "Changeover switch"), category, "analog contact spdt toggle two ways", false, changeoverPins, changeoverBody, drawChangeover},
      {"relay", QT_TRANSLATE_NOOP("Symbols", "Relay"), category, "analog coil contact spdt load mains module", false, relayPins, relayBody, drawRelay},
      {"fuse", QT_TRANSLATE_NOOP("Symbols", "Fuse"), category, "analog protection overcurrent melt", false, acrossPins, fuseBody, drawFuse},
  });
}

void addAnalogChipSymbols(std::vector<Symbol> &all) {
  static const char *const chips = QT_TRANSLATE_NOOP("Symbols", "Analog chips");
  append(all, {
      {"timer555", QT_TRANSLATE_NOOP("Symbols", "555 timer"), chips, "analog ne555 oscillator astable monostable pulse blink", false, timerPins, timerBody, drawTimer, timerIcon},
      {"opamp", QT_TRANSLATE_NOOP("Symbols", "Op-amp"), chips, "analog operational amplifier lm358 lm324 tl072 follower", false, amplifierPins, amplifierBody, drawAmplifier<false>},
      {"comparator", QT_TRANSLATE_NOOP("Symbols", "Comparator"), chips, "analog lm393 lm339 threshold open collector schmitt", false, amplifierPins, amplifierBody, drawAmplifier<true>},
      {"optocoupler", QT_TRANSLATE_NOOP("Symbols", "Optocoupler"), chips, "analog opto isolator pc817 4n25 insulation", false, couplerPins, moduleBody, drawCoupler, nullptr, nullptr, nullptr, true},
      {"uln2003", QT_TRANSLATE_NOOP("Symbols", "ULN2003 driver"), chips, "analog darlington array relay stepper motor open collector", false, driverPins, driverBody, drawDriver, driverIcon},
      {"reg7805", QT_TRANSLATE_NOOP("Symbols", "7805 regulator, 5 V"), chips, "analog voltage power supply linear lm7805", false, regulatorPins, regulatorBody, drawRegulator<Holds::Five>},
      {"reg7812", QT_TRANSLATE_NOOP("Symbols", "7812 regulator, 12 V"), chips, "analog voltage power supply linear lm7812", false, regulatorPins, regulatorBody, drawRegulator<Holds::Twelve>},
      {"reg1117", QT_TRANSLATE_NOOP("Symbols", "AMS1117 regulator, 3.3 V"), chips, "analog voltage power supply ldo low dropout esp32", false, regulatorPins, regulatorBody, drawRegulator<Holds::ThreePointThree>},
      {"reg317", QT_TRANSLATE_NOOP("Symbols", "LM317 regulator, adjustable"), chips, "analog voltage power supply linear", false, regulatorPins, regulatorBody, drawRegulator<Holds::Any>},
  });
}

void addSensorSymbols(std::vector<Symbol> &all) {
  static const char *const sensors = QT_TRANSLATE_NOOP("Symbols", "Sensors");
  constexpr auto below = sliderNear<0, 17>;
  constexpr auto inside = sliderNear<0, kInside>;
  append(all, {
      {"photoresistor", QT_TRANSLATE_NOOP("Symbols", "Photo resistor"), sensors, "analog iot light ldr gl5528", false, acrossPins, sensorBody, drawResistive<Feels::Light>, nullptr, below},
      {"photodiode", QT_TRANSLATE_NOOP("Symbols", "Photo diode"), sensors, "analog iot light bpw34 solar cell", false, acrossPins, sensorBody, drawPhotoDiode, nullptr, below},
      {"phototransistor", QT_TRANSLATE_NOOP("Symbols", "Photo transistor"), sensors, "analog iot light temt6000", false, photoTransistorPins, photoTransistorBody, drawPhotoTransistor, nullptr, sliderNear<kLeftSlider, kLeftSliderY>},
      {"ntc", QT_TRANSLATE_NOOP("Symbols", "NTC thermistor"), sensors, "analog iot temperature heat 10k", false, acrossPins, sensorBody, drawResistive<Feels::Cold>, nullptr, below},
      {"ptc", QT_TRANSLATE_NOOP("Symbols", "PTC thermistor"), sensors, "analog iot temperature heat protection", false, acrossPins, sensorBody, drawResistive<Feels::Warm>, nullptr, below},
      {"lm35", QT_TRANSLATE_NOOP("Symbols", "LM35 temperature sensor"), sensors, "analog iot celsius", false, modulePins, moduleBody, drawThermometer<false>, nullptr, inside},
      {"tmp36", QT_TRANSLATE_NOOP("Symbols", "TMP36 temperature sensor"), sensors, "analog iot celsius", false, modulePins, moduleBody, drawThermometer<true>, nullptr, inside},
      {"moisture", QT_TRANSLATE_NOOP("Symbols", "Soil moisture sensor"), sensors, "analog iot water plant garden", false, modulePins, moduleBody, drawModule<Shows::Moisture>, nullptr, inside},
      {"waterlevel", QT_TRANSLATE_NOOP("Symbols", "Water level sensor"), sensors, "analog iot tank", false, modulePins, moduleBody, drawModule<Shows::Level>, nullptr, inside},
      {"rain", QT_TRANSLATE_NOOP("Symbols", "Rain sensor"), sensors, "analog iot weather water", false, modulePins, moduleBody, drawModule<Shows::Rain>, nullptr, inside},
      {"gas", QT_TRANSLATE_NOOP("Symbols", "Gas sensor"), sensors, "analog iot smoke air quality mq2 mq-2 mq135", false, modulePins, moduleBody, drawModule<Shows::Gas>, nullptr, inside},
      {"force", QT_TRANSLATE_NOOP("Symbols", "Force sensor"), sensors, "analog iot fsr402 pressure weight", false, acrossPins, sensorBody, drawResistive<Feels::Force>, nullptr, below},
      {"flex", QT_TRANSLATE_NOOP("Symbols", "Flex sensor"), sensors, "analog iot bend angle glove", false, acrossPins, sensorBody, drawResistive<Feels::Bend>, nullptr, below},
      {"microphone", QT_TRANSLATE_NOOP("Symbols", "Microphone"), sensors, "analog iot sound electret loudness", false, acrossPins, sensorBody, drawMicrophone, nullptr, below},
      {"reed", QT_TRANSLATE_NOOP("Symbols", "Reed switch"), sensors, "analog iot magnet door window contact", false, acrossPins, contactBody, drawReed},
      {"hall", QT_TRANSLATE_NOOP("Symbols", "Hall sensor"), sensors, "analog iot magnet a3144 speed", false, modulePins, moduleBody, drawHall},
      {"tilt", QT_TRANSLATE_NOOP("Symbols", "Tilt switch"), sensors, "analog iot ball angle sw-520d", false, acrossPins, contactBody, drawTilt},
      {"vibration", QT_TRANSLATE_NOOP("Symbols", "Vibration sensor"), sensors, "analog iot shock knock sw-420", false, acrossPins, contactBody, drawVibration},
      {"touch", QT_TRANSLATE_NOOP("Symbols", "Touch sensor"), sensors, "analog iot finger capacitive ttp223", false, modulePins, moduleBody, drawTouch},
      {"motion", QT_TRANSLATE_NOOP("Symbols", "Motion sensor"), sensors, "analog iot pir hc-sr501 infrared person alarm", false, modulePins, moduleBody, drawMotion},
  });
}

void addOutputSymbols(std::vector<Symbol> &all) {
  static const char *const outputs = QT_TRANSLATE_NOOP("Symbols", "Lamps, motors and sound");
  append(all, {
      {"lamp", QT_TRANSLATE_NOOP("Symbols", "Lamp"), outputs, "analog iot light bulb", false, acrossPins, lampBody, drawLamp, nullptr, nullptr, nullptr, true},
      {"rgbled", QT_TRANSLATE_NOOP("Symbols", "RGB LED"), outputs, "analog iot light color red green blue common cathode", false, colorPins, moduleBody, drawColors},
      {"buzzer", QT_TRANSLATE_NOOP("Symbols", "Buzzer"), outputs, "analog iot sound beep alarm active", false, acrossPins, buzzerBody, drawBuzzer, nullptr, nullptr, nullptr, true},
      {"motor", QT_TRANSLATE_NOOP("Symbols", "DC motor"), outputs, "analog iot robot wheel speed", false, acrossPins, motorBody, drawMotor, nullptr, sliderNear<0, kMotorSlider>},
      {"fan", QT_TRANSLATE_NOOP("Symbols", "Fan"), outputs, "analog iot motor cooling air", false, acrossPins, turnerBody, drawTurner<false>},
      {"pump", QT_TRANSLATE_NOOP("Symbols", "Water pump"), outputs, "analog iot motor watering plant", false, acrossPins, turnerBody, drawTurner<true>},
      {"solenoid", QT_TRANSLATE_NOOP("Symbols", "Solenoid"), outputs, "analog iot coil valve lock magnet", false, acrossPins, solenoidBody, drawSolenoid, nullptr, nullptr, nullptr, true},
  });
}

} // namespace app
