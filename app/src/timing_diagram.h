// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"
#include "simulation.h"

#include <QAbstractScrollArea>

#include <optional>
#include <vector>

class QLabel;

namespace app {

// Draws the recorded signals over time, one row for each.
class TimingView : public QAbstractScrollArea {
  Q_OBJECT

public:
  struct Signal {
    io::ItemId item = 0; // the component or wire it belongs to
    std::uint32_t net = 0;
    QString name = {};
  };

  explicit TimingView(const Simulation &simulation, QWidget *parent = nullptr);

  void setSignals(std::vector<Signal> list);
  const std::vector<Signal> &signalList() const { return signals_; }

  double scale() const { return scale_; } // pixels per unit of time
  bool following() const { return follow_; }
  int xOf(double time) const;
  int rowTop(std::size_t row) const;
  int nameWidth() const { return nameWidth_; }

public slots:
  void zoomIn() { zoom(2, plotCenter()); }
  void zoomOut() { zoom(0.5, plotCenter()); }
  void followLatest(); // keeps the newest time in view
  void refresh();      // the simulation went on

signals:
  void signalClicked(io::ItemId item);
  void infoChanged(const QString &text);

protected:
  void paintEvent(QPaintEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void scrollContentsBy(int dx, int dy) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void wheelEvent(QWheelEvent *) override;
  void keyPressEvent(QKeyEvent *) override;
  bool viewportEvent(QEvent *) override;

private:
  double plotCenter() const;
  double plotWidth() const;
  double timeAt(double x) const { return left_ + (x - nameWidth_) / scale_; }
  void zoom(double factor, double x);
  void updateScrollBars();
  void setHover(std::optional<core::Tick> time);
  void tellInfo();
  void drawSignal(QPainter &g, const SignalLog::Track &track, int top) const;

  const Simulation &simulation_;
  std::vector<Signal> signals_;
  double scale_ = 0.1;
  double left_ = 0; // time at the left edge
  bool follow_ = true;
  bool updating_ = false; // the scroll bars are set by the program
  int nameWidth_ = 80;
  std::optional<core::Tick> hover_, marker_;
};

// The timing view with its buttons, and the choice of signals: every switch,
// button, clock and LED, and the wires the user adds.
class TimingDiagram : public QWidget {
  Q_OBJECT

public:
  TimingDiagram(Editor &editor, Simulation &simulation, QWidget *parent = nullptr);

  TimingView &view() { return *view_; }
  // Adds these wires, or takes them away if all of them are shown.
  void toggleWires(const std::vector<io::ItemId> &wires);

signals:
  void signalClicked(io::ItemId item);

private:
  void updateSignals();

  Editor &editor_;
  Simulation &simulation_;
  TimingView *view_;
  std::vector<std::pair<io::ItemId, int>> wires_; // with the number in the name
  int lastWire_ = 0;
};

} // namespace app
