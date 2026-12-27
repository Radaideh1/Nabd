// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "edit.h"

#include <QGraphicsItem>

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

class ComponentItem : public DocumentItem {
public:
  using DocumentItem::DocumentItem;
  // `wired` tells for each pin whether a wire ends there.
  void show(const io::Component &component, std::vector<bool> wired);

  QRectF boundingRect() const override;
  QPainterPath shape() const override; // the body without the pins
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;

private:
  io::Component component_;
  std::vector<bool> wired_;
};

class WireItem : public DocumentItem {
public:
  using DocumentItem::DocumentItem;
  void show(const edit::Path &path);
  const edit::Path &path() const { return path_; }

  QRectF boundingRect() const override;
  QPainterPath shape() const override;
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;

private:
  edit::Path path_;
};

class JunctionItem : public DocumentItem {
public:
  using DocumentItem::DocumentItem;
  QRectF boundingRect() const override;
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;
};

QPainterPath polyline(const edit::Path &path);

} // namespace app
