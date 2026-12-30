// SPDX-License-Identifier: GPL-3.0-or-later
#include "curves.h"

#include "analog/part_type.h"
#include "analog/value_text.h"
#include "symbols.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace app {
namespace {

using Quantity = Probe::Quantity;

constexpr double kSecondsOnScreen = 8; // of the wall clock
constexpr double kMinSpan = 1e-12, kMaxSpan = 1e6;
constexpr int kNameWidth = 190, kAxisWidth = 62, kTagWidth = 20, kGap = 10;
constexpr int kNameHeight = 22;
constexpr double kNothing = 1e-9; // volts or amperes that are only rounding

// Hues for light and dark drawings, in an order in which neighbours differ for
// color-blind people as well.
QColor curveColor(int slot, const QPalette &palette) {
  static constexpr QRgb kLight[] = {0xFF257DE0, 0xFFF47230, 0xFF00B894, 0xFFF2A600, 0xFFEE7FAC, 0xFF008A17, 0xFF6A4CE2, 0xFFEC4647};
  static constexpr QRgb kDark[] = {0xFF338CED, 0xFFE76624, 0xFF00A888, 0xFFD28E05, 0xFFE24D8B, 0xFF0AAC23, 0xFF9887EF, 0xFFEB6263};
  static_assert(std::size(kLight) == CurvesView::kMaxCurves && std::size(kDark) == CurvesView::kMaxCurves);
  return QColor((palette.color(QPalette::Base).lightness() < 128 ? kDark : kLight)[slot]);
}

const char *unitOf(Quantity quantity) { return quantity == Quantity::Voltage ? "V" : "A"; }
QString valueText(double value, const char *unit) { return QString::fromStdString(analog::formatValue(value, unit)); }
QString readingText(double value, const char *unit) { return QString::fromStdString(analog::formatReading(value, unit)); }

// 1, 2 or 5 times a power of ten, at least `least`.
double niceStep(double least) {
  const double power = std::pow(10, std::floor(std::log10(least)));
  for (const double factor : {1.0, 2.0, 5.0})
    if (factor * power >= least * (1 - 1e-9)) return factor * power;
  return 10 * power;
}

} // namespace

CurvesView::CurvesView(const Simulation &simulation, QWidget *parent) : QWidget(parent), simulation_(simulation) {
  setAccessibleName(tr("Curves of voltage and current"));
  setFocusPolicy(Qt::StrongFocus);
  setMouseTracking(true);
  setMinimumHeight(110);
  connect(&simulation_, &Simulation::valuesChanged, this, &CurvesView::refresh);
  connect(&simulation_, &Simulation::runningChanged, this, [this] { update(); }); // the last values, after a pause
}

void CurvesView::setCurves(std::vector<Curve> curves) {
  curves_ = std::move(curves);
  pointed_.reset();
  refresh();
}

// --- Time and values ---

double CurvesView::right() const { return follow_ ? std::max(simulation_.analogTime(), span_) : end_; }
double CurvesView::left() const { return right() - span_; }
double CurvesView::timeAt(double x) const {
  const double from = kNameWidth + kAxisWidth, to = width() - kTagWidth;
  return left() + (x - from) / std::max(1.0, to - from) * span_;
}
double CurvesView::xOf(double time) const {
  const double from = kNameWidth + kAxisWidth, to = width() - kTagWidth;
  return from + (time - left()) / span_ * std::max(1.0, to - from);
}

bool CurvesView::has(Quantity quantity) const {
  return std::any_of(curves_.begin(), curves_.end(), [quantity](const Curve &c) { return c.probe.quantity == quantity; });
}

QRectF CurvesView::plotArea(Quantity quantity) const {
  if (!has(quantity)) return {};
  const int ruler = fontMetrics().height() + 8;
  QRectF area(kNameWidth + kAxisWidth, kGap, std::max(1, width() - kNameWidth - kAxisWidth - kTagWidth), std::max(1, height() - ruler - 2 * kGap));
  if (has(Quantity::Voltage) && has(Quantity::Current)) {
    area.setHeight((area.height() - 2 * kGap) / 2);
    if (quantity == Quantity::Current) area.translate(0, area.height() + 2 * kGap);
  }
  return area;
}

