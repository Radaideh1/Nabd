// SPDX-License-Identifier: GPL-3.0-or-later
// Servos and stepper motors, which show where their shaft stands, and the drivers
// of motors: boxes with the names of the pins.
#include "symbol_drawing.h"

#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace app {
namespace {

using core::Params;

struct Pin {
  const char *name;
  int side; // -1 is left
  int y;
};

// --- Drivers ---

struct Driver {
  const char *name, *sign; // the sign is for the palette
  std::span<const Pin> pins = {};
  int bottom; // half of the height
};
constexpr double kHalf = 5; // of the width

constexpr Pin kL298n[] = {{"12V", -1, -8}, {"GND", -1, -6}, {"5V", -1, -4}, {"ENA", -1, -2}, {"IN1", -1, 0}, {"IN2", -1, 2}, {"IN3", -1, 4}, {"IN4", -1, 6}, {"ENB", -1, 8},
                          {"OUT1", 1, -8}, {"OUT2", 1, -2}, {"OUT3", 1, 2}, {"OUT4", 1, 8}};
constexpr Pin kL293d[] = {{"EN1", -1, -7}, {"IN1", -1, -5}, {"OUT1", -1, -3}, {"GND", -1, -1}, {"GND", -1, 1}, {"OUT2", -1, 3}, {"IN2", -1, 5}, {"VCC2", -1, 7},
                          {"EN2", 1, 7}, {"IN3", 1, 5}, {"OUT3", 1, 3}, {"GND", 1, 1}, {"GND", 1, -1}, {"OUT4", 1, -3}, {"IN4", 1, -5}, {"VCC1", 1, -7}};
constexpr Pin kTb6612[] = {{"VM", -1, -9}, {"VCC", -1, -7}, {"GND", -1, -5}, {"STBY", -1, -3}, {"PWMA", -1, -1}, {"AIN1", -1, 1}, {"AIN2", -1, 3}, {"PWMB", -1, 5}, {"BIN1", -1, 7}, {"BIN2", -1, 9},
                           {"AO1", 1, -9}, {"AO2", 1, -3}, {"BO1", 1, 3}, {"BO2", 1, 9}};
constexpr Pin kDrv8833[] = {{"VM", -1, -6}, {"GND", -1, -4}, {"EEP", -1, -2}, {"IN1", -1, 0}, {"IN2", -1, 2}, {"IN3", -1, 4}, {"IN4", -1, 6},
                            {"OUT1", 1, -7}, {"OUT2", 1, -1}, {"OUT3", 1, 1}, {"OUT4", 1, 7}};
constexpr Pin kA4988[] = {{"EN", -1, -7}, {"MS1", -1, -5}, {"MS2", -1, -3}, {"MS3", -1, -1}, {"RST", -1, 1}, {"SLP", -1, 3}, {"STEP", -1, 5}, {"DIR", -1, 7},
                          {"VMOT", 1, -7}, {"GND", 1, -5}, {"2B", 1, -3}, {"2A", 1, -1}, {"1A", 1, 1}, {"1B", 1, 3}, {"VDD", 1, 5}, {"GND", 1, 7}};
constexpr Pin kDrv8825[] = {{"EN", -1, -7}, {"M0", -1, -5}, {"M1", -1, -3}, {"M2", -1, -1}, {"RST", -1, 1}, {"SLP", -1, 3}, {"STEP", -1, 5}, {"DIR", -1, 7},
                            {"VMOT", 1, -7}, {"GND", 1, -5}, {"2B", 1, -3}, {"2A", 1, -1}, {"1A", 1, 1}, {"1B", 1, 3}, {"FLT", 1, 5}, {"GND", 1, 7}};

constexpr Driver kL298nBox{"L298N", "L298", kL298n, 9}, kL293dBox{"L293D", "L293", kL293d, 8}, kTb6612Box{"TB6612", "TB", kTb6612, 10};
constexpr Driver kDrv8833Box{"DRV8833", "8833", kDrv8833, 8}, kA4988Box{"A4988", "4988", kA4988, 8}, kDrv8825Box{"DRV8825", "8825", kDrv8825, 8};

template <const Driver &D> std::vector<PinShape> driverPins(const Params &) {
  std::vector<PinShape> all;
  for (const Pin &p : D.pins) all.push_back({{6 * p.side, p.y}, p.side < 0 ? kLeft : kRight});
  return all;
}
template <const Driver &D> QRectF driverBody(const Params &) { return {-kHalf, -D.bottom - 1.4, 2 * kHalf, 2 * D.bottom + 1.4}; }

template <const Driver &D> void drawDriver(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(driverBody<D>(p), 0.4, 0.4);
  for (const Pin &pin : D.pins) {
    line(g, kHalf * pin.side, pin.y, 6 * pin.side, pin.y);
    drawText(g, pin.name, {3.5 * pin.side, static_cast<double>(pin.y)}, state.rotation, 10);
  }
  drawText(g, D.name, {-0.4, -D.bottom - 0.45}, along(state), 12);
  drawPowerLight(g, {kHalf - 0.8, -D.bottom - 0.6}, state);
}
template <const Driver &D> void driverIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-2.2, -2.2, 4.4, 4.4), 0.4, 0.4);
  for (int i = 0; i < 4; ++i)
    for (const double side : {-1.0, 1.0}) line(g, 2.2 * side, i * 1.1 - 1.65, 3 * side, i * 1.1 - 1.65);
  drawText(g, D.sign, {0, 0}, 0, 12);
}

