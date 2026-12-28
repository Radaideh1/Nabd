// SPDX-License-Identifier: GPL-3.0-or-later
#include "items.h"

#include "symbols.h"
#include "value_style.h"

#include <QCoreApplication>
#include <QFontMetricsF>
#include <QGraphicsScene>
#include <QPainter>
#include <QPalette>
#include <QStyleOptionGraphicsItem>

#include <algorithm>
#include <utility>

namespace app {
namespace {

constexpr double kDotRadius = 3.5;

// Not option->palette: that one stays as it was when the theme changes.
QPalette colorsOf(const QGraphicsItem &item) { return item.scene()->palette(); }

QColor lineColor(const QStyleOptionGraphicsItem *option, const QPalette &palette) {
  const bool selected = option->state & QStyle::State_Selected;
  return palette.color(selected ? QPalette::Highlight : QPalette::Text);
}

QPen linePen(const QColor &color, double width) {
  return QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
}

QFont labelFont() {
  QFont font;
  font.setPixelSize(13);
  return font;
}

// Beside the body, on the first side without pins, so that no wire runs
// through the text.
QRectF labelPlace(const io::Component &c, const Symbol &symbol) {
  if (c.label.empty()) return {};
  const QTransform turn = QTransform().rotate(90 * c.rotation);
  const QRectF body = turn.mapRect(symbol.body(c.params));
  const QRectF area(body.topLeft() * kGrid, body.size() * kGrid);
  const QSizeF size = QFontMetricsF(labelFont()).size(Qt::TextSingleLine, QString::fromStdString(c.label)) + QSizeF(2, 0);
  const auto used = [&](QPointF side) {
    const auto pins = symbol.pins(c.params);
    return std::any_of(pins.begin(), pins.end(), [&](const PinShape &pin) {
      return (turn.map(QPointF(pin.direction.x, pin.direction.y)) - side).manhattanLength() < 0.5;
    });
  };
  constexpr double kGap = 6;
  QRectF text({}, size);
  text.moveCenter(area.center());
  if (!used({0, -1})) text.moveBottom(area.top() - kGap);
  else if (!used({0, 1})) text.moveTop(area.bottom() + kGap);
  else if (!used({1, 0})) text.moveLeft(area.right() + kGap);
  else if (!used({-1, 0})) text.moveRight(area.left() - kGap);
  else text.moveBottomLeft({area.right() - 5, area.top() - kGap}); // at the corner, where no pin is
  return text;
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
  const Symbol &symbol = *findSymbol(component.type);
  labelArea_ = labelPlace(component, symbol);
  const QString name = QCoreApplication::translate("Symbols", symbol.name);
  setToolTip(component.label.empty() ? name : QString("%1 (%2)").arg(QString::fromStdString(component.label).toHtmlEscaped(), name));
  update();
}

void ComponentItem::setValues(std::optional<core::Logic> position, std::optional<unsigned> number, std::vector<core::Logic> pins) {
  if (position == position_ && number == number_ && pins == pins_) return;
  position_ = position;
  number_ = number;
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
  const QRectF drawn(r.topLeft() * kGrid, r.size() * kGrid);
  return drawn | QTransform().rotate(-90 * component_.rotation).mapRect(labelArea_);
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
  const QPalette palette = colorsOf(*this);
  const SymbolColors colors{lineColor(option, palette), palette.color(QPalette::Base)};
  if (!labelArea_.isEmpty()) {
    g->save();
    g->rotate(-90 * component_.rotation); // the text stays upright
    g->setFont(labelFont());
    g->setPen(colors.line);
    g->drawText(labelArea_, Qt::AlignCenter | Qt::TextSingleLine, QString::fromStdString(component_.label));
    g->restore();
  }
  g->scale(kGrid, kGrid);
  g->setPen(linePen(colors.line, kLineWidth));
  g->save();
  SymbolState state{component_.rotation, position_, litColor(), pins_, number_};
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
      g->setPen(linePen(selected ? colors.line : valuePen(value, palette).color(), 0.12));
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
  const QPalette palette = colorsOf(*this);
  const QPainterPath line = polyline(path_);
  // Marks go behind the line, so that its value stays readable.
  if (unstable_) {
    g->setPen(linePen(unstableColor(palette), 9));
    g->drawPath(line);
  }
  if (option->state & QStyle::State_Selected) {
    QColor mark = palette.color(QPalette::Highlight);
    mark.setAlphaF(0.55F);
    g->setPen(linePen(mark, 7.5));
    g->drawPath(line);
  }
  g->setPen(valuePen(value_, palette));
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
  const QPalette palette = colorsOf(*this);
  g->setPen(Qt::NoPen);
  const bool selected = option->state & QStyle::State_Selected;
  g->setBrush(selected ? lineColor(option, palette) : valuePen(value_, palette).color());
  g->drawEllipse(QPointF(0, 0), kDotRadius, kDotRadius);
}

} // namespace app
