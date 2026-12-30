// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"
#include "simulation.h"

#include <QElapsedTimer>
#include <QWidget>

#include <map>
#include <optional>
#include <vector>

class QLabel;

namespace app {

// Draws the recorded voltages and currents over time, each quantity with an
// axis of its own.
class CurvesView : public QWidget {
  Q_OBJECT

public:
  static constexpr int kMaxCurves = 8; // more colors could not be told apart

  struct Curve {
    Probe probe;
    QString name = {};
    int slot = 0; // color and number, from 0; a curve keeps it
    bool operator==(const Curve &) const = default;
  };

  explicit CurvesView(const Simulation &simulation, QWidget *parent = nullptr);

  void setCurves(std::vector<Curve> curves);
  const std::vector<Curve> &curves() const { return curves_; }

  double span() const { return span_; } // seconds from the left to the right edge
  bool following() const { return follow_; }
  double timeAt(double x) const;
  double xOf(double time) const;
  QRectF plotArea(Probe::Quantity quantity) const; // empty without such curves
  // The lowest and highest value on the axis.
  std::pair<double, double> range(Probe::Quantity quantity) const;
  // Value of a curve at a time, between two recorded ones. In a dense place
  // this is the lowest and the highest. Empty outside of the record.
  std::optional<std::pair<double, double>> valueAt(std::size_t curve, double time) const;

public slots:
  void zoomIn() { zoom(0.5, follow_ ? right() : (left() + right()) / 2); }
  void zoomOut() { zoom(2, follow_ ? right() : (left() + right()) / 2); }
  void followLatest();
  void fitSpeed(); // shows some seconds of the wall clock again
  void refresh();  // the simulation went on

signals:
  void curveClicked(io::ItemId item);
  void infoChanged(const QString &text);

protected:
  void paintEvent(QPaintEvent *) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void leaveEvent(QEvent *) override;
  void wheelEvent(QWheelEvent *) override;
  void keyPressEvent(QKeyEvent *) override;

private:
  double left() const;
  double right() const;
  bool has(Probe::Quantity quantity) const;
  void zoom(double factor, double x);
  void moveTo(double end);
  void setHover(std::optional<double> x);
  void tellInfo();
  std::optional<std::size_t> nameAt(QPointF at) const;
  QRectF nameArea(std::size_t curve) const;
  void drawAxis(QPainter &g, Probe::Quantity quantity) const;
  void drawCurve(QPainter &g, std::size_t curve) const;
  void drawTag(QPainter &g, const QRectF &tag, std::size_t curve) const;
  void drawTags(QPainter &g, Probe::Quantity quantity) const;
  void drawNames(QPainter &g) const;

  const Simulation &simulation_;
  std::vector<Curve> curves_;
  double span_ = 8;
  double end_ = 0; // time at the right edge, unless it follows the latest
  double speed_ = 1; // of the simulation, when the span was chosen
  bool follow_ = true;
  QElapsedTimer painted_; // since the last picture while time runs
  std::optional<double> hover_, marker_; // x of the mouse, time of the marker
  std::optional<std::size_t> pointed_;   // curve whose name is under the mouse
  std::optional<QPointF> pressed_;
  double pressedEnd_ = 0;
  bool dragged_ = false;
};

// The view with its buttons, and the choice of curves: every voltmeter and
// ammeter, and the wires and parts the user adds.
class Curves : public QWidget {
  Q_OBJECT

public:
  Curves(Editor &editor, Simulation &simulation, QWidget *parent = nullptr);

  CurvesView &view() { return *view_; }
  // True for analog wires and for parts with a voltage and a current.
  bool canShow(io::ItemId item) const;
  // Adds these, or takes them away if all of them are shown.
  void toggle(const std::vector<io::ItemId> &items);

signals:
  void curveClicked(io::ItemId item);

private:
  void updateCurves();

  Editor &editor_;
  Simulation &simulation_;
  CurvesView *view_;
  QLabel *hint_;
  std::vector<io::ItemId> added_;
  std::map<io::ItemId, int> wireNumbers_;
  std::map<Probe, int> slots_;
};

} // namespace app
