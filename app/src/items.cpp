// SPDX-License-Identifier: GPL-3.0-or-later
#include "items.h"

#include "analog/part_type.h"
#include "analog/value_text.h"
#include "io/boards.h"
#include "io/wireless.h"
#include "symbols.h"
#include "value_style.h"

#include <QCoreApplication>
#include <QFontMetricsF>
#include <QGraphicsScene>
#include <QPainter>
#include <QPalette>
#include <QStyleOptionGraphicsItem>

#include <algorithm>
#include <cmath>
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

// The name and, for analog parts, the values: "R1  10 kΩ".
QString caption(const io::Component &c) {
  QStringList values;
  if (const analog::PartType *part = analog::findPartType(c.type))
    for (std::size_t i = 0; i < part->parameters.size() && i < c.values.size(); ++i)
      if (part->parameters[i].important || c.values[i] != part->parameters[i].standard) values << QString::fromStdString(analog::formatValue(c.values[i], part->parameters[i].unit));
  const QString name = QString::fromStdString(c.label);
  QString value = values.join(", ");
  if (io::findBoard(c.type))
    value = !c.values.empty() && c.values[0] < 0.5 ? QCoreApplication::translate("Symbols", "no USB") : QString();
  if (io::findNetworkPart(c.type)) // it shows its values itself
    value = c.type == "router" && !c.values.empty() && c.values[0] < 0.5 ? QCoreApplication::translate("Symbols", "no Internet") : QString();
  if ((c.type == "ds1307" || c.type == "ds3231") && !values.isEmpty() && c.values.size() == 5) { // the date at which it begins
    const auto part = [&c](std::size_t i) { return static_cast<int>(c.values[i]); };
    value = QString::asprintf("%04d-%02d-%02d %02d:%02d", part(0), part(1), part(2), part(3), part(4));
  }
  return name.isEmpty() || value.isEmpty() ? name + value : name + "  " + value;
}

// Beside the body, on the first side without pins, so that no wire runs
// through the text.
QRectF labelPlace(const io::Component &c, const Symbol &symbol) {
  const QString name = caption(c);
  if (name.isEmpty()) return {};
  const QTransform turn = QTransform().rotate(90 * c.rotation);
  const QRectF body = turn.mapRect(symbol.body(c.params));
  const QRectF area(body.topLeft() * kGrid, body.size() * kGrid);
  const QSizeF size = QFontMetricsF(labelFont()).size(Qt::TextSingleLine, name) + QSizeF(2, 0);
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

// Steps of brightness that the eye can tell apart.
int lookOf(double load, const std::string &type) {
  const Symbol *symbol = findSymbol(type);
  return symbol && symbol->showsLoad ? static_cast<int>(std::lround(200 * std::pow(std::clamp(load, 0.0, 1.0), 0.4))) : 0;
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
  updateToolTip();
  update();
}

void ComponentItem::updateToolTip() {
  const QString name = QCoreApplication::translate("Symbols", findSymbol(component_.type)->name), own = caption(component_);
  QString text = own.isEmpty() ? name : QString("%1 (%2)").arg(own.toHtmlEscaped(), name);
  if (!values_.details.isEmpty()) text += "<br>" + values_.details;
  setToolTip(text);
}

// Drawing takes far longer than calculating a small circuit. So a part is only drawn
// again if it looks different, and not because its voltage has another last digit.
void ComponentItem::setValues(ComponentValues values) {
  const double load = values.load;
  const int look = lookOf(load, component_.type);
  const bool otherDetails = values.details != values_.details;
  if (otherDetails) values_.details = values.details;
  values.load = values_.load;
  const bool same = look == drawnLoad_ && values == values_;
  values_ = std::move(values);
  values_.load = load;
  drawnLoad_ = look;
  if (otherDetails) updateToolTip();
  if (!same) update();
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
  if (values_.faulty) { // behind the symbol, like the mark of unstable wires
    const QRectF body = symbol->body(component_.params).adjusted(-0.4, -0.4, 0.4, 0.4);
    g->setPen(linePen(unstableColor(palette), 4));
    g->setBrush(unstableColor(palette));
    g->drawRect(QRectF(body.topLeft() * kGrid, body.size() * kGrid));
    g->setBrush(Qt::NoBrush);
  }
  if (!labelArea_.isEmpty()) {
    g->save();
    g->rotate(-90 * component_.rotation); // the text stays upright
    g->setFont(labelFont());
    g->setPen(colors.line);
    g->drawText(labelArea_, Qt::AlignCenter | Qt::TextSingleLine, caption(component_));
    g->restore();
  }
  g->scale(kGrid, kGrid);
  g->setPen(linePen(colors.line, kLineWidth));
  g->save();
  const std::vector<core::Logic> &levels = values_.pins;
  SymbolState state{component_.rotation, values_.position, values_.color ? QColor(*values_.color) : litColor(), levels, values_.numbers, values_.reading, values_.load, component_.values, values_.chosen, values_.moved, values_.turn, values_.currents, values_.light, values_.picture ? &*values_.picture : nullptr, &component_.texts, values_.widget ? &*values_.widget : nullptr, values_.now};
  if (!state.value && !levels.empty()) state.value = levels[0];
  symbol->draw(*g, component_.params, colors, state);
  g->restore();

  const bool selected = option->state & QStyle::State_Selected;
  g->setBrush(colors.fill);
  const auto pins = symbol->pins(component_.params);
  if (values_.plusMarked && !pins.empty()) { // beside pin 0; a cross looks the same however the part is turned
    const QPointF pin(pins[0].position.x, pins[0].position.y);
    const QPointF out = pin / std::hypot(pin.x(), pin.y());
    const QPointF at = pin * 0.8 + QPointF(-out.y(), out.x()) * 0.9;
    g->setPen(linePen(colors.line, 0.14));
    g->drawLine(at - QPointF(0.35, 0), at + QPointF(0.35, 0));
    g->drawLine(at - QPointF(0, 0.35), at + QPointF(0, 0.35));
  }

  // An open ring marks a pin that is not connected yet.
  for (std::size_t i = 0; i < pins.size(); ++i)
    if (i >= wired_.size() || !wired_[i]) {
      const std::optional<core::Logic> value = i < levels.size() ? std::optional(levels[i]) : std::nullopt;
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

void WireItem::setValue(std::optional<core::Logic> value, bool unstable, std::optional<double> voltage) {
  if (value == value_ && unstable == unstable_ && voltage == voltage_) return;
  if (value != value_ || voltage != voltage_)
    setToolTip(value && voltage ? QString("%1, %2").arg(valueDescription(*value), QString::fromStdString(analog::formatReading(*voltage, "V"))) : value ? valueDescription(*value) : voltage ? QString::fromStdString(analog::formatReading(*voltage, "V")) : QString());
  const bool same = value == value_ && unstable == unstable_; // the voltage is only in the tool tip
  voltage_ = voltage;
  value_ = value;
  unstable_ = unstable;
  if (!same) update();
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
