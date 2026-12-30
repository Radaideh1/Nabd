// SPDX-License-Identifier: GPL-3.0-or-later
// The power report: what each part takes, and how long the battery lasts.
#pragma once

#include <QDialog>

class QPlainTextEdit;

namespace app {

class Editor;
class Simulation;


class PowerDialog : public QDialog {
  Q_OBJECT

public:
  PowerDialog(const Editor &editor, const Simulation &simulation, QWidget *parent = nullptr);
  void refresh();

private:
  const Editor &editor_;
  const Simulation &simulation_;
  QPlainTextEdit *text_;
};

} // namespace app