std::pair<double, double> CurvesView::range(Quantity quantity) const {
  double low = 0, high = 0; // 0 is always on the axis
  const CurveLog &log = simulation_.curves();
  const std::size_t first = log.rowAfter(left()), last = log.rowAfter(right());
  for (std::size_t c = 0; c < curves_.size() && c < log.probes().size(); ++c) {
    if (curves_[c].probe.quantity != quantity) continue;
    for (std::size_t row = first > 0 ? first - 1 : 0; row < last; ++row)
      if (const double v = log.value(row, c); !std::isnan(v)) low = std::min(low, v), high = std::max(high, v);
  }
  if (high - low < kNothing) return {0, quantity == Quantity::Voltage ? 1 : 1e-3};
  // To whole steps, so that the axis stands still while the curve moves.
  const double step = niceStep((high - low) / 4);
  return {std::floor(low / step + 1e-6) * step, std::ceil(high / step - 1e-6) * step};
}

std::optional<std::pair<double, double>> CurvesView::valueAt(std::size_t curve, double time) const {
  const CurveLog &log = simulation_.curves();
  if (curve >= log.probes().size() || log.size() == 0 || time < log.time(0) || time > simulation_.analogTime()) return std::nullopt;
  const std::size_t after = log.rowAfter(time), before = after - 1;
  const double a = log.value(before, curve);
  if (std::isnan(a)) return std::nullopt;
  if (log.dense(before) && (after == log.size() || log.dense(after))) {
    // One of the two rows of a span, or between two spans.
    const bool isFirst = after < log.size() && log.value(after, curve) >= a;
    const double b = isFirst ? log.value(after, curve) : log.value(before - 1, curve);
    return std::isnan(b) ? std::nullopt : std::optional(std::minmax({a, b}));
  }
  if (after == log.size() || std::isnan(log.value(after, curve)) || log.dense(after)) return std::pair(a, a);
  const double b = log.value(after, curve), part = (time - log.time(before)) / (log.time(after) - log.time(before));
  const double value = a + (b - a) * part;
  return std::pair(value, value);
}

// --- Moving around ---

void CurvesView::refresh() {
  if (simulation_.analogSpeed() != speed_) fitSpeed();
  const double now = simulation_.analogTime();
  if (marker_ && *marker_ > now) marker_.reset(); // time started again
  if (!follow_ && end_ > std::max(now, span_)) moveTo(end_);
  if (!isVisible()) return;
  // Thirty pictures a second are smooth, and leave time for the mouse and the circuit.
  if (simulation_.running() && painted_.isValid() && painted_.elapsed() < 30) return;
  painted_.start();
  tellInfo();
  update();
}

void CurvesView::fitSpeed() {
  speed_ = simulation_.analogSpeed();
  span_ = kSecondsOnScreen * speed_;
  follow_ = true;
}

void CurvesView::followLatest() {
  follow_ = true;
  refresh();
}

void CurvesView::moveTo(double end) {
  const double latest = std::max(simulation_.analogTime(), span_);
  follow_ = end >= latest;
  end_ = std::clamp(end, span_, latest);
  update();
}

void CurvesView::zoom(double factor, double time) {
  const double part = (right() - time) / span_;
  span_ = std::clamp(span_ * factor, kMinSpan, kMaxSpan);
  moveTo(time + part * span_); // the time under the mouse stays there
  tellInfo();
}

void CurvesView::mousePressEvent(QMouseEvent *event) {
  if (event->button() != Qt::LeftButton) return;
  if (const auto curve = nameAt(event->position())) {
    emit curveClicked(curves_[*curve].probe.item);
    return;
  }
  pressed_ = event->position();
  pressedEnd_ = right();
  dragged_ = false;
}

void CurvesView::mouseMoveEvent(QMouseEvent *event) {
  const QPointF at = event->position();
  if (pressed_) {
    const double distance = at.x() - pressed_->x();
    if (std::abs(distance) > 4) dragged_ = true;
    if (dragged_) moveTo(pressedEnd_ - (timeAt(at.x()) - timeAt(pressed_->x())));
  }
  if (const auto curve = nameAt(at); curve != pointed_) {
    pointed_ = curve;
    update();
  }
  setHover(at.x() >= kNameWidth + kAxisWidth && at.x() <= width() - kTagWidth ? std::optional(at.x()) : std::nullopt);
}

