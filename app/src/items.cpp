// SPDX-License-Identifier: GPL-3.0-or-later
#include "items.h"

#include "symbols.h"
#include "value_style.h"

#include <QCoreApplication>
#include <QPainter>
#include <QPalette>
#include <QStyleOptionGraphicsItem>

#include <utility>

namespace app {
namespace {

constexpr double kDotRadius = 3.5;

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

void ComponentItem::setValues(std::optional<core::Logic> position, std::vector<core::Logic> pins) {
  if (position == position_ && pins == pins_) return;
  position_ = position;
  pins_ = std::move(pins);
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
  SymbolState state{component_.rotation, position_, valuePen(core::Logic::One, option->palette).color()};
  if (!state.value && !pins_.empty()) state.value = pins_[0];
  symbol->draw(*g, component_.params, colors, state);
  g->restore();

  // An open ring marks a pin that is not connected yet.
  const bool selected = option->state & QStyle::State_Selected;
  g->setBrush(colors.fill);
  const auto pins = symbol->pins(component_.params);
  for (std::size_t i = 0; i < pins.size(); ++i)
    if (i >= wired_.size() || !wired_[i]) {
      const std::optional<core::Logic> value = i < pins_.size() ? std::optional(pins_[i]) : std::nullopt;
      g->setPen(linePen(selected ? colors.line : valuePen(value, option->palette).color(), 0.12));
      g->drawEllipse(QPointF(pins[i].position.x, pins[i].position.y), 0.3, 0.3);
    }

  if (selected) {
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

void WireItem::setDots(std::vector<io::Point> dots) {
  if (dots == dots_) return;
  prepareGeometryChange();
  dots_ = std::move(dots);
  update();
}

void WireItem::setValue(std::optional<core::Logic> value, bool unstable) {
  if (value == value_ && unstable == unstable_) return;
  if (value != value_) setToolTip(value ? valueDescription(*value) : QString());
  value_ = value;
  unstable_ = unstable;
  update();
}

QRectF WireItem::boundingRect() const {
  QRectF area = polyline(path_).boundingRect();
  for (const io::Point dot : dots_) area |= QRectF(toScene(dot), QSizeF(0.1, 0.1));
  return area.adjusted(-kGrid / 2, -kGrid / 2, kGrid / 2, kGrid / 2);
}

QPainterPath WireItem::shape() const {
  QPainterPathStroker stroker;
  stroker.setWidth(kGrid * 0.8);
  return stroker.createStroke(polyline(path_));
}

void WireItem::paint(QPainter *g, const QStyleOptionGraphicsItem *option, QWidget *) {
  const QPainterPath line = polyline(path_);
  // Marks go behind the line, so that its value stays readable.
  if (unstable_) {
    g->setPen(linePen(unstableColor(option->palette), 9));
    g->drawPath(line);
  }
  if (option->state & QStyle::State_Selected) {
    QColor mark = option->palette.color(QPalette::Highlight);
    mark.setAlphaF(0.55F);
    g->setPen(linePen(mark, 7.5));
    g->drawPath(line);
  }
  g->setPen(valuePen(value_, option->palette));
  g->drawPath(line);
  g->setBrush(g->pen().color());
  g->setPen(Qt::NoPen);
  for (const io::Point dot : dots_) g->drawEllipse(toScene(dot), kDotRadius, kDotRadius);
}

void JunctionItem::setValue(std::optional<core::Logic> value) {
  if (value == value_) return;
  value_ = value;
  update();
}

QRectF JunctionItem::boundingRect() const { return {-5, -5, 10, 10}; }

void JunctionItem::paint(QPainter *g, const QStyleOptionGraphicsItem *option, QWidget *) {
  g->setPen(Qt::NoPen);
  const bool selected = option->state & QStyle::State_Selected;
  g->setBrush(selected ? lineColor(option) : valuePen(value_, option->palette).color());
  g->drawEllipse(QPointF(0, 0), kDotRadius, kDotRadius);
}

} // namespace app
