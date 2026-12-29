// SPDX-License-Identifier: GPL-3.0-or-later
// Displays that a program writes on: what they show comes from the simulation as
// a picture of dots.
#include "symbol_drawing.h"

#include <QImage>

#include <algorithm>
#include <cmath>
#include <numbers>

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
constexpr Screen kSh1106{"SH1106", kOledAddresses, 128, 64, false, 0.14, 0.14};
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

// --- Colour displays ---

struct Panel {
  const char *name;
  int columns, rows;
  double dot; // in grid steps
  constexpr double width() const { return columns * dot; }
  constexpr double height() const { return rows * dot; }
  constexpr int bodyWidth() const { return static_cast<int>(width() + 5); }
  constexpr double bodyHeight() const { return std::max(height() + 3, 17.0); }
  constexpr int left() const { return -bodyWidth() / 2; }
};
constexpr const char *kPanelPins[] = {"VCC", "GND", "CS", "RST", "DC", "SDA", "SCK", "LED"};
constexpr Panel kSt7735{"ST7735", 128, 160, 0.13};
constexpr Panel kSt7789{"ST7789", 240, 240, 0.08};
constexpr Panel kIli9341{"ILI9341", 240, 320, 0.08};

template <const Panel &P> std::vector<PinShape> panelPins(const Params &) {
  std::vector<PinShape> all;
  for (int i = 0; i < 8; ++i) all.push_back({{P.left() - 1, 2 * i - 7}, kLeft});
  return all;
}
template <const Panel &P> QRectF panelBody(const Params &) { return {static_cast<double>(P.left()), -P.bodyHeight() / 2, static_cast<double>(P.bodyWidth()), P.bodyHeight()}; }
template <const Panel &P> void drawPanel(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(panelBody<P>(p), 0.4, 0.4);
  for (int i = 0; i < 8; ++i) {
    line(g, P.left() - 1, 2 * i - 7, P.left(), 2 * i - 7);
    drawText(g, kPanelPins[i], {P.left() + 1.5, 2.0 * i - 7}, state.rotation, 10);
  }
  const double top = -P.bodyHeight() / 2, x0 = P.left() + 3.4;
  drawText(g, P.name, {x0 + P.width() / 2, top + 0.95}, along(state), 10);
  drawPowerLight(g, {P.left() + P.bodyWidth() - 0.9, top + 0.9}, state);
  const QRectF area(x0, top + 1.8 + (P.bodyHeight() - 3 - P.height()) / 2, P.width(), P.height());
  const devices::Picture *shown = state.picture;
  g.fillRect(area.adjusted(-0.2, -0.2, 0.2, 0.2), QColor(14, 15, 18));
  if (!shown || shown->colours.empty()) return;
  QImage image(shown->width, shown->height, QImage::Format_RGB32);
  for (int y = 0; y < shown->height; ++y) {
    auto *to = reinterpret_cast<QRgb *>(image.scanLine(y));
    for (int x = 0; x < shown->width; ++x) {
      const QRgb c = 0xFF000000u | shown->colours[static_cast<std::size_t>(y * shown->width + x)];
      to[x] = shown->lit ? c : qRgb(qRed(c) / 10, qGreen(c) / 10, qBlue(c) / 10); // hardly to be seen
    }
  }
  const QTransform &t = g.worldTransform();
  const double scale = std::hypot(t.m11(), t.m12()) * g.device()->devicePixelRatioF() * P.dot;
  g.save();
  if (scale < 1) image = image.scaled(std::max(1, static_cast<int>(P.columns * scale)), std::max(1, static_cast<int>(P.rows * scale)), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  g.setRenderHint(QPainter::SmoothPixmapTransform, scale < 4);
  g.drawImage(area, image);
  g.restore();
}
void panelIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-2.4, -3, 4.8, 6), 0.4, 0.4);
  constexpr QColor kBars[] = {QColor(222, 70, 60), QColor(240, 190, 50), QColor(70, 180, 90), QColor(60, 120, 220)};
  for (int i = 0; i < 4; ++i) g.fillRect(QRectF(-1.8, -2.4 + 1.2 * i, 3.6, 1.2), kBars[i]);
}
template <const Panel &P> void addPanel(std::vector<Symbol> &all, const char *type, const char *name, const char *keywords) {
  all.push_back({type, name, kGroup, keywords, false, panelPins<P>, panelBody<P>, drawPanel<P>, panelIcon});
}

