// SPDX-License-Identifier: GPL-3.0-or-later
// Displays that a program writes on: what they show comes from the simulation as
// a picture of dots.
#include "symbol_drawing.h"

#include <QImage>

#include <algorithm>
#include <cmath>

namespace app {
namespace {

using core::Params;

constexpr const char *kGroup = QT_TRANSLATE_NOOP("Symbols", "Displays and keys for programs");

struct Screen {
  const char *name;
  std::span<const char *const> addresses = {}; // chosen with the first value
  int columns, rows; // of dots, or of letters with 5 by 8 dots
  bool letters;
  double dot, tall; // size of one dot in grid steps
  bool wired = false; // a wire for each bit, along the lower side
  constexpr int dotsAcross() const { return letters ? columns * 6 - 1 : columns; } // with the gaps
  constexpr int dotsDown() const { return letters ? rows * 9 - 1 : rows; }
  constexpr double width() const { return dotsAcross() * dot; }
  constexpr double height() const { return dotsDown() * tall; }
  constexpr double frame() const { return letters ? 0.6 : 0.2; }
  constexpr double bodyWidth() const { return wired ? std::max(32.0, 2 + width() + 2 * frame()) : 3.2 + width() + 2 * frame(); }
  constexpr double bodyHeight() const { return wired ? 2 * bottom() : 2.4 + height() + 2 * frame() + (letters ? 2.4 : 0); }
  constexpr int bottom() const { return static_cast<int>((3.8 + height() + 2 * frame()) / 2 + 1); } // of a wired one
  constexpr int left() const { return -static_cast<int>(bodyWidth() / 2 + 0.5); }
  constexpr double top() const { return -bodyHeight() / 2; }
};

constexpr const char *kPins[] = {"VCC", "GND", "SCL", "SDA"};
constexpr const char *kWires[] = {"VSS", "VDD", "V0", "RS", "RW", "E", "D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7", "A", "K"};
constexpr const char *kOledAddresses[] = {"0x3C", "0x3D"};
constexpr const char *kLcdAddresses[] = {"0x27", "0x3F"};

constexpr Screen kOled{"SSD1306", kOledAddresses, 128, 64, false, 0.14, 0.14};
constexpr Screen kLcd16{"LCD 16\u00D72", kLcdAddresses, 16, 2, true, 0.2, 0.23};
constexpr Screen kLcd20{"LCD 20\u00D74", kLcdAddresses, 20, 4, true, 0.2, 0.23};
constexpr Screen kWired16{"LCD 16\u00D72", {}, 16, 2, true, 0.27, 0.31, true};
constexpr Screen kWired20{"LCD 20\u00D74", {}, 20, 4, true, 0.24, 0.28, true};

template <const Screen &S> std::vector<PinShape> pins(const Params &) {
  std::vector<PinShape> all;
  if (S.wired) {
    for (int i = 0; i < 16; ++i) all.push_back({{2 * i - 15, S.bottom() + 1}, kDown});
    return all;
  }
  for (int row = 0; row < 4; ++row) all.push_back({{S.left() - 1, 2 * row - 3}, kLeft});
  return all;
}
template <const Screen &S> QRectF body(const Params &) { return {static_cast<double>(S.left()), S.top(), S.bodyWidth(), S.bodyHeight()}; }
template <const Screen &S> QPointF sliderCenter() { return {S.left() + S.bodyWidth() - S.width() / 2 - S.frame() - 0.4, S.top() + S.bodyHeight() - 1.9}; }

QColor mix(const QColor &a, const QColor &b, double part) {
  const auto between = [part](int x, int y) { return static_cast<int>(std::lround(x + (y - x) * std::clamp(part, 0.0, 1.0))); };
  return QColor(between(a.red(), b.red()), between(a.green(), b.green()), between(a.blue(), b.blue()));
}

void drawDots(QPainter &g, const QRectF &area, const Screen &s, const devices::Picture *picture) {
  // The colors of the real thing, in a light and in a dark window.
  const bool lit = picture && picture->lit;
  const QColor ground = !s.letters ? QColor(8, 12, 18) : lit ? QColor(158, 196, 54) : QColor(92, 108, 58);
  const QColor ink = s.letters ? QColor(22, 36, 14) : QColor(196, 228, 255);
  g.fillRect(area.adjusted(-s.frame(), -s.frame(), s.frame(), s.frame()), ground);
  if (!picture) return;
  const QRgb on = mix(ground, ink, picture->on).rgb(), off = mix(ground, ink, s.letters ? 0.05 + picture->off : 0).rgb();
  QImage image(s.dotsAcross(), s.dotsDown(), QImage::Format_RGB32);
  image.fill(ground);
  const auto placed = [](int dot, int cell) { return cell > 0 ? dot + dot / cell : dot; };
  for (int y = 0; y < picture->height; ++y) {
    const int row = placed(y, picture->cellHeight);
    if (row >= image.height()) break;
    auto *line = reinterpret_cast<QRgb *>(image.scanLine(row));
    for (int x = 0; x < picture->width; ++x)
      if (const int column = placed(x, picture->cellWidth); column < image.width()) line[column] = picture->dots[static_cast<std::size_t>(y * picture->width + x)] != 0 ? on : off;
  }
  // Few pixels for each dot: mix them evenly, or some rows would look thinner.
  const QTransform &t = g.worldTransform();
  const double scale = std::hypot(t.m11(), t.m12()) * g.device()->devicePixelRatioF();
  g.save();
  if (scale * s.dot < 4) {
    const QSize size(std::max(1, static_cast<int>(std::lround(area.width() * scale))), std::max(1, static_cast<int>(std::lround(area.height() * scale))));
    image = image.scaled(image.size() * 4).scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    g.setRenderHint(QPainter::SmoothPixmapTransform);
  }
  g.drawImage(area, image);
  g.restore();
}

template <const Screen &S> void draw(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(body<S>(p), 0.4, 0.4);
  if (S.wired) {
    for (int i = 0; i < 16; ++i) {
      line(g, 2 * i - 15, S.bottom(), 2 * i - 15, S.bottom() + 1);
      drawText(g, kWires[i], {2.0 * i - 15, S.bottom() - 0.8}, along(state), 9);
    }
    drawText(g, S.name, {0, S.top() + 0.95}, along(state), 11);
    drawPowerLight(g, {S.left() + S.bodyWidth() - 0.9, S.top() + 0.9}, state);
    return drawDots(g, {QPointF(-S.width() / 2, S.top() + 1.8 + S.frame()), QSizeF(S.width(), S.height())}, S, state.picture);
  }
  for (int row = 0; row < 4; ++row) {
    line(g, S.left() - 1, 2 * row - 3, S.left(), 2 * row - 3);
    drawText(g, kPins[row], {S.left() + 1.4, 2.0 * row - 3}, state.rotation, 10);
  }
  const QPointF corner(S.left() + 2.8 + S.frame(), S.top() + 1.8 + S.frame());
  const double chosen = state.values.empty() ? 0 : std::round(state.values[0]);
  const QString name = QString::fromUtf8(S.name) + QStringLiteral("  ") + QString::fromLatin1(S.addresses[static_cast<std::size_t>(std::clamp(chosen, 0.0, static_cast<double>(S.addresses.size() - 1)))]);
  drawText(g, name.toUtf8().constData(), {corner.x() + S.width() / 2, S.top() + 0.95}, along(state), 11);
  drawPowerLight(g, {S.left() + S.bodyWidth() - 0.9, S.top() + 0.9}, state);
  drawDots(g, {corner, QSizeF(S.width(), S.height())}, S, state.picture);
  if (S.letters) drawSlider(g, p, colors, state, sliderCenter<S>());
}
template <const Screen &S> std::optional<Choice> numberAt(QPointF at) {
  if (std::abs(at.x() - sliderCenter<S>().x()) > 2.4) return std::nullopt;
  return sliderAt(at, sliderCenter<S>());
}

template <const Screen &S> void icon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-3.2, -2.2, 6.4, 4.4), 0.4, 0.4);
  const QRectF glass(-2.6, -1.5, 5.2, 3);
  g.fillRect(glass, S.letters ? QColor(158, 196, 54) : QColor(8, 12, 18));
  QPen pen = g.pen();
  pen.setColor(S.letters ? QColor(22, 36, 14) : QColor(196, 228, 255));
  pen.setWidthF(kThin * 1.6);
  if (S.letters) {
    pen.setDashPattern({2, 1.5});
    g.setPen(pen);
    for (int row = 0; row < S.rows; ++row) line(g, -2.2, (2.0 * row + 1 - S.rows) * 1.2 / S.rows, 2.2, (2.0 * row + 1 - S.rows) * 1.2 / S.rows);
  } else {
    g.setPen(pen);
    g.drawPolyline(QPolygonF({{-2.2, 0.9}, {-1.2, 0.1}, {-0.3, 0.6}, {0.8, -0.9}, {2.2, -0.3}}));
  }
}

