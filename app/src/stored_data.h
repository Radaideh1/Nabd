// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"
#include "simulation.h"

#include <QElapsedTimer>
#include <QWidget>

#include <cstdint>
#include <map>
#include <vector>

class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace app {

// What boards, memory chips and SD cards keep without power: their values and files,
// what is in them, and a button that erases all of one part.
class StoredData : public QWidget {
  Q_OBJECT

public:
  StoredData(Editor &editor, Simulation &simulation, QWidget *parent = nullptr);

protected:
  void showEvent(QShowEvent *event) override;

private:
  void update();
  void showChosen();
  void eraseChosen();
  io::ItemId chosenPart() const; // 0 without one

  Editor &editor_;
  Simulation &simulation_;
  QTreeWidget *all_;
  QPlainTextEdit *content_;
  QPushButton *erase_;
  struct Part {
    QString name;
    std::vector<std::uint8_t> bytes;
    bool operator==(const Part &) const = default;
  };
  std::map<io::ItemId, Part> shown_;
  QElapsedTimer last_;
};

} // namespace app
