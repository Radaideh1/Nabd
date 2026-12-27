// SPDX-License-Identifier: GPL-3.0-or-later
#include "value_legend.h"

#include "value_style.h"

#include <QPainter>

namespace app {
namespace {

constexpr core::Logic kValues[] = {core::Logic::Zero, core::Logic::One, core::Logic::Z, core::Logic::X};
constexpr int kEntryWidth = 52, kLineLength = 26;

} // namespace

ValueLegend::ValueLegend(QWidget *parent) : QWidget(parent) {
  QStringList lines;
  for (const core::Logic v : kValues) lines << valueDescription(v);
  setToolTip(lines.join('\n'));
  setAccessibleName(tr("Line styles"));
  setAccessibleDescription(tr("0 thin line, 1 thick line, Z dotted line, X dashed line"));
  setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

QSize ValueLegend::sizeHint() const { return {4 * kEntryWidth, fontMetrics().height() + 4}; }

void ValueLegend::paintEvent(QPaintEvent *) {
  QPainter g(this);
  g.setRenderHint(QPainter::Antialiasing);
  int x = 4;
  for (const core::Logic v : kValues) {
    g.setPen(palette().color(QPalette::WindowText));
    g.drawText(QRect(x, 0, 12, height()), Qt::AlignCenter, valueName(v));
    g.setPen(valuePen(v, palette()));
    g.drawLine(QPointF(x + 15, height() / 2.0), QPointF(x + 15 + kLineLength, height() / 2.0));
    x += kEntryWidth;
  }
}

} // namespace app
