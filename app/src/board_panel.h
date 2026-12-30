// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"
#include "program_files.h"
#include "simulation.h"

#include <QStringDecoder>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;

namespace app {

// The program of a board: its file, its mistakes, what it sends with Serial, and
// what goes over the wires between it and other chips.
class BoardPanel : public QWidget {
  Q_OBJECT

public:
  BoardPanel(Editor &editor, Simulation &simulation, ProgramFiles &files, QWidget *parent = nullptr);

  io::ItemId board() const { return board_; } // 0 if there is none
  void showBoard(io::ItemId board);

signals:
  void chooseRequested(io::ItemId board);
  void usbRequested(io::ItemId board, bool plugged);
  void openRequested(io::ItemId board, int line, const QString &file = {});

private:
  void updateBoards();
  void updateState();
  void updateOutput();
  void updateTalks();
  void send();

  Editor &editor_;
  Simulation &simulation_;
  ProgramFiles &files_;
  io::ItemId board_ = 0;
  QComboBox *boards_;
  QLabel *file_;
  QLabel *message_;
  QPushButton *choose_, *open_;
  QCheckBox *usb_;
  QTabWidget *tabs_;
  QPlainTextEdit *output_, *talks_;
  QLineEdit *input_;
  QPushButton *send_;
  std::uint64_t shown_ = 0; // bytes of the output
  std::uint64_t shownTalks_ = 0;
  std::int64_t shownEnd_ = 0; // of the last one, which can still grow
  QStringDecoder decoder_{QStringDecoder::Utf8};
};

} // namespace app
