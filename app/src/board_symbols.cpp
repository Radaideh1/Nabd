// SPDX-License-Identifier: GPL-3.0-or-later
// Boards with a processor, seen from above.
#include "symbol_drawing.h"

#include <QPainterPath>

#include <algorithm>
#include <iterator>
#include <span>

namespace app {
namespace {

using core::Params;

// The numbers that a program uses, in the order of the pins: the left side from
// top to bottom, then the right side.
constexpr const char *kEsp32Names[] = {
    "EN", "36", "39", "34", "35", "32", "33", "25", "26", "27", "14", "12", "13", "GND", "VIN",
    "23", "22", "1 TX", "3 RX", "21", "19", "18", "5", "17", "16", "4", "2", "15", "GND", "3V3",
};
constexpr const char *kS3Names[] = {
    "3V3", "3V3", "RST", "4", "5", "6", "7", "15", "16", "17", "18", "8", "3", "46", "9", "10", "11", "12", "13", "14", "5V", "GND",
    "GND", "43 TX", "44 RX", "1", "2", "42", "41", "40", "39", "38", "37", "36", "35", "0", "45", "48", "47", "21", "20", "19", "GND", "GND",
};
constexpr const char *kC3Names[] = {
    "GND", "3V3", "3V3", "2", "3", "GND", "RST", "GND", "0", "1", "10", "GND", "5V", "5V", "GND",
    "GND", "21 TX", "20 RX", "GND", "9", "8", "GND", "7", "6", "5", "4", "GND", "18", "19", "GND",
};
constexpr const char *kC3MiniNames[] = {
    "0", "1", "2", "3", "4", "3V3", "GND", "5V",
    "21", "20", "10", "9", "8", "7", "6", "5",
};
constexpr const char *kC6Names[] = {
    "3V3", "RST", "4", "5", "6", "7", "0", "1", "8", "10", "11", "2", "3", "5V", "GND", "NC",
    "GND", "16 TX", "17 RX", "15", "23", "22", "21", "20", "19", "18", "9", "GND", "13", "12", "GND", "NC",
};
constexpr const char *kS2Names[] = {
    "3V3", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "5V", "GND",
    "GND", "RST", "46", "45", "44 RX", "43 TX", "42", "41", "40", "39", "38", "37", "36", "35", "34", "33", "26", "21", "20", "19", "18",
};

struct Layout {
  std::span<const char *const> names = {};
  const char *chip;
  const char *led; // what is written below it
  bool antenna = true; // else it is too small for more than the chip
  constexpr int rows() const { return static_cast<int>(names.size()) / 2; }
  constexpr double top() const { return -rows() - 0.5; }
};
constexpr Layout kEsp32{kEsp32Names, "ESP32", "LED 2"};
constexpr Layout kS3{kS3Names, "ESP32-S3", "RGB LED"};
constexpr Layout kC3{kC3Names, "ESP32-C3", "RGB LED"};
constexpr Layout kC3Mini{kC3MiniNames, "ESP32-C3", "LED 8", false};
constexpr Layout kC6{kC6Names, "ESP32-C6", "RGB LED"};
constexpr Layout kS2{kS2Names, "ESP32-S2", "RGB LED"};

constexpr double kWide = 7; // half of it

template <const Layout &L> int rowY(int row) { return 2 * row - (L.rows() - 1); }

template <const Layout &L> std::vector<PinShape> boardPins(const Params &) {
  std::vector<PinShape> pins;
  for (int row = 0; row < L.rows(); ++row) pins.push_back({{-8, rowY<L>(row)}, kLeft});
  for (int row = 0; row < L.rows(); ++row) pins.push_back({{8, rowY<L>(row)}, kRight});
  return pins;
}
template <const Layout &L> QRectF boardBody(const Params &) { return {-kWide, L.top(), 2 * kWide, -2 * L.top()}; }

template <const Layout &L> void drawBoard(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  const auto thin = [&g](double width) {
    QPen pen = g.pen();
    pen.setWidthF(width);
    g.setPen(pen);
  };
  g.setBrush(colors.fill);
  g.drawRoundedRect(boardBody<L>(p), 0.8, 0.8);
  for (int i = 0; i < 2 * L.rows(); ++i) {
    const double side = i < L.rows() ? -1 : 1, y = rowY<L>(i % L.rows());
    line(g, side * 8, y, side * kWide, y);
    drawText(g, L.names[static_cast<std::size_t>(i)], {side * 5.6, y}, state.rotation, 11);
  }

  // The module with its antenna, and the socket for USB.
  thin(0.12);
  const double top = L.top(), bottom = -top;
  double ledY = 5, nameY = 0.5;
  if (L.antenna) {
    g.drawRect(QRectF(-3.4, top + 0.9, 6.8, 9.6));
    QPolygonF antenna;
    for (int i = 0; i < 6; ++i) {
      const double x = -2.75 + 1.1 * i, first = top + (i % 2 ? 2.6 : 1.5), second = top + (i % 2 ? 1.5 : 2.6);
      antenna << QPointF(x, first) << QPointF(x, second);
    }
    g.drawPolyline(antenna);
    g.drawRect(QRectF(-2.6, top + 3.4, 5.2, 6.3));
    drawText(g, L.chip, {0, top + 6.5}, state.rotation, std::string_view(L.chip).size() > 5 ? 10 : 13);
  } else {
    g.drawRect(QRectF(-2.7, -7, 5.4, 4.6));
    drawText(g, L.chip, {0, -4.7}, state.rotation, 10);
    ledY = 1.8, nameY = -0.5;
  }
  g.drawRoundedRect(QRectF(-1.6, bottom - 2.1, 3.2, 2.6), 0.3, 0.3);
  drawText(g, "USB", {0, bottom - 3}, state.rotation, 9);

  const QRectF led(-1.1, ledY, 2.2, 1.3);
  g.drawRect(led);
  if (state.light > 0.01) {
    QColor lit = state.lit;
    lit.setAlphaF(static_cast<float>(std::clamp(0.25 + 0.75 * state.light, 0.0, 1.0)));
    g.setBrush(lit);
    g.drawRect(led);
    for (const double x : {-1.7, 1.7}) line(g, x, ledY + 0.65, x + (x < 0 ? -0.8 : 0.8), ledY + 0.65); // not by color alone
  }
  drawText(g, L.led, {0, ledY + 2.2}, state.rotation, 9);

  QString name = QString::fromStdString(state.chosen);
  if (name.size() > 15) name = name.left(14) + QStringLiteral("\u2026");
  if (!name.isEmpty()) drawText(g, name.toUtf8().constData(), {0, nameY}, state.rotation, 11);
}

constexpr const char kEspMark[] = "ESP", kS3Mark[] = "S3", kC3Mark[] = "C3", kMiniMark[] = "mini", kC6Mark[] = "C6", kS2Mark[] = "S2";
template <const char *Mark> void boardIcon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-2, -2.2, 4, 4.4));
  for (int i = 0; i < 5; ++i)
    for (const double side : {-1.0, 1.0}) line(g, 2 * side, i * 0.9 - 1.8, 2.7 * side, i * 0.9 - 1.8);
  g.drawPolyline(QPolygonF({{-1.2, -0.9}, {-1.2, -1.6}, {-0.4, -1.6}, {-0.4, -0.9}, {0.4, -0.9}, {0.4, -1.6}, {1.2, -1.6}, {1.2, -0.9}}));
  drawText(g, Mark, {0, 0.7}, 0, 14);
}