// --- Servos ---

constexpr const char *kServoPins[] = {"VCC", "GND", "SIG"};
constexpr QPointF kHub{2.2, 1.1};
std::vector<PinShape> servoPins(const Params &) { return {{{-5, -2}, kLeft}, {{-5, 0}, kLeft}, {{-5, 2}, kLeft}}; }
QRectF servoBody(const Params &) { return {-4, -4, 10.4, 7.4}; }

// 0 degrees is right, 90 is up, as on a real one that stands before you.
QPointF onArc(double degrees, double radius) {
  const double a = degrees * std::numbers::pi / 180;
  return kHub + QPointF(radius * std::cos(a), -radius * std::sin(a));
}
template <bool Metal> void drawServo(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(servoBody(p), 0.4, 0.4);
  for (int row = 0; row < 3; ++row) {
    line(g, -5, 2 * row - 2, -4, 2 * row - 2);
    drawText(g, kServoPins[row], {-2.8, 2.0 * row - 2}, state.rotation, 10);
  }
  drawText(g, Metal ? "MG996R" : "SG90", {1.1, -3.2}, along(state), 11);
  drawPowerLight(g, {5.6, -3.2}, state);
  g.save();
  QPen pen = g.pen();
  pen.setWidthF(kThin);
  g.setPen(pen);
  for (int at = 0; at <= 180; at += 30) g.drawLine(onArc(at, 2.9), onArc(at, at % 90 == 0 ? 3.4 : 3.15));
  g.restore();
  // The horn.
  g.save();
  pen = g.pen();
  pen.setWidthF(0.75);
  pen.setCapStyle(Qt::RoundCap);
  g.setPen(pen);
  g.drawLine(kHub, onArc(state.turn, 2.2));
  g.restore();
  g.setBrush(colors.fill);
  g.drawEllipse(kHub, 0.65, 0.65);
  drawText(g, state.reading.c_str(), {2.2, 2.6}, along(state), 12);
}
void servoIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-2.8, -0.9, 5.6, 2.9), 0.3, 0.3);
  QPen pen = g.pen();
  pen.setWidthF(0.6);
  pen.setCapStyle(Qt::RoundCap);
  g.setPen(pen);
  g.drawLine(QPointF(1.2, 0.4), QPointF(-0.6, -1.8));
  g.drawEllipse(QPointF(1.2, 0.4), 0.3, 0.3);
}

// The same without an end: a wheel instead of the horn.
void drawEndless(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(servoBody(p), 0.4, 0.4);
  for (int row = 0; row < 3; ++row) {
    line(g, -5, 2 * row - 2, -4, 2 * row - 2);
    drawText(g, kServoPins[row], {-2.8, 2.0 * row - 2}, state.rotation, 10);
  }
  drawText(g, "FS90R", {1.1, -3.2}, along(state), 11);
  drawPowerLight(g, {5.6, -3.2}, state);
  g.save();
  QPen pen = g.pen();
  pen.setWidthF(kThin);
  g.setPen(pen);
  g.translate(2.2, -0.2);
  g.rotate(-state.turn);
  g.drawEllipse(QPointF(0, 0), 2.1, 2.1);
  g.drawEllipse(QPointF(0, 0), 1.7, 1.7);
  for (int spoke = 0; spoke < 5; ++spoke) {
    g.drawLine(QPointF(0, -0.4), QPointF(0, -1.7));
    g.rotate(72);
  }
  g.setBrush(colors.line);
  g.drawEllipse(QPointF(0, -1.1), 0.3, 0.3); // a mark, so that one can see it turn
  g.drawEllipse(QPointF(0, 0), 0.4, 0.4);
  g.restore();
  drawText(g, state.reading.c_str(), {2.2, 2.6}, along(state), 12);
}

