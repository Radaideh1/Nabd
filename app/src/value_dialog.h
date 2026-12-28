// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "io/document.h"

#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;

namespace app {

// Edits the values of an analog part, written like "10k" or "4.7u".
class ValueDialog : public QDialog {
  Q_OBJECT

public:
  static bool handles(const std::string &type); // true if the type has values

  explicit ValueDialog(const io::Component &component, QWidget *parent = nullptr);
  const std::vector<double> &values() const { return values_; }

private:
  void check(); // reads all fields; only usable values can be accepted

  std::string type_;
  std::vector<double> values_;
  std::vector<QLineEdit *> fields_;
  QLabel *message_;
  QPushButton *ok_;
};

} // namespace app