template <const Layout &L, const char *Mark> Symbol board(const char *type, const char *name, const char *keywords) {
  static const char *const boards = QT_TRANSLATE_NOOP("Symbols", "Boards with a program");
  return {type, name, boards, keywords, false, boardPins<L>, boardBody<L>, drawBoard<L>, boardIcon<Mark>};
}

} // namespace

void addBoardSymbols(std::vector<Symbol> &all) {
  all.push_back(board<kEsp32, kEspMark>("esp32", QT_TRANSLATE_NOOP("Symbols", "ESP32 board"), "analog iot microcontroller devkit wroom arduino code sketch wifi bluetooth"));
  all.push_back(board<kS3, kS3Mark>("esp32s3", QT_TRANSLATE_NOOP("Symbols", "ESP32-S3 board"), "analog iot microcontroller devkit devkitc arduino code sketch wifi bluetooth esp32s3"));
  all.push_back(board<kC3, kC3Mark>("esp32c3", QT_TRANSLATE_NOOP("Symbols", "ESP32-C3 board"), "analog iot microcontroller devkit devkitm risc-v arduino code sketch wifi bluetooth esp32c3"));
  all.push_back(board<kC3Mini, kMiniMark>("esp32c3mini", QT_TRANSLATE_NOOP("Symbols", "ESP32-C3 SuperMini"), "analog iot microcontroller small risc-v arduino code sketch wifi bluetooth esp32c3 board"));
  all.push_back(board<kC6, kC6Mark>("esp32c6", QT_TRANSLATE_NOOP("Symbols", "ESP32-C6 board"), "analog iot microcontroller devkit devkitc risc-v arduino code sketch wifi zigbee thread matter esp32c6"));
  all.push_back(board<kS2, kS2Mark>("esp32s2", QT_TRANSLATE_NOOP("Symbols", "ESP32-S2 board"), "analog iot microcontroller devkit saola arduino code sketch wifi dac esp32s2"));
}

} // namespace app