// --- Brushless motor ---

constexpr const char *kBrushlessPins[] = {"V+", "GND", "SIG", "5V"};
std::vector<PinShape> brushlessPins(const Params &) { return {{{-5, -3}, kLeft}, {{-5, -1}, kLeft}, {{-5, 1}, kLeft}, {{-5, 3}, kLeft}}; }
QRectF brushlessBody(const Params &) { return {-4, -5, 11, 9.6}; }
void drawPropeller(QPainter &g, const SymbolColors &colors, double turn, double radius) {
  g.save();
  g.rotate(turn);
  for (int blade = 0; blade < 2; ++blade) {
    QPainterPath path({0, 0});
    path.cubicTo({0.5 * radius, -0.3 * radius}, {0.45 * radius, -0.9 * radius}, {0.1 * radius, -radius});
    path.cubicTo({-0.1 * radius, -0.8 * radius}, {-0.05 * radius, -0.4 * radius}, {0, 0});
    g.setBrush(blade == 0 ? colors.line : colors.fill);
    g.drawPath(path);
    g.rotate(180);
  }
  g.setBrush(colors.line);
  g.drawEllipse(QPointF(0, 0), 0.12 * radius, 0.12 * radius);
  g.restore();
}
void drawBrushless(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(brushlessBody(p), 0.4, 0.4);
  for (int row = 0; row < 4; ++row) {
    line(g, -5, 2 * row - 3, -4, 2 * row - 3);
    drawText(g, kBrushlessPins[row], {-2.9, 2.0 * row - 3}, state.rotation, 10);
  }
  drawText(g, "ESC + BLDC", {1, -4.1}, along(state), 11);
  drawPowerLight(g, {6.2, -4.1}, state);
  g.save();
  QPen pen = g.pen();
  pen.setWidthF(kThin);
  g.setPen(pen);
  g.drawEllipse(QPointF(3, 0), 3, 3);
  g.drawEllipse(QPointF(3, 0), 1, 1);
  g.translate(3, 0);
  drawPropeller(g, colors, state.turn, 2.9);
  g.restore();
  drawText(g, state.reading.c_str(), {3, 3.8}, along(state), 12);
}
void brushlessIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawEllipse(QPointF(0, 0), 1, 1);
  drawPropeller(g, colors, 60, 2.8);
}

// --- Stepper motors ---

struct Turner {
  const char *name;
  std::span<const Pin> pins = {};
  bool square;
};
constexpr Pin kGeared[] = {{"blue", -1, -4}, {"pink", -1, -2}, {"yellow", -1, 0}, {"orange", -1, 2}, {"red", -1, 4}};
constexpr Pin kBipolar[] = {{"A+", -1, 1}, {"A\u2212", -1, 3}, {"B+", -1, -1}, {"B\u2212", -1, -3}}; // beside those of an A4988
constexpr Turner kByj48{"28BYJ-48", kGeared, false}, kNema17{"NEMA 17", kBipolar, true};
constexpr QPointF kShaft{2.6, -1}, kLoadSlider{2.6, 3.9};

template <const Turner &T> std::vector<PinShape> turnerPins(const Params &) {
  std::vector<PinShape> all;
  for (const Pin &p : T.pins) all.push_back({{-6, p.y}, kLeft});
  return all;
}
QRectF turnerBody(const Params &) { return {-5, -5.4, 11.4, 11}; }
template <const Turner &T> void drawTurner(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(turnerBody(p), 0.4, 0.4);
  for (const Pin &pin : T.pins) {
    line(g, -6, pin.y, -5, pin.y);
    drawText(g, pin.name, {T.square ? -4.0 : -3.3, static_cast<double>(pin.y)}, state.rotation, 10);
  }
  drawText(g, T.name, {1.6, -4.6}, along(state), 11);
  g.save();
  QPen pen = g.pen();
  pen.setWidthF(kThin);
  g.setPen(pen);
  if (T.square) g.drawRoundedRect(QRectF(kShaft.x() - 2.8, kShaft.y() - 2.8, 5.6, 5.6), 0.5, 0.5);
  g.drawEllipse(kShaft, 2.6, 2.6);
  for (int at = 0; at < 360; at += 30) { // a scale, so that small steps can be seen
    const QTransform turn = QTransform().translate(kShaft.x(), kShaft.y()).rotate(at);
    g.drawLine(turn.map(QPointF(0, -2.6)), turn.map(QPointF(0, at % 90 == 0 ? -2.1 : -2.35)));
  }
  g.translate(kShaft);
  g.rotate(state.turn);
  g.setBrush(colors.line);
  g.drawPolygon(QPolygonF({{0, -2}, {0.55, 0}, {-0.55, 0}}));
  g.drawEllipse(QPointF(0, 0), 0.55, 0.55);
  g.restore();
  drawText(g, state.reading.c_str(), {kShaft.x(), 2.65}, along(state), 11);
  drawSlider(g, p, colors, state, kLoadSlider);
}
std::optional<Choice> loadAt(QPointF at) { return std::abs(at.x() - kLoadSlider.x()) > 2.4 ? std::nullopt : sliderAt(at, kLoadSlider); }
template <const Turner &T> void turnerIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  if (T.square) g.drawRoundedRect(QRectF(-2.2, -2.2, 4.4, 4.4), 0.5, 0.5);
  g.drawEllipse(QPointF(0, 0), T.square ? 1.6 : 2.1, T.square ? 1.6 : 2.1);
  g.setBrush(colors.line);
  g.drawPolygon(QPolygonF({{0.9, -1}, {0.35, 0.3}, {-0.35, -0.3}}));
  for (int i = 0; i < (T.square ? 4 : 5); ++i) line(g, -3, i * 0.9 - (T.square ? 1.35 : 1.8), T.square ? -2.2 : -1.9, i * 0.9 - (T.square ? 1.35 : 1.8));
}

} // namespace

