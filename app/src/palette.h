// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStringList>
#include <QWidget>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

namespace app {

// The components in groups that open and close, with a search field.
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
  void updateColors();
  void saveCollapsed();
  bool hasSection(const char *category) const;
  QTreeWidgetItem *section(const char *category);

  QLineEdit *search_;
  QTreeWidget *tree_;
  QStringList collapsed_; // groups that are closed while nothing is searched
  bool searching_ = false;
};

} // namespace app