template <const Screen &S> void add(std::vector<Symbol> &all, const char *type, const char *name, const char *keywords) {
  all.push_back({type, name, kGroup, keywords, false, pins<S>, body<S>, draw<S>, icon<S>, S.letters && !S.wired ? numberAt<S> : nullptr});
}

// --- Keys in rows and columns ---

constexpr double kKeyStep = 3.2;
QRectF keyArea(int key) { return {(key % 4 - 2) * kKeyStep + 0.3, (key / 4 - 2) * kKeyStep - 0.5, kKeyStep - 0.6, kKeyStep - 0.6}; }
std::vector<PinShape> keysPins(const Params &) {
  std::vector<PinShape> all;
  for (int i = 0; i < 8; ++i) all.push_back({{2 * i - 7, 9}, kDown});
  return all;
}
QRectF keysBody(const Params &) { return {-8, -8, 16, 16}; }
void drawKeys(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  constexpr const char *kNames[] = {"1", "2", "3", "A", "4", "5", "6", "B", "7", "8", "9", "C", "*", "0", "#", "D"};
  constexpr const char *kLines[] = {"R1", "R2", "R3", "R4", "C1", "C2", "C3", "C4"};
  const unsigned held = state.numbers.empty() ? 0 : state.numbers[0];
  g.setBrush(colors.fill);
  g.drawRoundedRect(keysBody(p), 0.6, 0.6);
  for (int i = 0; i < 8; ++i) {
    line(g, 2 * i - 7, 8, 2 * i - 7, 9);
    drawText(g, kLines[i], {2.0 * i - 7, 7}, along(state), 9);
  }
  for (int key = 0; key < 16; ++key) {
    const bool down = (held >> key & 1) != 0;
    g.save();
    g.setBrush(down ? colors.line : colors.fill);
    g.drawRoundedRect(keyArea(key), 0.4, 0.4);
    if (down) g.setPen(colors.fill);
    drawText(g, kNames[key], keyArea(key).center(), state.rotation, 16);
    g.restore();
  }
}
std::optional<Choice> keyAt(QPointF at) {
  for (int key = 0; key < 16; ++key)
    if (keyArea(key).contains(at)) return Choice{static_cast<unsigned>(key + 1)};
  return std::nullopt;
}
void keysIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-2.4, -2.4, 4.8, 4.8), 0.4, 0.4);
  g.setBrush(colors.line);
  for (int i = 0; i < 16; ++i) g.drawRect(QRectF(-1.75 + 1.05 * (i % 4), -1.75 + 1.05 * (i / 4), 0.35, 0.35));
}

} // namespace