// --- Digits and dots made of LEDs ---

struct Lamps {
  const char *name;
  std::span<const char *const> pins;
  int columns, rows; // digits in one row, or dots
  bool digits;
  bool colon = false;
  constexpr double cellWidth() const { return digits ? 3 : 1; }
  constexpr double cellHeight() const { return digits ? 4.6 : 1; }
  constexpr double width() const { return columns * cellWidth() + (colon ? 1 : 0); }
  constexpr double height() const { return rows * cellHeight(); }
  constexpr int bodyWidth() const { return static_cast<int>(width() + 5.4); }
  constexpr double bodyHeight() const { return std::max(height() + 3, 2.0 * static_cast<double>(pins.size()) + 1); }
  constexpr int left() const { return -bodyWidth() / 2; }
};
constexpr const char *kDigitPins[] = {"CLK", "DIO", "VCC", "GND"};
constexpr const char *kMatrixPins[] = {"VCC", "GND", "DIN", "CS", "CLK"};
constexpr Lamps kTm1637{"TM1637", kDigitPins, 4, 1, true, true};
constexpr Lamps kMatrix{"MAX7219", kMatrixPins, 8, 8, false};
constexpr Lamps kMatrices{"MAX7219 \u00D7 4", kMatrixPins, 32, 8, false};
constexpr Lamps kEight{"MAX7219", kMatrixPins, 8, 1, true};
constexpr QColor kDark(24, 20, 22), kUnlit(58, 40, 42), kLit(255, 64, 48);

template <const Lamps &L> int rowOf(std::size_t pin) { return 2 * static_cast<int>(pin) - static_cast<int>(L.pins.size()) + 1; }
template <const Lamps &L> std::vector<PinShape> lampPins(const Params &) {
  std::vector<PinShape> all;
  for (std::size_t i = 0; i < L.pins.size(); ++i) all.push_back({{L.left() - 1, rowOf<L>(i)}, kLeft});
  return all;
}
template <const Lamps &L> QRectF lampBody(const Params &) { return {static_cast<double>(L.left()), -L.bodyHeight() / 2, static_cast<double>(L.bodyWidth()), L.bodyHeight()}; }

