// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"
#include "program_files.h"
#include "simulation.h"

#include <QStringDecoder>
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

namespace app {

// The program of a board: its file, its mistakes and what it sends with Serial.
class BoardPanel : public QWidget {
  Q_OBJECT

public:
  BoardPanel(Editor &editor, Simulation &simulation, ProgramFiles &files, QWidget *parent = nullptr);

  io::ItemId board() const { return board_; } // 0 if there is none
  void showBoard(io::ItemId board);

signals:
  void chooseRequested(io::ItemId board);
  void openRequested(io::ItemId board, int line);

private:
  void updateBoards();
  void updateState();
  void updateOutput();
  void send();

  Editor &editor_;
  Simulation &simulation_;
  ProgramFiles &files_;
  io::ItemId board_ = 0;
  QComboBox *boards_;
  QLabel *file_;
  QLabel *message_;
  QPushButton *choose_, *open_;
  QPlainTextEdit *output_;
  QLineEdit *input_;
  QPushButton *send_;
  std::uint64_t shown_ = 0; // bytes of the output
  QStringDecoder decoder_{QStringDecoder::Utf8};
};

} // namespace app