void CurvesView::mouseReleaseEvent(QMouseEvent *event) {
  if (event->button() != Qt::LeftButton || !pressed_) return;
  pressed_.reset();
  if (dragged_ || event->position().x() < kNameWidth + kAxisWidth) return;
  // Like in the timing diagram, a click sets the marker or takes it away.
  const double time = timeAt(event->position().x());
  if (marker_ && std::abs(xOf(*marker_) - event->position().x()) < 4) marker_.reset();
  else if (time >= 0 && time <= simulation_.analogTime()) marker_ = time;
  tellInfo();
  update();
}

void CurvesView::leaveEvent(QEvent *) {
  pointed_.reset();
  setHover(std::nullopt);
}

void CurvesView::wheelEvent(QWheelEvent *event) {
  const int turn = event->angleDelta().y();
  // While time runs on, the newest one stays in view.
  if (turn != 0) zoom(std::pow(2, -turn / 240.0), follow_ && simulation_.running() ? right() : timeAt(event->position().x()));
  event->accept();
}

void CurvesView::keyPressEvent(QKeyEvent *event) {
  switch (event->key()) {
  case Qt::Key_Left: return moveTo(right() - span_ / 10);
  case Qt::Key_Right: return moveTo(right() + span_ / 10);
  case Qt::Key_Home: return moveTo(0);
  case Qt::Key_End: return followLatest();
  case Qt::Key_Plus: return zoomIn();
  case Qt::Key_Minus: return zoomOut();
  default: QWidget::keyPressEvent(event);
  }
}

void CurvesView::setHover(std::optional<double> x) {
  if (x == hover_) return;
  hover_ = x;
  tellInfo();
  update();
}

void CurvesView::tellInfo() {
  if (!hover_ || timeAt(*hover_) < 0) return emit infoChanged(marker_ ? tr("Marker at %1").arg(readingText(*marker_, "s")) : QString());
  const double time = timeAt(*hover_);
  if (!marker_) return emit infoChanged(tr("Time %1").arg(readingText(time, "s")));
  const double distance = std::abs(time - *marker_);
  QString text = tr("Time %1, %2 from the marker").arg(readingText(time, "s"), readingText(distance, "s"));
  if (distance > 0) text += QString(" (%1)").arg(readingText(1 / distance, "Hz")); // of a wave with this period
  emit infoChanged(text);
}

// --- Drawing ---

QRectF CurvesView::nameArea(std::size_t curve) const { return QRectF(4, kGap + static_cast<double>(curve) * kNameHeight, kNameWidth - 8, kNameHeight); }

std::optional<std::size_t> CurvesView::nameAt(QPointF at) const {
  for (std::size_t c = 0; c < curves_.size(); ++c)
    if (nameArea(c).contains(at)) return c;
  return std::nullopt;
}

void CurvesView::drawAxis(QPainter &g, Quantity quantity) const {
  const QRectF area = plotArea(quantity);
  if (area.isEmpty()) return;
  const auto [low, high] = range(quantity);
  const QColor text = palette().color(QPalette::Text);
  QColor faint = text;
  faint.setAlpha(40);
  double step = niceStep((high - low) / 4);
  while (step / (high - low) * area.height() < fontMetrics().height()) step = niceStep(step * 1.5); // room for the numbers
  for (double i = std::ceil(low / step - 1e-6); i * step <= high + step * 1e-6; ++i) {
    const double value = i * step, y = area.bottom() - (value - low) / (high - low) * area.height();
    g.setPen(QPen(i == 0 ? text : faint, 1));
    g.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
    g.setPen(text);
    g.drawText(QRectF(area.left() - kAxisWidth, y - 10, kAxisWidth - 6, 20), Qt::AlignRight | Qt::AlignVCenter, valueText(value, unitOf(quantity)));
  }
  const double timeStep = niceStep(90 / area.width() * span_);
  for (double i = std::ceil(std::max(0.0, left()) / timeStep - 1e-6); i * timeStep <= right() + timeStep * 1e-6; ++i) {
    const double x = xOf(i * timeStep);
    g.setPen(faint);
    g.drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
    if (quantity == Quantity::Voltage && has(Quantity::Current)) continue; // the lower one has the numbers
    g.setPen(text);
    g.drawText(QRectF(x - 45, area.bottom() + 8, 90, fontMetrics().height()), Qt::AlignCenter, valueText(i * timeStep, "s"));
  }
}

