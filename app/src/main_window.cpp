// SPDX-License-Identifier: GPL-3.0-or-later
#include "main_window.h"

#include "app_info.h"

namespace app {

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
  setWindowTitle(QString::fromUtf8(kDisplayName));
  resize(1100, 700);
}

} // namespace app