// The segments A to G in a field of 2 by 3.6, with a little slant.
void drawDigit(QPainter &g, QPointF corner, unsigned segments, const QColor &lit, bool point) {
  static constexpr double kEnds[7][4] = {{0, 0, 1, 0}, {1, 0, 1, 1}, {1, 1, 1, 2}, {0, 2, 1, 2}, {0, 1, 0, 2}, {0, 0, 0, 1}, {0, 1, 1, 1}};
  const auto place = [&](double x, double y) { return corner + QPointF(0.35 + 1.5 * x + 0.12 * (2 - y), 0.3 + 1.5 * y); };
  for (unsigned i = 0; i < 7; ++i) {
    const auto &e = kEnds[i];
    const QPointF a = place(e[0], e[1]), b = place(e[2], e[3]), gap = 0.17 * (b - a) / 1.5;
    g.setPen(QPen((segments >> i & 1) != 0 ? lit : kUnlit, 0.36, Qt::SolidLine, Qt::RoundCap));
    g.drawLine(a + gap, b - gap);
  }
  if (!point) return;
  g.setPen(Qt::NoPen);
  g.setBrush((segments >> 7 & 1) != 0 ? lit : kUnlit);
  g.drawEllipse(place(1, 2) + QPointF(0.5, 0.05), 0.2, 0.2);
}
template <const Lamps &L> void drawLamps(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(lampBody<L>(p), 0.4, 0.4);
  for (std::size_t i = 0; i < L.pins.size(); ++i) {
    line(g, L.left() - 1, rowOf<L>(i), L.left(), rowOf<L>(i));
    drawText(g, L.pins[i], {L.left() + 1.5, static_cast<double>(rowOf<L>(i))}, state.rotation, 10);
  }
  const double top = -L.bodyHeight() / 2, x0 = L.left() + 3.4;
  drawText(g, L.name, {x0 + L.width() / 2, top + 0.95}, along(state), 10);
  drawPowerLight(g, {L.left() + L.bodyWidth() - 0.9, top + 0.9}, state);
  const QRectF area(x0, top + 1.8 + (L.bodyHeight() - 3 - L.height()) / 2, L.width(), L.height());
  g.save();
  g.setPen(Qt::NoPen);
  g.setBrush(kDark);
  g.drawRoundedRect(area.adjusted(-0.3, -0.3, 0.3, 0.3), 0.2, 0.2);
  const devices::Picture *shown = state.picture;
  const QColor lit = mix(kUnlit, kLit, shown ? shown->on : 0);
  const auto at = [&](int i) { return shown ? static_cast<unsigned>(shown->dots[static_cast<std::size_t>(i)]) : 0u; };
  if (L.digits) {
    for (int i = 0; i < L.columns; ++i) drawDigit(g, area.topLeft() + QPointF(0.3 + i * L.cellWidth() + (L.colon && i > 1 ? 1 : 0), 0.4), at(i), lit, !L.colon);
    if (L.colon) { // at the point of the second digit
      g.setPen(Qt::NoPen);
      g.setBrush((at(1) >> 7 & 1) != 0 ? lit : kUnlit);
      for (const double y : {1.6, 3.0}) g.drawEllipse(area.topLeft() + QPointF(2 * L.cellWidth() + 0.35, y), 0.24, 0.24);
    }
  } else {
    for (int i = 0; i < L.columns * L.rows; ++i) {
      g.setBrush(at(i) != 0 ? lit : kUnlit);
      g.drawEllipse(area.topLeft() + QPointF(i % L.columns + 0.5, i / L.columns + 0.5), 0.4, 0.4);
    }
  }
  g.restore();
}
template <const Lamps &L> void lampsIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-3.2, -2.2, 6.4, 4.4), 0.4, 0.4);
  g.save();
  g.fillRect(QRectF(-2.7, -1.7, 5.4, 3.4), kDark);
  if (L.digits) {
    g.scale(0.7, 0.7);
    drawDigit(g, {-3, -2.1}, 0x5B, kLit, false);
    drawDigit(g, {0.4, -2.1}, 0x4F, kLit, false);
  } else {
    g.setPen(Qt::NoPen);
    g.setBrush(kLit);
    constexpr const char *kFace[] = {".#.#.", ".....", "#...#", ".###."};
    for (int y = 0; y < 4; ++y)
      for (int x = 0; x < 5; ++x)
        if (kFace[y][x] == '#') g.drawEllipse(QPointF((x - 2) * 0.8, (y - 1.5) * 0.8), 0.3, 0.3);
  }
  g.restore();
}
template <const Lamps &L> void addLamps(std::vector<Symbol> &all, const char *type, const char *name, const char *keywords) {
  all.push_back({type, name, kGroup, keywords, false, lampPins<L>, lampBody<L>, drawLamps<L>, lampsIcon<L>});
}

// --- WS2812B in a strip and in a ring ---

