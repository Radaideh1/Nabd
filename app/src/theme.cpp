// SPDX-License-Identifier: GPL-3.0-or-later
#include "theme.h"

#include <QApplication>
#include <QPalette>
#include <QSettings>
#include <QStyle>
#include <QStyleHints>

namespace app {
namespace {

const char *const kKey = "theme";
const char *const kNames[] = {"system", "light", "dark"};

QPalette paletteFor(bool dark) {
  const QColor window = dark ? QColor(0x2B, 0x2D, 0x31) : QColor(0xF0, 0xF0, 0xF0);
  const QColor base = dark ? QColor(0x1C, 0x1D, 0x20) : QColor(0xFF, 0xFF, 0xFF);
  const QColor text = dark ? QColor(0xE8, 0xE8, 0xE8) : QColor(0x10, 0x10, 0x10);
  const QColor faint = dark ? QColor(0x80, 0x82, 0x88) : QColor(0x90, 0x90, 0x90);
  const QColor button = dark ? QColor(0x3A, 0x3D, 0x42) : QColor(0xF0, 0xF0, 0xF0);
  QPalette p(button, window); // works out the shades of frames
  p.setColor(QPalette::Base, base);
  p.setColor(QPalette::AlternateBase, window);
  p.setColor(QPalette::ToolTipBase, dark ? button : QColor(0xFF, 0xFF, 0xE8));
  for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText}) {
    p.setColor(role, text);
    p.setColor(QPalette::Disabled, role, faint);
  }
  p.setColor(QPalette::PlaceholderText, faint);
  p.setColor(QPalette::Highlight, dark ? QColor(0x4A, 0xA3, 0xE8) : QColor(0x1F, 0x7F, 0xC8));
  p.setColor(QPalette::HighlightedText, dark ? QColor(0x10, 0x10, 0x10) : QColor(0xFF, 0xFF, 0xFF));
  p.setColor(QPalette::Link, dark ? QColor(0x7C, 0xBE, 0xF5) : QColor(0x0B, 0x5C, 0xA8));
  return p;
}

} // namespace

void applyTheme(Theme theme) {
  static const QString systemStyle = QApplication::style()->name(); // before the first change
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
  // Also colors the title bar.
  QApplication::styleHints()->setColorScheme(theme == Theme::Dark    ? Qt::ColorScheme::Dark
                                             : theme == Theme::Light ? Qt::ColorScheme::Light
                                                                     : Qt::ColorScheme::Unknown);
#endif
  // Native styles do not follow a palette of ours in every widget; Fusion does.
  QApplication::setStyle(theme == Theme::System ? systemStyle : QStringLiteral("fusion"));
  QApplication::setPalette(theme == Theme::System ? QPalette() : paletteFor(theme == Theme::Dark));
}

Theme savedTheme() {
  const QString name = QSettings().value(kKey).toString();
  for (const Theme theme : {Theme::Light, Theme::Dark})
    if (name == kNames[static_cast<int>(theme)]) return theme;
  return Theme::System;
}

void saveTheme(Theme theme) { QSettings().setValue(kKey, kNames[static_cast<int>(theme)]); }

} // namespace app
