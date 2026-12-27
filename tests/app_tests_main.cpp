// SPDX-License-Identifier: GPL-3.0-or-later
#include "crash_trace.h"

#include <QApplication>
#include <QPalette>
#include <QSettings>
#include <QTemporaryDir>
#include <catch2/catch_session.hpp>

int main(int argc, char *argv[]) {
  AddVectoredExceptionHandler(1, printCrash);
  QApplication qtApp(argc, argv);
  // Tests must not touch the settings of the person who runs them.
  const QTemporaryDir settings;
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
  // For screenshots of the light theme on a computer that uses the dark one.
  if (qEnvironmentVariableIsSet("LIGHT_THEME")) {
    QApplication::setStyle("fusion");
    QApplication::setPalette(QPalette(QColor(0xF0, 0xF0, 0xF0)));
  }
  return Catch::Session().run(argc, argv);
}