constexpr const char *kStripPins[] = {"5V", "GND", "DIN"};
constexpr double kRingRadius = 5.4;
template <bool Ring> constexpr int stripRight() { return Ring ? 11 : 13; }
template <bool Ring> std::vector<PinShape> stripPins(const Params &) {
  constexpr int x = stripRight<Ring>();
  return {{{-x, -2}, kLeft}, {{-x, 2}, kLeft}, {{-x, 0}, kLeft}, {{x, 0}, kRight}};
}
template <bool Ring> QRectF stripBody(const Params &) {
  constexpr double x = stripRight<Ring>() - 1.0, y = Ring ? 8 : 3;
  return {-x, -y, 2 * x, 2 * y};
}
// The eye sees a LED with a tenth of its light much brighter than a tenth.
QColor seen(std::uint32_t c) {
  const auto part = [c](int shift) { return static_cast<int>(std::lround(255 * std::pow((c >> shift & 0xFF) / 255.0, 0.45))); };
  return c == 0 ? QColor(62, 64, 68) : QColor(part(16), part(8), part(0));
}
void drawLight(QPainter &g, QPointF at, double size, std::uint32_t colour) {
  g.setPen(Qt::NoPen);
  if (colour != 0) { // some of its light falls beside it
    QColor glow = seen(colour);
    glow.setAlpha(70);
    g.setBrush(glow);
    g.drawEllipse(at, size * 0.85, size * 0.85);
  }
  g.setBrush(QColor(236, 236, 232));
  g.drawRoundedRect(QRectF(at.x() - size / 2, at.y() - size / 2, size, size), 0.15, 0.15);
  g.setBrush(seen(colour));
  g.drawEllipse(at, size * 0.4, size * 0.4);
}
template <bool Ring> void drawStrip(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  constexpr int x = stripRight<Ring>();
  constexpr int kRows[] = {-2, 2, 0};
  g.setBrush(colors.fill);
  g.drawRoundedRect(stripBody<Ring>(p), 0.4, 0.4);
  for (std::size_t i = 0; i < 3; ++i) {
    line(g, -x, kRows[i], 1 - x, kRows[i]);
    drawText(g, kStripPins[i], {2.4 - x, static_cast<double>(kRows[i])}, state.rotation, 9);
  }
  line(g, x - 1, 0, x, 0);
  drawText(g, "DOUT", {x - 2.6, 0.0}, state.rotation, 9);
  drawPowerLight(g, {x - 1.9, stripBody<Ring>(p).top() + 0.9}, state);
  const auto colour = [&](std::size_t i) { return state.picture && i < state.picture->colours.size() ? state.picture->colours[i] : 0u; };
  g.save();
  if constexpr (Ring) {
    g.setPen(QPen(kDark, 2));
    g.setBrush(Qt::NoBrush);
    g.drawEllipse(QPointF(0, 0), kRingRadius, kRingRadius);
    for (std::size_t i = 0; i < 16; ++i) { // from the top on, with the clock
      const double angle = 2 * std::numbers::pi * static_cast<double>(i) / 16;
      drawLight(g, {kRingRadius * std::sin(angle), -kRingRadius * std::cos(angle)}, 1.5, colour(i));
    }
  } else {
    g.fillRect(QRectF(-8.4, -1.4, 16.8, 2.8), kDark);
    for (std::size_t i = 0; i < 8; ++i) drawLight(g, {2.1 * static_cast<double>(i) - 7.35, 0}, 1.6, colour(i));
  }
  g.restore();
  drawText(g, "WS2812B", {0, Ring ? 0 : -2.2}, along(state), 10);
}
template <bool Ring> void stripIcon(QPainter &g, const SymbolColors &) {
  constexpr std::uint32_t kColours[] = {0xFF2010, 0xFFB000, 0x30FF20, 0x00B0FF, 0x6030FF, 0xFF20B0};
  g.save();
  if constexpr (!Ring) g.fillRect(QRectF(-3.2, -1, 6.4, 2), kDark);
  for (int i = 0; i < (Ring ? 6 : 4); ++i) {
    const double angle = std::numbers::pi * i / 3;
    drawLight(g, Ring ? QPointF(2.2 * std::sin(angle), -2.2 * std::cos(angle)) : QPointF(1.5 * i - 2.25, 0), 1.2, kColours[i]);
  }
  g.restore();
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
  add<kSh1106>(all, "sh1106", QT_TRANSLATE_NOOP("Symbols", "OLED display 128\u00D764, SH1106"), "analog iot module i2c screen graphics sh110x pixels 1.3");
  addPanel<kSt7735>(all, "st7735", QT_TRANSLATE_NOOP("Symbols", "Colour display 128\u00D7160, ST7735"), "analog iot module spi tft lcd color screen graphics pixels 1.8");
  addPanel<kSt7789>(all, "st7789", QT_TRANSLATE_NOOP("Symbols", "Colour display 240\u00D7240, ST7789"), "analog iot module spi tft ips lcd color screen graphics pixels 1.3");
  addPanel<kIli9341>(all, "ili9341", QT_TRANSLATE_NOOP("Symbols", "Colour display 240\u00D7320, ILI9341"), "analog iot module spi tft lcd color screen graphics pixels 2.8");
  add<kLcd16>(all, "lcd1602", QT_TRANSLATE_NOOP("Symbols", "LCD 16\u00D72"), "analog iot module i2c display screen text letters liquidcrystal hd44780 1602 pcf8574");
  add<kLcd20>(all, "lcd2004", QT_TRANSLATE_NOOP("Symbols", "LCD 20\u00D74"), "analog iot module i2c display screen text letters liquidcrystal hd44780 2004 pcf8574");
  add<kWired16>(all, "lcd1602p", QT_TRANSLATE_NOOP("Symbols", "LCD 16\u00D72, 16 wires"), "analog iot module parallel display screen text letters liquidcrystal hd44780 1602");
  add<kWired20>(all, "lcd2004p", QT_TRANSLATE_NOOP("Symbols", "LCD 20\u00D74, 16 wires"), "analog iot module parallel display screen text letters liquidcrystal hd44780 2004");
  addLamps<kTm1637>(all, "tm1637", QT_TRANSLATE_NOOP("Symbols", "Four digits, TM1637"), "analog iot module display 7-segment seven clock number colon led");
  addLamps<kEight>(all, "max7219digits", QT_TRANSLATE_NOOP("Symbols", "Eight digits, MAX7219"), "analog iot module spi display 7-segment seven number ledcontrol led");
  addLamps<kMatrix>(all, "max7219", QT_TRANSLATE_NOOP("Symbols", "LED matrix 8\u00D78, MAX7219"), "analog iot module spi display dots ledcontrol led");
  addLamps<kMatrices>(all, "max7219x4", QT_TRANSLATE_NOOP("Symbols", "LED matrix 32\u00D78, 4 \u00D7 MAX7219"), "analog iot module spi display dots scrolling text parola fc16 led");
  all.push_back({"ws2812strip", QT_TRANSLATE_NOOP("Symbols", "LED strip, 8 \u00D7 WS2812B"), kGroup, "analog iot module rgb color light neopixel fastled ws2812 addressable", false, stripPins<false>, stripBody<false>, drawStrip<false>, stripIcon<false>});
  all.push_back({"ws2812ring", QT_TRANSLATE_NOOP("Symbols", "LED ring, 16 \u00D7 WS2812B"), kGroup, "analog iot module rgb color light neopixel fastled ws2812 addressable circle", false, stripPins<true>, stripBody<true>, drawStrip<true>, stripIcon<true>});
  all.push_back({"keypad", QT_TRANSLATE_NOOP("Symbols", "Key pad 4\u00D74"), kGroup, "analog iot input keys keyboard matrix rows columns buttons", false, keysPins, keysBody, drawKeys, keysIcon, keyAt});
}

} // namespace app
