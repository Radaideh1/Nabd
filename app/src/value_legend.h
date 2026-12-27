// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

namespace app {

// Explains the line styles of the four signal values.
class ValueLegend : public QWidget {
  Q_OBJECT

public:
  explicit ValueLegend(QWidget *parent = nullptr);
  QSize sizeHint() const override;

protected:
  void paintEvent(QPaintEvent *) override;
};

} // namespace app
