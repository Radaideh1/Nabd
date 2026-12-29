// SPDX-License-Identifier: GPL-3.0-or-later
#include "timing_diagram.h"

#include "value_style.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string_view>

namespace app {
namespace {

using core::Logic;
using core::Tick;

constexpr int kRowHeight = 30, kLow = 24, kHigh = 7; // of a row
constexpr int kMaxNameWidth = 180, kValueWidth = 22;
constexpr double kMinScale = 1e-4, kMaxScale = 64;
constexpr int kScrollSteps = 1'000'000; // of the horizontal bar, for very long times

double levelOf(Logic v) { return v == Logic::Zero ? kLow : v == Logic::One ? kHigh : (kLow + kHigh) / 2.0; }

// 1, 2, 5, 10, 20, ... so that the marks are at least `pixels` apart.
Tick rulerStep(double scale, double pixels) {
  Tick step = 1;
  for (int i = 0; static_cast<double>(step) * scale < pixels; ++i) step = i % 3 == 1 ? step / 2 * 5 : step * 2;
  return step;
}

} // namespace

TimingView::TimingView(const Simulation &simulation, QWidget *parent) : QAbstractScrollArea(parent), simulation_(simulation) {
  setAccessibleName(tr("Timing diagram"));
  setFocusPolicy(Qt::StrongFocus);
  setFrameShape(QFrame::NoFrame);
  setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
  viewport()->setMouseTracking(true);
  connect(&simulation_, &Simulation::valuesChanged, this, &TimingView::refresh);
}

void TimingView::setSignals(std::vector<Signal> list) {
  signals_ = std::move(list);
  int widest = 50;
  for (const Signal &signal : signals_) widest = std::max(widest, fontMetrics().horizontalAdvance(signal.name));
  nameWidth_ = std::min(widest, kMaxNameWidth) + kValueWidth + 14;
  refresh();
}

int TimingView::xOf(double time) const { return static_cast<int>(std::lround(nameWidth_ + (time - left_) * scale_)); }
int TimingView::rowTop(std::size_t row) const {
  return fontMetrics().height() + 6 + static_cast<int>(row) * kRowHeight - verticalScrollBar()->value();
}
double TimingView::plotWidth() const { return std::max(20, viewport()->width() - nameWidth_); }
double TimingView::plotCenter() const { return follow_ ? viewport()->width() : nameWidth_ + plotWidth() / 2; }

void TimingView::refresh() {
  // After a reset the time starts again.
  if (marker_ && *marker_ > simulation_.time()) marker_.reset();
  updateScrollBars();
  tellInfo();
  viewport()->update();
}

void TimingView::updateScrollBars() {
  updating_ = true;
  const double now = static_cast<double>(simulation_.time()), page = plotWidth() / scale_;
  const double last = std::max(0.0, now - page);
  left_ = follow_ ? last : std::min(left_, last);
  const double total = std::max(now, page);
  QScrollBar *bar = horizontalScrollBar();
  bar->setRange(0, static_cast<int>(std::ceil(last / total * kScrollSteps)));
  bar->setPageStep(std::max(1, static_cast<int>(page / total * kScrollSteps)));
  bar->setSingleStep(std::max(1, bar->pageStep() / 10));
  bar->setValue(follow_ ? bar->maximum() : static_cast<int>(left_ / total * kScrollSteps));
  const int rows = viewport()->height() - fontMetrics().height() - 6;
  verticalScrollBar()->setRange(0, std::max(0, static_cast<int>(signals_.size()) * kRowHeight - rows));
  verticalScrollBar()->setPageStep(std::max(1, rows));
  verticalScrollBar()->setSingleStep(kRowHeight);
  updating_ = false;
}

void TimingView::scrollContentsBy(int dx, int) {
  if (!updating_ && dx != 0) {
    const QScrollBar *bar = horizontalScrollBar();
    follow_ = bar->value() == bar->maximum();
    left_ = static_cast<double>(bar->value()) / kScrollSteps * std::max(static_cast<double>(simulation_.time()), plotWidth() / scale_);
    if (follow_) updateScrollBars();
  }
  viewport()->update();
}

void TimingView::followLatest() {
  follow_ = true;
  refresh();
}

void TimingView::zoom(double factor, double x) {
  const double at = timeAt(x);
  scale_ = std::clamp(scale_ * factor, kMinScale, kMaxScale);
  left_ = std::max(0.0, at - (x - nameWidth_) / scale_); // the time under the mouse stays there
  follow_ = (follow_ && x >= viewport()->width()) || left_ + plotWidth() / scale_ >= static_cast<double>(simulation_.time());
  refresh();
}

void TimingView::resizeEvent(QResizeEvent *event) {
  QAbstractScrollArea::resizeEvent(event);
  updateScrollBars();
}

// --- Mouse and keyboard ---

void TimingView::mouseMoveEvent(QMouseEvent *event) {
  const double time = timeAt(event->position().x());
  if (event->position().x() < nameWidth_ || time < 0 || time > static_cast<double>(simulation_.time())) setHover(std::nullopt);
  else setHover(static_cast<Tick>(time));
}

void TimingView::mousePressEvent(QMouseEvent *event) {
  if (event->button() != Qt::LeftButton) return;
  if (event->position().x() >= nameWidth_) {
    mouseMoveEvent(event);
    marker_ = hover_ == marker_ ? std::nullopt : hover_;
    tellInfo();
    viewport()->update();
    return;
  }
  for (std::size_t row = 0; row < signals_.size(); ++row)
    if (event->position().y() >= rowTop(row) && event->position().y() < rowTop(row) + kRowHeight) {
      emit signalClicked(signals_[row].item);
      return;
    }
}

void TimingView::wheelEvent(QWheelEvent *event) {
  const int turn = event->angleDelta().y();
  // While time runs on, the newest one stays in view.
  const double x = follow_ && simulation_.running() ? plotCenter() : std::max<double>(event->position().x(), nameWidth_);
  if (turn != 0) zoom(std::pow(2, turn / 240.0), x);
  event->accept();
}

void TimingView::keyPressEvent(QKeyEvent *event) {
  QScrollBar *bar = horizontalScrollBar();
  switch (event->key()) {
  case Qt::Key_Left: return bar->triggerAction(QAbstractSlider::SliderSingleStepSub);
  case Qt::Key_Right: return bar->triggerAction(QAbstractSlider::SliderSingleStepAdd);
  case Qt::Key_Home: return bar->triggerAction(QAbstractSlider::SliderToMinimum);
  case Qt::Key_End: return followLatest();
  case Qt::Key_Plus: return zoomIn();
  case Qt::Key_Minus: return zoomOut();
  default: QAbstractScrollArea::keyPressEvent(event);
  }
}

bool TimingView::viewportEvent(QEvent *event) {
  if (event->type() == QEvent::Leave) setHover(std::nullopt);
  return QAbstractScrollArea::viewportEvent(event);
}

void TimingView::setHover(std::optional<Tick> time) {
  if (time == hover_) return;
  hover_ = time;
  tellInfo();
  viewport()->update();
}

void TimingView::tellInfo() {
  if (!hover_) return emit infoChanged(marker_ ? tr("Marker at %1").arg(*marker_) : QString());
  if (!marker_) return emit infoChanged(tr("Time %1").arg(*hover_));
  const Tick distance = std::max(*hover_, *marker_) - std::min(*hover_, *marker_);
  emit infoChanged(tr("Time %1, %2 from the marker").arg(*hover_).arg(distance));
}

// --- Drawing ---

void TimingView::drawSignal(QPainter &g, const SignalLog::Track &track, int top) const {
  const double end = std::min<double>(viewport()->width(), xOf(static_cast<double>(simulation_.time())));
  const auto place = [&](Tick time) { return nameWidth_ + (static_cast<double>(time) - left_) * scale_; };
  auto it = changeAt(track, static_cast<Tick>(std::max(0.0, left_)));
  if (it == track.end()) it = track.begin();
  double x = std::max<double>(nameWidth_, place(it->time));
  std::optional<Logic> before;
  while (it != track.end() && x < end) {
    const auto next = std::next(it);
    const double to = std::min(end, next == track.end() ? end : place(next->time));
    if (to - x < 1.5 && next != track.end()) {
      // Too many changes for the screen: one gray block for all of them.
      double blockEnd = x;
      while (it != track.end() && blockEnd < end) {
        const auto later = std::next(it);
        const double until = later == track.end() ? end : place(later->time);
        if (until - blockEnd >= 1.5) break;
        blockEnd += 1.5; // skips what lies inside this step
        it = changeAt(track, static_cast<Tick>(std::max(0.0, timeAt(blockEnd))));
      }
      QColor gray = palette().color(QPalette::Text);
      gray.setAlpha(110);
      g.fillRect(QRectF(x, top + kHigh, std::min(end, blockEnd) - x, kLow - kHigh), gray);
      x = std::max(blockEnd, x + 1);
      before.reset();
      continue;
    }
    const Logic value = it->value;
    QPen pen = valuePen(value, palette());
    pen.setCapStyle(Qt::FlatCap);
    if (before && *before != Logic::X && value != Logic::X) {
      g.setPen(QPen(palette().color(QPalette::Text), 1.2));
      g.drawLine(QPointF(x, top + levelOf(*before)), QPointF(x, top + levelOf(value)));
    }
    if (value == Logic::X) {
      const QRectF box(x, top + kHigh, to - x, kLow - kHigh);
      g.fillRect(box, QBrush(pen.color(), Qt::BDiagPattern));
      g.setPen(QPen(pen.color(), 1));
      g.drawRect(box);
    } else {
      if (value == Logic::Z) pen.setCapStyle(Qt::RoundCap); // or its dots would vanish
      g.setPen(pen);
      g.drawLine(QPointF(x, top + levelOf(value)), QPointF(to, top + levelOf(value)));
    }
    before = value;
    x = to;
    it = next;
  }
}

void TimingView::paintEvent(QPaintEvent *) {
  QPainter g(viewport());
  const QColor text = palette().color(QPalette::Text);
  const int width = viewport()->width(), height = viewport()->height(), ruler = fontMetrics().height() + 6;
  g.fillRect(viewport()->rect(), palette().color(QPalette::Base));
  if (signals_.empty()) {
    g.setPen(text);
    g.drawText(viewport()->rect().adjusted(20, 0, -20, 0), Qt::AlignCenter | Qt::TextWordWrap,
               tr("Switches, buttons, clocks and LEDs of your circuit appear here."));
    return;
  }

  g.setClipRect(nameWidth_, 0, width - nameWidth_, height);
  QColor faint = text;
  faint.setAlpha(45);
  const Tick step = rulerStep(scale_, 80);
  for (Tick t = static_cast<Tick>(std::max(0.0, left_)) / step * step;; t += step) {
    const int x = xOf(static_cast<double>(t));
    if (x > width) break;
    g.setPen(faint);
    g.drawLine(x, ruler - 4, x, height);
    g.setPen(text);
    g.drawText(x + 3, fontMetrics().ascent() + 2, QString::number(t));
  }
  g.setClipRect(nameWidth_, ruler, width - nameWidth_, height - ruler);
  g.setRenderHint(QPainter::Antialiasing);
  const auto visible = [&](std::size_t row) { return rowTop(row) + kRowHeight > ruler && rowTop(row) < height; };
  for (std::size_t row = 0; row < signals_.size(); ++row)
    if (const auto *track = simulation_.log().track(signals_[row].net); track && visible(row)) drawSignal(g, *track, rowTop(row));
  g.setRenderHint(QPainter::Antialiasing, false);
  if (marker_) {
    g.setPen(QPen(palette().color(QPalette::Highlight), 2));
    g.drawLine(xOf(static_cast<double>(*marker_)), ruler, xOf(static_cast<double>(*marker_)), height);
  }
  if (hover_) {
    g.setPen(QPen(palette().color(QPalette::Highlight), 1, Qt::DashLine));
    g.drawLine(xOf(static_cast<double>(*hover_)), ruler, xOf(static_cast<double>(*hover_)), height);
  }

  // Names, with the value under the mouse or the latest one.
  g.setClipRect(0, ruler, nameWidth_, height - ruler);
  for (std::size_t row = 0; row < signals_.size(); ++row) {
    if (!visible(row)) continue;
    const int top = rowTop(row);
    g.setPen(text);
    const int room = nameWidth_ - kValueWidth - 12;
    g.drawText(QRect(6, top, room, kRowHeight), Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(signals_[row].name, Qt::ElideRight, room));
    const auto *track = simulation_.log().track(signals_[row].net);
    if (!track) continue;
    const auto change = changeAt(*track, hover_.value_or(simulation_.time()));
    if (change == track->end()) continue;
    g.setPen(valuePen(change->value, palette()).color());
    g.drawText(QRect(nameWidth_ - kValueWidth - 4, top, kValueWidth, kRowHeight), Qt::AlignCenter, valueName(change->value));
  }
  g.setClipping(false);
  g.setPen(faint);
  g.drawLine(nameWidth_ - 1, 0, nameWidth_ - 1, height);
}

// --- The choice of signals ---

TimingDiagram::TimingDiagram(Editor &editor, Simulation &simulation, QWidget *parent)
    : QWidget(parent), editor_(editor), simulation_(simulation), view_(new TimingView(simulation)) {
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
  button(tr("Zoom in"), tr("Show less time (wheel up)"), &TimingView::zoomIn);
  button(tr("Zoom out"), tr("Show more time (wheel down)"), &TimingView::zoomOut);
  button(tr("Latest"), tr("Go to the newest time and stay there (End)"), &TimingView::followLatest);
  auto *info = new QLabel;
  row->addSpacing(12);
  row->addWidget(info, 1);
  auto *hint = new QLabel(tr("Click sets a marker. Click a name to find it in the circuit."));
  hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // the first to give way
  hint->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  row->addWidget(hint, 2);
  layout->addLayout(row);
  layout->addWidget(view_, 1);
  connect(view_, &TimingView::infoChanged, info, &QLabel::setText);
  connect(view_, &TimingView::signalClicked, this, &TimingDiagram::signalClicked);
  connect(&editor_, &Editor::documentChanged, this, &TimingDiagram::updateSignals);
}

void TimingDiagram::toggleWires(const std::vector<io::ItemId> &wires) {
  const auto shown = [this](io::ItemId id) {
    return std::any_of(wires_.begin(), wires_.end(), [id](const auto &wire) { return wire.first == id; });
  };
  if (std::all_of(wires.begin(), wires.end(), shown)) {
    std::erase_if(wires_, [&](const auto &wire) { return std::find(wires.begin(), wires.end(), wire.first) != wires.end(); });
  } else {
    for (const io::ItemId id : wires)
      if (!shown(id)) wires_.emplace_back(id, ++lastWire_);
  }
  updateSignals();
}

void TimingDiagram::updateSignals() {
  const io::Document &doc = editor_.document();
  struct Kind {
    const char *type;
    QString name = {};
  };
  const Kind kinds[] = {{"clock", tr("Clock %1")}, {"switch", tr("Switch %1")}, {"button", tr("Button %1")}, {"pulser", tr("Pulser %1")}, {"led", tr("LED %1")}};
  std::vector<TimingView::Signal> list;
  for (const Kind &kind : kinds) {
    std::vector<std::pair<io::Point, io::ItemId>> found; // from top to bottom, as drawn
    for (const auto &[id, c] : doc.components)
      if (c.type == kind.type) found.push_back({{c.position.y, c.position.x}, id});
    std::sort(found.begin(), found.end());
    int number = 0;
    for (const auto &[place, id] : found) {
      ++number;
      const std::string &label = doc.components.at(id).label;
      if (const auto net = simulation_.pinNet(id, 0)) list.push_back({id, *net, label.empty() ? kind.name.arg(number) : QString::fromStdString(label)});
    }
  }
  std::erase_if(wires_, [&](const auto &wire) { return !doc.wires.contains(wire.first); });
  if (wires_.empty()) lastWire_ = 0;
  for (const auto &[id, number] : wires_)
    if (const auto net = simulation_.wireNet(id); net && simulation_.wireValue(id)) list.push_back({id, *net, tr("Wire %1").arg(number)});

  std::set<std::uint32_t> nets;
  for (const auto &signal : list) nets.insert(signal.net);
  simulation_.record(nets);
  view_->setSignals(std::move(list));
}

} // namespace app
