// SPDX-License-Identifier: GPL-3.0-or-later
#include "app_info.h"
#include "main_window.h"
#include "theme.h"

#include <QApplication>

int main(int argc, char *argv[]) {
  QApplication qtApp(argc, argv);
  QApplication::setApplicationName(QString::fromUtf8(app::kDisplayName));
  QApplication::setOrganizationName(QString::fromUtf8(app::kDisplayName)); // folder of the settings
  QApplication::setApplicationVersion(QString::fromUtf8(app::kVersion));

  app::applyTheme(app::savedTheme());

  app::MainWindow window;
  window.show();
  if (const QStringList arguments = QApplication::arguments(); arguments.size() > 1) window.openFile(arguments.at(1));
  return QApplication::exec();
}
