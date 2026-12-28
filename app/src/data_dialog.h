// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "io/document.h"

#include <QDialog>

class QLineEdit;
class QSpinBox;
class QTableWidget;
class QTableWidgetItem;

namespace app {

// Edits the bytes of a ROM or data sequencer: bit by bit with a click, as
// hexadecimal numbers, or as text.
class DataDialog : public QDialog {
  Q_OBJECT

public:
  static bool handles(const std::string &type);

  explicit DataDialog(const io::Component &component, QWidget *parent = nullptr);
  std::vector<std::uint8_t> bytes() const;

private:
  void setRows(int count);
  void setByte(int row, unsigned value);
  unsigned byte(int row) const;
  void toggle(int row, int column);
  void hexEdited(QTableWidgetItem *item);
  void fillWithText();

  bool fixed_; // the size of a ROM cannot be chosen
  QTableWidget *table_;
  QSpinBox *count_;
  QLineEdit *text_;
};

} // namespace app
