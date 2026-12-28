// SPDX-License-Identifier: GPL-3.0-or-later
#include "symbol_drawing.h"

#include <algorithm>
#include <cmath>

namespace app {

void line(QPainter &g, double x1, double y1, double x2, double y2) {
  g.drawLine(QPointF(x1, y1), QPointF(x2, y2));
}

void drawText(QPainter &g, const char *text, QPointF center, int rotation, int size, bool overline) {
  g.save();
  g.translate(center);
  g.rotate(-90 * rotation);
  QFont font = g.font();
  font.setOverline(overline);
  font.setPixelSize(size); // drawn at a tenth of the size: tiny fonts are inexact
  g.setFont(font);
  g.scale(0.1, 0.1);
  g.drawText(QRectF(-60, -30, 120, 60), Qt::AlignCenter, QString::fromUtf8(text));
  g.restore();
}

namespace {
constexpr double kSliderHalf = 1.7;
constexpr unsigned kSliderStep = 5; // percent
} // namespace

void drawPowerLight(QPainter &g, QPointF center, const SymbolState &state) {
  g.save();
  QPen pen = g.pen();
  pen.setWidthF(kThin);
  g.setPen(pen);
  if (state.light > 0) {
    g.setBrush(state.lit);
    for (int i = 0; i < 4; ++i) { // not by color alone
      const double x = i % 2 == 0 ? 1 : -1, y = i < 2 ? 1 : -1;
      g.drawLine(center + QPointF(0.32 * x, 0.32 * y), center + QPointF(0.52 * x, 0.52 * y));
    }
  }
  g.drawEllipse(center, 0.28, 0.28);
  g.restore();
}

unsigned percentOf(const core::Params &p, const SymbolState &state, std::size_t slider) {
  return slider < state.numbers.size() ? state.numbers[slider] : slider < p.data.size() ? p.data[slider] : 50;
}

void drawSlider(QPainter &g, const core::Params &p, const SymbolColors &colors, const SymbolState &state, QPointF center, std::size_t slider) {
  g.save();
  QPen pen = g.pen();
  pen.setWidthF(kThin);
  g.setPen(pen);
  line(g, center.x() - kSliderHalf, center.y(), center.x() + kSliderHalf, center.y());
  g.setBrush(colors.line);
  g.drawEllipse(center + QPointF(-kSliderHalf + 2 * kSliderHalf * percentOf(p, state, slider) / 100, 0), 0.35, 0.35);
  g.restore();
  const QString text = QString::fromStdString(state.chosen).section('\n', static_cast<qsizetype>(slider), static_cast<qsizetype>(slider));
  drawText(g, text.toUtf8().constData(), center + QPointF(0, 1.05), along(state), 11);
}

std::optional<Choice> sliderAt(QPointF at, QPointF center, std::size_t slider) {
  at -= center;
  if (at.y() < -0.7 || at.y() > 1.7) return std::nullopt;
  const double steps = std::round((at.x() + kSliderHalf) / (2 * kSliderHalf) * 100 / kSliderStep);
  return Choice{static_cast<unsigned>(std::clamp(steps, 0.0, 100.0 / kSliderStep)) * kSliderStep, slider};
}

} // namespace app
