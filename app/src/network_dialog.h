// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "io/document.h"

#include <QDialog>

#include <map>
#include <string>
#include <vector>

class QCheckBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace app {

// Edits a part of the network or of the dashboard: its name, password or topic, its
// values, and the pages of a web server.
class NetworkDialog : public QDialog {
  Q_OBJECT

public:
  static bool handles(const std::string &type);

  explicit NetworkDialog(const io::Component &component, QWidget *parent = nullptr);
  const std::map<std::string, std::string> &texts() const { return texts_; }
  const std::vector<double> &values() const { return values_; }

private:
  void check(); // reads all fields; only usable ones can be accepted
  void addPages(QFormLayout &layout);
  void showPage();

  std::string type_;
  std::map<std::string, std::string> texts_;
  std::vector<double> values_;
  std::map<std::string, QLineEdit *> fields_;
  std::map<std::size_t, QLineEdit *> numbers_;
  std::map<std::size_t, QCheckBox *> boxes_; // for values that are 0 or 1
  QListWidget *pages_ = nullptr;
  QPlainTextEdit *page_ = nullptr;
  QPushButton *remove_ = nullptr;
  QLabel *message_;
  QPushButton *ok_;
};

} // namespace app
