// SPDX-License-Identifier: GPL-3.0-or-later
#include <QApplication>
#include <QPalette>
#include <catch2/catch_session.hpp>

int main(int argc, char *argv[]) {
  QApplication qtApp(argc, argv);
  // For screenshots of the light theme on a computer that uses the dark one.
  if (qEnvironmentVariableIsSet("LIGHT_THEME")) {
    QApplication::setStyle("fusion");
    QApplication::setPalette(QPalette(QColor(0xF0, 0xF0, 0xF0)));
  }
  return Catch::Session().run(argc, argv);
}