void CurvesView::drawCurve(QPainter &g, std::size_t curve) const {
  const CurveLog &log = simulation_.curves();
  if (curve >= log.probes().size() || log.size() == 0) return;
  const Quantity quantity = curves_[curve].probe.quantity;
  const QRectF area = plotArea(quantity);
  const auto [low, high] = range(quantity);
  const auto yOf = [&, bottom = low, height = high - low](double value) { return area.bottom() - (value - bottom) / height * area.height(); };
  const std::size_t after = log.rowAfter(left()), first = after > 0 ? after - 1 : 0, last = std::min(log.size(), log.rowAfter(right()) + 1);

  QColor color = curveColor(curves_[curve].slot, palette());
  if (pointed_ && *pointed_ != curve) color.setAlpha(60);
  g.save();
  g.setClipRect(area.adjusted(0, -2, 0, 2));
  g.setBrush(Qt::NoBrush);
  g.setPen(QPen(color, pointed_ == curve ? 3 : 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  // A curve that goes up and down on every pixel is drawn as single lines: as one
  // path it takes the painter many times as long.
  QPainterPath path;
  QList<QLineF> lines;
  QPointF previous;
  bool drawing = false;
  double travel = 0; // up and down, in pixels
  for (std::size_t row = first; row < last;) {
    // All rows on one pixel together: down to the lowest and up to the highest.
    const double x = xOf(log.time(row)), begin = log.value(row, curve);
    double bottom = begin, top = begin, end = begin;
    bool gap = std::isnan(begin);
    for (++row; row < last && xOf(log.time(row)) - x < 0.7; ++row) {
      end = log.value(row, curve);
      gap = gap || std::isnan(end);
      bottom = std::min(bottom, end), top = std::max(top, end);
    }
    if (gap) {
      drawing = false;
      continue;
    }
    const QPointF at(x, yOf(begin));
    if (drawing) travel += std::abs(at.y() - previous.y());
    drawing ? path.lineTo(at) : path.moveTo(at);
    if (drawing) lines.append({previous, at});
    drawing = true;
    previous = {x, yOf(end)};
    if (bottom == top) continue;
    path.lineTo(x, yOf(bottom));
    path.lineTo(x, yOf(top));
    path.lineTo(previous);
    lines.append({x, yOf(bottom), x, yOf(top)});
    travel += yOf(bottom) - yOf(top);
  }
  if (travel > 4 * area.height() && lines.size() > 200) { // many ups and downs
    g.drawLines(lines);
  } else {
    g.drawPath(path);
  }
  g.restore();
}

void CurvesView::drawTag(QPainter &g, const QRectF &tag, std::size_t curve) const {
  const QColor color = curveColor(curves_[curve].slot, palette());
  g.setPen(Qt::NoPen);
  g.setBrush(color);
  g.drawRoundedRect(tag, 3, 3);
  g.setBrush(Qt::NoBrush);
  g.setPen(color.lightness() > 140 ? Qt::black : Qt::white);
  g.drawText(tag, Qt::AlignCenter, QString::number(curves_[curve].slot + 1));
}

// The number of each curve at its end, so that color is not the only sign.
void CurvesView::drawTags(QPainter &g, Quantity quantity) const {
  constexpr double kHeight = 16;
  const QRectF area = plotArea(quantity);
  const auto [low, high] = range(quantity);
  const double time = std::min(right(), simulation_.analogTime());
  std::vector<std::pair<double, std::size_t>> tags; // top
  for (std::size_t c = 0; c < curves_.size(); ++c)
    if (const auto value = curves_[c].probe.quantity == quantity ? valueAt(c, time) : std::nullopt)
      tags.emplace_back(area.bottom() - (value->second - low) / (high - low) * area.height() - kHeight / 2, c);
  std::sort(tags.begin(), tags.end());
  // Side by side is not possible, so they make room for each other: first
  // downwards, then up again from the lower end.
  const double distance = std::min(kHeight + 1, area.height() / std::max<double>(1, static_cast<double>(tags.size()) - 1));
  double limit = area.top() - kHeight / 2;
  for (auto &[top, curve] : tags) limit = (top = std::max(top, limit)) + distance;
  limit = area.bottom() - kHeight / 2;
  for (auto it = tags.rbegin(); it != tags.rend(); ++it) limit = (it->first = std::min(it->first, limit)) - distance;
  const double x = std::clamp(xOf(time), area.left(), area.right()) + 3;
  for (const auto &[top, curve] : tags) drawTag(g, {x, top, kTagWidth - 5, kHeight}, curve);
}

void CurvesView::drawNames(QPainter &g) const {
  const double time = hover_ && timeAt(*hover_) >= 0 ? timeAt(*hover_) : simulation_.analogTime();
  const QColor text = palette().color(QPalette::Text);
  for (std::size_t c = 0; c < curves_.size(); ++c) {
    const QRectF area = nameArea(c);
    if (area.bottom() > height()) break;
    if (pointed_ == c) g.fillRect(area, palette().color(QPalette::AlternateBase));
    const QRectF tag(area.left() + 2, area.center().y() - 8, 15, 16);
    drawTag(g, tag, c);

    const char *unit = unitOf(curves_[c].probe.quantity);
    QString value = "–";
    if (const auto found = valueAt(c, time))
      value = found->first == found->second ? readingText(found->first, unit) : tr("%1 to %2").arg(valueText(std::round(found->first * 100) / 100, unit), valueText(std::round(found->second * 100) / 100, unit));
    g.setPen(text);
    const double valueWidth = fontMetrics().horizontalAdvance(value) + 4, room = area.width() - 24 - valueWidth;
    g.drawText(area, Qt::AlignRight | Qt::AlignVCenter, value);
    g.drawText(QRectF(area.left() + 22, area.top(), room, area.height()), Qt::AlignLeft | Qt::AlignVCenter,
               fontMetrics().elidedText(curves_[c].name, Qt::ElideRight, static_cast<int>(room)));
  }
}

void CurvesView::paintEvent(QPaintEvent *) {
  QPainter g(this);
  g.fillRect(rect(), palette().color(QPalette::Base));
  if (curves_.empty()) {
    g.setPen(palette().color(QPalette::Text));
    g.drawText(rect().adjusted(20, 0, -20, 0), Qt::AlignCenter | Qt::TextWordWrap,
               tr("Voltmeters and ammeters of your circuit appear here. To add a wire or a part, select it and press Shift+T."));
    return;
  }
  g.setRenderHint(QPainter::Antialiasing);
  for (const Quantity quantity : {Quantity::Voltage, Quantity::Current}) drawAxis(g, quantity);
  for (std::size_t c = 0; c < curves_.size(); ++c)
    if (pointed_ != c) drawCurve(g, c);
  if (pointed_) drawCurve(g, *pointed_); // in front of the others
  for (const Quantity quantity : {Quantity::Voltage, Quantity::Current}) drawTags(g, quantity);
  const double from = kNameWidth + kAxisWidth, to = width() - kTagWidth;
  const auto cursor = [&](double x, const QPen &pen) {
    if (x < from || x > to) return;
    g.setPen(pen);
    g.drawLine(QPointF(x, 0), QPointF(x, height() - fontMetrics().height() - 6));
  };
  if (marker_) cursor(xOf(*marker_), QPen(palette().color(QPalette::Highlight), 2));
  if (hover_) cursor(*hover_, QPen(palette().color(QPalette::Highlight), 1, Qt::DashLine));
  drawNames(g);
}

// --- The choice of curves ---

Curves::Curves(Editor &editor, Simulation &simulation, QWidget *parent)
    : QWidget(parent), editor_(editor), simulation_(simulation), view_(new CurvesView(simulation)), hint_(new QLabel) {
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(4, 2, 4, 2);
  layout->setSpacing(2);
  auto *row = new QHBoxLayout;
  const auto button = [&](const QString &text, const QString &tip, auto slot) {
    auto *b = new QToolButton;
    b->setText(text);
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setAutoRaise(true);
    connect(b, &QToolButton::clicked, view_, slot);
    row->addWidget(b);
  };
  button(tr("Zoom in"), tr("Show less time (wheel up)"), &CurvesView::zoomIn);
  button(tr("Zoom out"), tr("Show more time (wheel down)"), &CurvesView::zoomOut);
  button(tr("Latest"), tr("Go to the newest time and stay there (End)"), &CurvesView::followLatest);
  auto *info = new QLabel;
  row->addSpacing(12);
  row->addWidget(info, 1);
  hint_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // the first to give way
  hint_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  row->addWidget(hint_, 1);
  layout->addLayout(row);
  layout->addWidget(view_, 1);
  connect(view_, &CurvesView::infoChanged, info, &QLabel::setText);
  connect(view_, &CurvesView::curveClicked, this, &Curves::curveClicked);
  connect(&editor_, &Editor::documentChanged, this, &Curves::updateCurves);
  updateCurves();
}

bool Curves::canShow(io::ItemId item) const {
  const io::Document &doc = editor_.document();
  if (const auto it = doc.components.find(item); it != doc.components.end()) {
    const analog::PartType *type = analog::findPartType(it->second.type);
    return type && type->pins == 2;
  }
  const auto net = simulation_.wireNet(item);
  return net && doc.wires.contains(item) && simulation_.isAnalogNet(*net);
}

void Curves::toggle(const std::vector<io::ItemId> &items) {
  const auto shown = [this](io::ItemId id) {
    return std::any_of(view_->curves().begin(), view_->curves().end(), [id](const CurvesView::Curve &c) { return c.probe.item == id; });
  };
  if (std::all_of(items.begin(), items.end(), shown)) {
    std::erase_if(added_, [&](io::ItemId id) { return std::find(items.begin(), items.end(), id) != items.end(); });
  } else {
    for (const io::ItemId id : items)
      if (canShow(id) && !shown(id)) added_.push_back(id);
  }
  updateCurves();
}

void Curves::updateCurves() {
  const io::Document &doc = editor_.document();
  std::vector<std::pair<Probe, QString>> wanted;
  struct Meter {
    const char *type;
    Quantity quantity;
    QString name = {};
  };
  for (const Meter &meter : {Meter{"voltmeter", Quantity::Voltage, tr("Voltmeter %1")}, Meter{"ammeter", Quantity::Current, tr("Ammeter %1")}}) {
    std::vector<std::pair<io::Point, io::ItemId>> found; // from top to bottom, as drawn
    for (const auto &[id, c] : doc.components)
      if (c.type == meter.type) found.push_back({{c.position.y, c.position.x}, id});
    std::sort(found.begin(), found.end());
    int number = 0;
    for (const auto &[place, id] : found) {
      ++number;
      const std::string &label = doc.components.at(id).label;
      wanted.push_back({{id, meter.quantity}, label.empty() ? meter.name.arg(number) : QString::fromStdString(label)});
    }
  }
  std::erase_if(added_, [this](io::ItemId id) { return !canShow(id); });
  std::erase_if(wireNumbers_, [&](const auto &wire) { return std::find(added_.begin(), added_.end(), wire.first) == added_.end(); });
  for (const io::ItemId id : added_) {
    const auto it = doc.components.find(id);
    if (it == doc.components.end()) {
      int number = 1;
      while (std::any_of(wireNumbers_.begin(), wireNumbers_.end(), [&](const auto &wire) { return wire.second == number && wire.first != id; })) ++number;
      number = wireNumbers_.try_emplace(id, number).first->second;
      wanted.push_back({{id, Quantity::Voltage}, tr("Wire %1").arg(number)});
      continue;
    }
    const QString name = it->second.label.empty() ? QCoreApplication::translate("Symbols", findSymbol(it->second.type)->name) : QString::fromStdString(it->second.label);
    for (const auto &[quantity, text] : {std::pair(Quantity::Voltage, tr("%1 voltage")), std::pair(Quantity::Current, tr("%1 current"))})
      if (std::none_of(wanted.begin(), wanted.end(), [&, q = quantity](const auto &w) { return w.first == Probe{id, q}; })) wanted.push_back({{id, quantity}, text.arg(name)});
  }

  const bool tooMany = wanted.size() > CurvesView::kMaxCurves;
  if (tooMany) wanted.resize(CurvesView::kMaxCurves);
  std::erase_if(slots_, [&](const auto &slot) { return std::none_of(wanted.begin(), wanted.end(), [&](const auto &w) { return w.first == slot.first; }); });
  std::vector<CurvesView::Curve> curves;
  std::vector<Probe> probes;
  for (const auto &[probe, name] : wanted) {
    int slot = 0;
    while (std::any_of(slots_.begin(), slots_.end(), [&](const auto &s) { return s.second == slot; })) ++slot;
    slot = slots_.try_emplace(probe, slot).first->second;
    curves.push_back({probe, name, slot});
    probes.push_back(probe);
  }
  simulation_.setProbes(probes);
  view_->setCurves(std::move(curves));
  hint_->setText(tooMany ? tr("Only %1 curves fit. Take some away to see others.").arg(CurvesView::kMaxCurves) : tr("Drag to look back. Click sets a marker. Click a name to find it."));
}

} // namespace app
