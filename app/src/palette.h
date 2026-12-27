// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

class QLineEdit;
class QListWidget;

namespace app {

// The list of components with a search field.
class Palette : public QWidget {
  Q_OBJECT

public:
  explicit Palette(QWidget *parent = nullptr);

public slots:
  void focusSearch();

signals:
  // Double-click or Enter: place the component without dragging. The text is
  // one for findVariant().
  void componentChosen(const QString &variant);

protected:
  void changeEvent(QEvent *) override;

private:
  void filter(const QString &text);
  void updateIcons();

  QLineEdit *search_;
  QListWidget *list_;
};

} // namespace app
