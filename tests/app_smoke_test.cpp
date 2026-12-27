// SPDX-License-Identifier: GPL-3.0-or-later
#include "app_info.h"
#include "main_window.h"

#include <QApplication>
#include <cstdio>

int main(int argc, char *argv[]) {
  QApplication qtApp(argc, argv);
  app::MainWindow window;
  window.show();
  QApplication::processEvents();

  if (!window.isVisible() || window.windowTitle() != QString("Untitled[*] - ") + QString::fromUtf8(app::kDisplayName)) {
    std::fputs("main window did not open with the expected title\n", stderr);
    return 1;
  }
  return 0;
}