void addDisplaySymbols(std::vector<Symbol> &all) {
  add<kOled>(all, "ssd1306", QT_TRANSLATE_NOOP("Symbols", "OLED display 128\u00D764"), "analog iot module i2c screen graphics ssd1306 pixels 0.96");
  add<kLcd16>(all, "lcd1602", QT_TRANSLATE_NOOP("Symbols", "LCD 16\u00D72"), "analog iot module i2c display screen text letters liquidcrystal hd44780 1602 pcf8574");
  add<kLcd20>(all, "lcd2004", QT_TRANSLATE_NOOP("Symbols", "LCD 20\u00D74"), "analog iot module i2c display screen text letters liquidcrystal hd44780 2004 pcf8574");
  add<kWired16>(all, "lcd1602p", QT_TRANSLATE_NOOP("Symbols", "LCD 16\u00D72, 16 wires"), "analog iot module parallel display screen text letters liquidcrystal hd44780 1602");
  add<kWired20>(all, "lcd2004p", QT_TRANSLATE_NOOP("Symbols", "LCD 20\u00D74, 16 wires"), "analog iot module parallel display screen text letters liquidcrystal hd44780 2004");
  all.push_back({"keypad", QT_TRANSLATE_NOOP("Symbols", "Key pad 4\u00D74"), kGroup, "analog iot input keys keyboard matrix rows columns buttons", false, keysPins, keysBody, drawKeys, keysIcon, keyAt});
}

} // namespace app
