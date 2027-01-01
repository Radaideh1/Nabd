// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "devices/device.h"
#include "edit.h"
#include "net/mqtt.h"

#include <QGraphicsItem>

#include <optional>
#include <string>
#include <vector>

// What the scene shows. The items only draw; EditorScene does all editing.
namespace app {

inline constexpr double kGrid = 10; // scene units per grid step

inline QPointF toScene(io::Point p) { return QPointF(p.x, p.y) * kGrid; }

class DocumentItem : public QGraphicsItem {
public:
  explicit DocumentItem(io::ItemId id) : id_(id) { setFlag(ItemIsSelectable); }
  io::ItemId id() const { return id_; }

private:
  io::ItemId id_;
};

// What the simulation tells about a component.
struct ComponentValues {
  std::optional<core::Logic> position = {}; // of a switch or button
  std::vector<unsigned> numbers = {};       // on a key pad or each slider
  std::vector<core::Logic> pins = {};       // or empty if there are no logic values
  std::string reading = {};            // of a meter
  double load = 0;                     // of an LED
  QString details = {};                // for the tool tip
  std::string chosen = {};             // the rest: see SymbolState
  bool moved = false;
  double turn = 0;
  std::vector<double> currents = {};
  double light = 0;
  std::optional<QRgb> color = {};      // of that light, if it can have any
  std::optional<devices::Picture> picture = {}; // of a display
  std::optional<net::Widget> widget = {}; // of the dashboard
  double now = 0;                      // for a curve of the dashboard
  bool faulty = false;                 // it causes the fault that is reported
  bool plusMarked = false;             // the curve of its voltage counts from here
  bool operator==(const ComponentValues &) const = default;
};

class ComponentItem : public DocumentItem {
public:
  using DocumentItem::DocumentItem;
  // `wired` tells for each pin whether a wire ends there.
  void show(const io::Component &component, std::vector<bool> wired);
  void setValues(ComponentValues values);
  const ComponentValues &values() const { return values_; }
  std::size_t pinCount() const { return wired_.size(); }
  QRectF labelArea() const { return labelArea_; }

  QRectF boundingRect() const override;
  QPainterPath shape() const override; // the body without the pins
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;

private:
  void updateToolTip();

  io::Component component_;
  std::vector<bool> wired_;
  ComponentValues values_;
  int drawnLoad_ = 0; // as it looks, see lookOf()
  QRectF labelArea_; // relative to the position, but not rotated
};

class WireItem : public DocumentItem {
public:
  using DocumentItem::DocumentItem;
  void show(const edit::Path &path);
  // Marks places where the line meets others of its net.
  void setDots(std::vector<io::Point> dots);
  const std::vector<io::Point> &dots() const { return dots_; }
  const edit::Path &path() const { return path_; }
  // Digital wires have a logic value, analog ones a voltage.
  void setValue(std::optional<core::Logic> value, bool unstable, std::optional<double> voltage = {});
  std::optional<core::Logic> value() const { return value_; }

  QRectF boundingRect() const override;
  QPainterPath shape() const override;
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;

private:
  edit::Path path_;
  std::optional<core::Logic> value_;
  bool unstable_ = false;
  std::optional<double> voltage_;
  std::vector<io::Point> dots_;
};

class JunctionItem : public DocumentItem {
public:
  using DocumentItem::DocumentItem;
  void setValue(std::optional<core::Logic> value);

  QRectF boundingRect() const override;
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;

private:
  std::optional<core::Logic> value_;
};

QPainterPath polyline(const edit::Path &path);

} // namespace app