void addMotorSymbols(std::vector<Symbol> &all) {
  static const char *const motors = QT_TRANSLATE_NOOP("Symbols", "Motors and drivers");
  const auto servo = [&](const char *type, const char *name, auto draw) { all.push_back({type, name, motors, "analog iot servo angle robot arm pwm motor sg90 mg996r", false, servoPins, servoBody, draw, servoIcon}); };
  servo("sg90", QT_TRANSLATE_NOOP("Symbols", "SG90 servo"), drawServo<false>);
  servo("mg996r", QT_TRANSLATE_NOOP("Symbols", "MG996R servo, strong"), drawServo<true>);
  all.push_back({"fs90r", QT_TRANSLATE_NOOP("Symbols", "FS90R servo, turns without end"), motors, "analog iot continuous rotation wheel robot car pwm motor 360", false, servoPins, servoBody, drawEndless});
  all.push_back({"bldc", QT_TRANSLATE_NOOP("Symbols", "Brushless motor with ESC"), motors, "analog iot bldc drone propeller controller pwm servo quadcopter", false, brushlessPins, brushlessBody, drawBrushless, brushlessIcon});
  all.push_back({"byj48", QT_TRANSLATE_NOOP("Symbols", "28BYJ-48 stepper motor"), motors, "analog iot step unipolar gear uln2003 5 v", false, turnerPins<kByj48>, turnerBody, drawTurner<kByj48>, turnerIcon<kByj48>, loadAt});
  all.push_back({"nema17", QT_TRANSLATE_NOOP("Symbols", "NEMA 17 stepper motor"), motors, "analog iot step bipolar 3d printer cnc", false, turnerPins<kNema17>, turnerBody, drawTurner<kNema17>, turnerIcon<kNema17>, loadAt});
  const auto driver = [&]<const Driver &D>(const char *type, const char *name, const char *keywords) {
    all.push_back({type, name, motors, keywords, false, driverPins<D>, driverBody<D>, drawDriver<D>, driverIcon<D>});
  };
  driver.operator()<kL298nBox>("l298n", QT_TRANSLATE_NOOP("Symbols", "L298N driver, 2 motors"), "analog iot h-bridge hbridge dc motor module robot car");
  driver.operator()<kL293dBox>("l293d", QT_TRANSLATE_NOOP("Symbols", "L293D driver, 2 motors"), "analog iot h-bridge hbridge dc motor chip");
  driver.operator()<kTb6612Box>("tb6612", QT_TRANSLATE_NOOP("Symbols", "TB6612 driver, 2 motors"), "analog iot h-bridge hbridge dc motor module tb6612fng robot");
  driver.operator()<kDrv8833Box>("drv8833", QT_TRANSLATE_NOOP("Symbols", "DRV8833 driver, 2 motors"), "analog iot h-bridge hbridge dc motor module small robot");
  driver.operator()<kA4988Box>("a4988", QT_TRANSLATE_NOOP("Symbols", "A4988 driver, stepper motor"), "analog iot step dir microstep nema 3d printer cnc");
  driver.operator()<kDrv8825Box>("drv8825", QT_TRANSLATE_NOOP("Symbols", "DRV8825 driver, stepper motor"), "analog iot step dir microstep nema 3d printer cnc");
}

} // namespace app
