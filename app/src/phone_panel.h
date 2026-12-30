// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace app {

class Simulation;

// The phone of the simulator: it finds the boards that offer values over Bluetooth
// Low Energy, connects to one, shows its values and writes them.
class PhonePanel : public QWidget {
  Q_OBJECT

public:
  explicit PhonePanel(Simulation &simulation, QWidget *parent = nullptr);
  void refresh();

private:
  void connectOrLeave();
  void write();

  Simulation &simulation_;
  QListWidget *devices_, *values_;
  QPushButton *connect_, *write_;
  QLineEdit *text_;
  QLabel *state_;
};

} // namespace app
