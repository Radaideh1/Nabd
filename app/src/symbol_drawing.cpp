// SPDX-License-Identifier: GPL-3.0-or-later
#include "symbol_drawing.h"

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
  g.drawText(QRectF(-30, -15, 60, 30), Qt::AlignCenter, QString::fromLatin1(text));
  g.restore();
}

} // namespace app
