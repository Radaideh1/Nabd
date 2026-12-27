// SPDX-License-Identifier: GPL-3.0-or-later
#include "items.h"

#include "symbols.h"

#include <QCoreApplication>
#include <QPainter>
#include <QPalette>
#include <QStyleOptionGraphicsItem>

#include <utility>

namespace app {
namespace {

QColor lineColor(const QStyleOptionGraphicsItem *option) {
  const bool selected = option->state & QStyle::State_Selected;
  return option->palette.color(selected ? QPalette::Highlight : QPalette::Text);
}

QPen linePen(const QColor &color, double width) {
  return QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
}

} // namespace

QPainterPath polyline(const edit::Path &path) {
  QPainterPath out;
  for (std::size_t i = 0; i < path.size(); ++i)
    i == 0 ? out.moveTo(toScene(path[i])) : out.lineTo(toScene(path[i]));
  return out;
}

void ComponentItem::show(const io::Component &component, std::vector<bool> wired) {
  if (component == component_ && wired == wired_) return;
  prepareGeometryChange();
  component_ = component;
  wired_ = std::move(wired);
  setPos(toScene(component.position));
  setRotation(90 * component.rotation);
  setToolTip(QCoreApplication::translate("Symbols", findSymbol(component.type)->name));
  update();
}

QRectF ComponentItem::boundingRect() const {
  const Symbol *symbol = findSymbol(component_.type);
  if (!symbol) return {};
  QRectF r = symbol->body(component_.params);
  for (const PinShape &pin : symbol->pins(component_.params))
    r |= QRectF(pin.position.x - 0.5, pin.position.y - 0.5, 1, 1);
  r.adjust(-0.5, -0.5, 0.5, 0.5);
  return {r.topLeft() * kGrid, r.size() * kGrid};
}

QPainterPath ComponentItem::shape() const {
  QPainterPath path;
  if (const Symbol *symbol = findSymbol(component_.type)) {
    const QRectF r = symbol->body(component_.params);
    path.addRect({r.topLeft() * kGrid, r.size() * kGrid});
  }
  return path;
}

void ComponentItem::paint(QPainter *g, const QStyleOptionGraphicsItem *option, QWidget *) {
  const Symbol *symbol = findSymbol(component_.type);
  if (!symbol) return;
  const SymbolColors colors{lineColor(option), option->palette.color(QPalette::Base)};
  g->scale(kGrid, kGrid);
  g->setPen(linePen(colors.line, kLineWidth));
  g->save();
  symbol->draw(*g, component_.params, colors, component_.rotation);
  g->restore();

  // An open ring marks a pin that is not connected yet.
  g->setPen(linePen(colors.line, 0.1));
  g->setBrush(colors.fill);
  const auto pins = symbol->pins(component_.params);
  for (std::size_t i = 0; i < pins.size(); ++i)
    if (i >= wired_.size() || !wired_[i])
      g->drawEllipse(QPointF(pins[i].position.x, pins[i].position.y), 0.3, 0.3);

  if (option->state & QStyle::State_Selected) {
    g->setBrush(Qt::NoBrush);
    g->setPen(QPen(colors.line, 0.08, Qt::DashLine));
    g->drawRect(symbol->body(component_.params).adjusted(-0.4, -0.4, 0.4, 0.4));
  }
}

void WireItem::show(const edit::Path &path) {
  if (path == path_) return;
  prepareGeometryChange();
  path_ = path;
  update();
}

QRectF WireItem::boundingRect() const {
  return polyline(path_).boundingRect().adjusted(-kGrid / 2, -kGrid / 2, kGrid / 2, kGrid / 2);
}

QPainterPath WireItem::shape() const {
  QPainterPathStroker stroker;
  stroker.setWidth(kGrid * 0.8);
  return stroker.createStroke(polyline(path_));
}

void WireItem::paint(QPainter *g, const QStyleOptionGraphicsItem *option, QWidget *) {
  const bool selected = option->state & QStyle::State_Selected;
  g->setPen(linePen(lineColor(option), kLineWidth * kGrid * (selected ? 1.6 : 1)));
  g->drawPath(polyline(path_));
}

QRectF JunctionItem::boundingRect() const { return {-5, -5, 10, 10}; }

void JunctionItem::paint(QPainter *g, const QStyleOptionGraphicsItem *option, QWidget *) {
  g->setPen(Qt::NoPen);
  g->setBrush(lineColor(option));
  g->drawEllipse(QPointF(0, 0), 3.5, 3.5);
}

} // namespace app
