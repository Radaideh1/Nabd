// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"
#include "simulation.h"
#include "web_page.h"

#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class QTextBrowser;
class QVBoxLayout;

namespace app {

// What goes through the network of the circuit, and a small browser for the pages of
// its boards. Nothing of it leaves the computer.
class NetworkPanel : public QWidget {
  Q_OBJECT

public:
  explicit NetworkPanel(Simulation &simulation, QWidget *parent = nullptr);
  void open(const QString &address); // in the browser

private:
  QWidget *makeBrowser();
  QWidget *makeMessages();
  void updateMessages();
  void updatePage();
  void showForms();
  void submit(const WebForm &form, const QWidget *fields, const WebField &button);

  Simulation &simulation_;
  QTabWidget *tabs_;
  QPlainTextEdit *messages_;
  std::uint64_t shown_ = 0;
  QLineEdit *address_;
  QTextBrowser *text_;
  QLabel *state_;
  QWidget *forms_;
  QVBoxLayout *formsLayout_;
  net::Browser::Page page_;
  WebPage content_;
  double loadedAt_ = 0; // for pages that load themselves again
};

} // namespace app
