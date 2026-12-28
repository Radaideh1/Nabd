// SPDX-License-Identifier: GPL-3.0-or-later
// Boards with a processor, seen from above.
#include "symbol_drawing.h"

#include <QPainterPath>

#include <algorithm>
#include <iterator>

namespace app {
namespace {

using core::Params;

// The numbers that a program uses, in the order of the pins: the left side from
// top to bottom, then the right side.
constexpr const char *kEsp32Names[] = {
    "EN", "36", "39", "34", "35", "32", "33", "25", "26", "27", "14", "12", "13", "GND", "VIN",
    "23", "22", "1 TX", "3 RX", "21", "19", "18", "5", "17", "16", "4", "2", "15", "GND", "3V3",
};
constexpr int kRows = 15;
constexpr double kWide = 7, kHigh = 15.5; // half of it

int rowY(int row) { return 2 * row - (kRows - 1); }

std::vector<PinShape> esp32Pins(const Params &) {
  std::vector<PinShape> pins;
  for (int i = 0; i < static_cast<int>(std::size(kEsp32Names)); ++i)
    pins.push_back(i < kRows ? PinShape{{-8, rowY(i)}, kLeft} : PinShape{{8, rowY(i - kRows)}, kRight});
  return pins;
}
QRectF esp32Body(const Params &) { return {-kWide, -kHigh, 2 * kWide, 2 * kHigh}; }

void drawEsp32(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  const auto thin = [&g](double width) {
    QPen pen = g.pen();
    pen.setWidthF(width);
    g.setPen(pen);
  };
  g.setBrush(colors.fill);
  g.drawRoundedRect(esp32Body(p), 0.8, 0.8);
  for (int i = 0; i < static_cast<int>(std::size(kEsp32Names)); ++i) {
    const double side = i < kRows ? -1 : 1, y = rowY(i % kRows);
    line(g, side * 8, y, side * kWide, y);
    drawText(g, kEsp32Names[i], {side * 5.6, y}, state.rotation, 11);
  }

  // The module with its antenna, and the socket for USB.
  thin(0.12);
  g.drawRect(QRectF(-3.4, -14.6, 6.8, 9.6));
  QPolygonF antenna;
  for (int i = 0; i < 6; ++i) {
    const double x = -2.75 + 1.1 * i, first = i % 2 ? -12.9 : -14, second = i % 2 ? -14 : -12.9;
    antenna << QPointF(x, first) << QPointF(x, second);
  }
  g.drawPolyline(antenna);
  g.drawRect(QRectF(-2.6, -12.1, 5.2, 6.3));
  drawText(g, "ESP32", {0, -9}, state.rotation, 13);
  g.drawRoundedRect(QRectF(-1.6, 13.4, 3.2, 2.6), 0.3, 0.3);
  drawText(g, "USB", {0, 12.5}, state.rotation, 9);

  // The LED of pin 2.
  const QRectF led(-1.1, 5, 2.2, 1.3);
  g.drawRect(led);
  if (state.light > 0.01) {
    QColor lit = state.lit;
    lit.setAlphaF(static_cast<float>(std::clamp(0.25 + 0.75 * state.light, 0.0, 1.0)));
    g.setBrush(lit);
    g.drawRect(led);
    for (const double x : {-1.7, 1.7}) line(g, x, 5.65, x + (x < 0 ? -0.8 : 0.8), 5.65); // not by color alone
  }
  drawText(g, "LED 2", {0, 7.2}, state.rotation, 9);

  QString name = QString::fromStdString(state.chosen);
  if (name.size() > 15) name = name.left(14) + QStringLiteral("\u2026");
  if (!name.isEmpty()) drawText(g, name.toUtf8().constData(), {0, 0.5}, state.rotation, 11);
}

void esp32Icon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-2, -2.2, 4, 4.4));
  for (int i = 0; i < 5; ++i)
    for (const double side : {-1.0, 1.0}) line(g, 2 * side, i * 0.9 - 1.8, 2.7 * side, i * 0.9 - 1.8);
  g.drawPolyline(QPolygonF({{-1.2, -0.9}, {-1.2, -1.6}, {-0.4, -1.6}, {-0.4, -0.9}, {0.4, -0.9}, {0.4, -1.6}, {1.2, -1.6}, {1.2, -0.9}}));
  drawText(g, "ESP", {0, 0.7}, 0, 14);
}

} // namespace

void addBoardSymbols(std::vector<Symbol> &all) {
  static const char *const boards = QT_TRANSLATE_NOOP("Symbols", "Boards with a program");
  all.push_back({"esp32", QT_TRANSLATE_NOOP("Symbols", "ESP32 board"), boards, "analog iot microcontroller devkit arduino code sketch wifi", false, esp32Pins, esp32Body, drawEsp32, esp32Icon});
}

} // namespace app
