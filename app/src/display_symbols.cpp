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

struct Screen {
  const char *name;
  std::span<const char *const> addresses = {}; // chosen with the first value
  int columns, rows; // of dots, or of letters with 5 by 8 dots
  bool letters;
  double dot, tall; // size of one dot in grid steps
  constexpr int dotsAcross() const { return letters ? columns * 6 - 1 : columns; } // with the gaps
  constexpr int dotsDown() const { return letters ? rows * 9 - 1 : rows; }
  constexpr double width() const { return dotsAcross() * dot; }
  constexpr double height() const { return dotsDown() * tall; }
  constexpr double frame() const { return letters ? 0.6 : 0.2; }
  constexpr double bodyWidth() const { return 3.2 + width() + 2 * frame(); }
  constexpr double bodyHeight() const { return 2.4 + height() + 2 * frame() + (letters ? 2.4 : 0); }
  constexpr int left() const { return -static_cast<int>(bodyWidth() / 2 + 0.5); }
  constexpr double top() const { return -bodyHeight() / 2; }
};

constexpr const char *kPins[] = {"VCC", "GND", "SCL", "SDA"};
constexpr const char *kOledAddresses[] = {"0x3C", "0x3D"};
constexpr const char *kLcdAddresses[] = {"0x27", "0x3F"};

constexpr Screen kOled{"SSD1306", kOledAddresses, 128, 64, false, 0.14, 0.14};
constexpr Screen kLcd16{"LCD 16\u00D72", kLcdAddresses, 16, 2, true, 0.2, 0.23};
constexpr Screen kLcd20{"LCD 20\u00D74", kLcdAddresses, 20, 4, true, 0.2, 0.23};

template <const Screen &S> std::vector<PinShape> pins(const Params &) {
  std::vector<PinShape> all;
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
  static const char *const displays = QT_TRANSLATE_NOOP("Symbols", "Displays for programs");
  all.push_back({type, name, displays, keywords, false, pins<S>, body<S>, draw<S>, icon<S>, S.letters ? numberAt<S> : nullptr});
}

} // namespace

void addDisplaySymbols(std::vector<Symbol> &all) {
  add<kOled>(all, "ssd1306", QT_TRANSLATE_NOOP("Symbols", "OLED display 128\u00D764"), "analog iot module i2c screen graphics ssd1306 pixels 0.96");
  add<kLcd16>(all, "lcd1602", QT_TRANSLATE_NOOP("Symbols", "LCD 16\u00D72"), "analog iot module i2c display screen text letters liquidcrystal hd44780 1602 pcf8574");
  add<kLcd20>(all, "lcd2004", QT_TRANSLATE_NOOP("Symbols", "LCD 20\u00D74"), "analog iot module i2c display screen text letters liquidcrystal hd44780 2004 pcf8574");
}

} // namespace app
