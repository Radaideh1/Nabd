// SPDX-License-Identifier: GPL-3.0-or-later
#include "value_style.h"

#include <QCoreApplication>
#include <QPalette>

namespace app {

using core::Logic;

QPen valuePen(std::optional<Logic> value, const QPalette &palette) {
  const bool dark = palette.color(QPalette::Base).lightness() < 128;
  QPen pen(palette.color(QPalette::Text), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
  if (!value) return pen;
  // Pattern lengths are multiples of the line width.
  switch (*value) {
  case Logic::Zero:
    pen.setColor(dark ? QColor(0x78, 0xB4, 0xFF) : QColor(0x1F, 0x5F, 0xBF));
    pen.setWidthF(1.4);
    break;
  case Logic::One:
    pen.setColor(dark ? QColor(0xFF, 0xB0, 0x20) : QColor(0xB8, 0x55, 0x00));
    pen.setWidthF(3.2);
    break;
  case Logic::Z:
    pen.setColor(dark ? QColor(0xA8, 0xA8, 0xA8) : QColor(0x68, 0x68, 0x68));
    pen.setWidthF(2);
    pen.setDashPattern({0.1, 2.4});
    break;
  case Logic::X:
    pen.setColor(dark ? QColor(0xFF, 0x70, 0x90) : QColor(0xC0, 0x10, 0x40));
    pen.setWidthF(2);
    pen.setDashPattern({3, 2.5});
    break;
  }
  return pen;
}

QColor litColor() { return QColor(0xFF, 0xB0, 0x20); }

QColor unstableColor(const QPalette &palette) {
  return palette.color(QPalette::Base).lightness() < 128 ? QColor(0x80, 0x70, 0x00) : QColor(0xFF, 0xE8, 0x60);
}

QString valueName(Logic value) { return QString(QLatin1Char("01ZX"[static_cast<int>(value)])); }

QString valueDescription(Logic value) {
  switch (value) {
  case Logic::Zero: return QCoreApplication::translate("Values", "0: low");
  case Logic::One: return QCoreApplication::translate("Values", "1: high");
  case Logic::Z: return QCoreApplication::translate("Values", "Z: not driven");
  case Logic::X: return QCoreApplication::translate("Values", "X: unknown or conflict");
  }
  return {};
}

} // namespace app
