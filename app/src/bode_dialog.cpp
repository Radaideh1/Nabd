// SPDX-License-Identifier: GPL-3.0-or-later
#include "bode_dialog.h"

#include "analog/value_text.h"
#include "editor.h"
#include "simulation.h"
#include "symbols.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace app {

namespace {

constexpr int kPoints = 161;
constexpr double kQuietest = -200; // dB; below is only rounding

double decibels(std::complex<double> gain) { return std::max(kQuietest, 20 * std::log10(std::abs(gain))); }
double degrees(std::complex<double> gain) { return std::arg(gain) * 180 / std::numbers::pi; }
QString hertzText(double hertz) { return QString::fromStdString(analog::formatValue(hertz, "Hz")); }

} // namespace

// Two panels on one frequency axis: gain above, phase below.
class BodePlot : public QWidget {
public:
  BodePlot(const std::vector<double> &hertz, const std::vector<std::complex<double>> &gains) : hertz_(hertz), gains_(gains) { setMinimumSize(480, 340); }

protected:
  void paintEvent(QPaintEvent *) override {
    QPainter g(this);
    g.setRenderHint(QPainter::Antialiasing);
    g.fillRect(rect(), palette().base());
    if (gains_.empty()) return;

    double low = 1e300, high = -1e300;
    for (const auto &gain : gains_) low = std::min(low, decibels(gain)), high = std::max(high, decibels(gain));
    high = std::ceil((high + 1) / 20) * 20;
    low = std::max(std::floor((low - 1) / 20) * 20, high - 120);
    const double left = 72, right = width() - 12, gap = 26, bottom = height() - 24;
    const double tall = (bottom - 18 - gap) * 0.62;
    const QRectF gainArea(left, 18, right - left, tall), phaseArea(left, 18 + tall + gap, right - left, bottom - 18 - tall - gap);
    const double first = std::log10(hertz_.front()), span = std::log10(hertz_.back()) - first;
    const auto x = [&](double hertz) { return left + (right - left) * (std::log10(hertz) - first) / span; };

    QColor grid = palette().color(QPalette::Text);
    grid.setAlphaF(0.18f);
    const auto text = [&](const QRectF &at, int flags, const QString &what) {
      g.setPen(palette().color(QPalette::Text));
      g.drawText(at, flags, what);
    };
    const auto panel = [&](const QRectF &area, const QString &title, double from, double to, double each, const QString &unit, auto value) {
      const auto y = [&](double v) { return area.bottom() - area.height() * (v - from) / (to - from); };
      for (double v = from; v <= to + 1e-9; v += each) {
        g.setPen(grid);
        g.drawLine(QPointF(left, y(v)), QPointF(right, y(v)));
        text({0, y(v) - 9, left - 6, 18}, Qt::AlignRight | Qt::AlignVCenter, QString::number(v) + unit);
      }
      for (double decade = std::pow(10, std::ceil(first - 1e-9)); decade <= hertz_.back() * 1.0001; decade *= 10) {
        g.setPen(grid);
        g.drawLine(QPointF(x(decade), area.top()), QPointF(x(decade), area.bottom()));
      }
      text({left, area.top() - 17, area.width(), 16}, Qt::AlignLeft, title);
      QPainterPath path;
      for (std::size_t i = 0; i < gains_.size(); ++i) {
        const QPointF point(x(hertz_[i]), y(std::clamp(value(gains_[i]), from, to)));
        // The phase goes around from -180 to 180 degrees, which is no jump of the circuit.
        if (i == 0 || std::abs(value(gains_[i]) - value(gains_[i - 1])) > 270) path.moveTo(point);
        else path.lineTo(point);
      }
      g.setPen(QPen(palette().color(QPalette::Highlight), 2));
      g.setBrush(Qt::NoBrush);
      g.drawPath(path);
    };
    panel(gainArea, BodeDialog::tr("Gain"), low, high, high - low > 60 ? 20 : 10, " dB", decibels);
    panel(phaseArea, BodeDialog::tr("Phase"), -180, 180, 90, "\u00b0", degrees);

    // Names under every decade, or every second one if they would touch.
    const int each = span > 6 ? 2 : 1;
    int n = 0;
    for (double decade = std::pow(10, std::ceil(first - 1e-9)); decade <= hertz_.back() * 1.0001; decade *= 10, ++n)
      if (n % each == 0) text({x(decade) - 40, bottom + 4, 80, 18}, Qt::AlignHCenter, hertzText(decade));
    if (span < 1) { // no two decades to name: the ends say where we are
      const auto full = [](double hertz) { return QString::number(hertz, 'f', hertz < 100 ? 2 : 0) + " Hz"; };
      text({left, bottom + 4, 160, 18}, Qt::AlignLeft, full(hertz_.front()));
      if (n == 0) text({right - 160, bottom + 4, 160, 18}, Qt::AlignRight, full(hertz_.back()));
    }
  }

private:
  const std::vector<double> &hertz_;
  const std::vector<std::complex<double>> &gains_;
};

BodeDialog::BodeDialog(const Editor &editor, const Simulation &simulation, QWidget *parent)
    : QDialog(parent), editor_(editor), simulation_(simulation), source_(new QComboBox), output_(new QComboBox), from_(new QDoubleSpinBox), to_(new QDoubleSpinBox),
      plot_(new BodePlot(hertz_, gains_)), summary_(new QLabel) {
  setWindowTitle(tr("Frequency response"));
  source_->setObjectName("bodeSource");
  output_->setObjectName("bodeOutput");
  for (QDoubleSpinBox *box : {from_, to_}) {
    box->setRange(0.01, 1e9);
    box->setDecimals(2);
    box->setSuffix(" Hz");
    box->setKeyboardTracking(false);
  }
  from_->setValue(1);
  to_->setValue(1e6);
  summary_->setWordWrap(true);
  summary_->setTextInteractionFlags(Qt::TextSelectableByMouse);

  auto *top = new QHBoxLayout;
  for (const auto &[name, widget] : {std::pair<QString, QWidget *>(tr("Input"), source_), {tr("Output, across"), output_}, {tr("From"), from_}, {tr("To"), to_}}) {
    auto *label = new QLabel(name);
    label->setBuddy(widget);
    top->addWidget(label);
    top->addWidget(widget, 1);
  }
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
  auto *layout = new QVBoxLayout(this);
  layout->addLayout(top);
  layout->addWidget(plot_, 1);
  layout->addWidget(summary_);
  layout->addWidget(buttons);
  resize(760, 560);

  connect(source_, &QComboBox::activated, this, &BodeDialog::calculate);
  connect(output_, &QComboBox::activated, this, &BodeDialog::calculate);
  connect(from_, &QDoubleSpinBox::valueChanged, this, &BodeDialog::calculate);
  connect(to_, &QDoubleSpinBox::valueChanged, this, &BodeDialog::calculate);
  auto *timer = new QTimer(this);
  connect(timer, &QTimer::timeout, this, [this] {
    if (isVisible()) refresh();
  });
  timer->start(500);
}

void BodeDialog::refresh() {
  const auto name = [this](io::ItemId item) {
    const auto it = editor_.document().components.find(item);
    if (it == editor_.document().components.end()) return QString();
    if (!it->second.label.empty()) return QString::fromStdString(it->second.label);
    const Symbol *symbol = findSymbol(it->second.type);
    return (symbol ? QCoreApplication::translate("Symbols", symbol->name) : QString::fromStdString(it->second.type)) + " #" + QString::number(it->first);
  };
  bool changed = false;
  const auto fill = [&](QComboBox *box, const std::vector<io::ItemId> &items) {
    QStringList wanted, shown;
    for (const io::ItemId item : items) wanted << name(item);
    for (int i = 0; i < box->count(); ++i) shown << box->itemText(i);
    bool same = wanted == shown;
    for (int i = 0; same && i < box->count(); ++i) same = box->itemData(i).toULongLong() == items[static_cast<std::size_t>(i)];
    if (same) return;
    const auto before = box->currentData();
    box->clear();
    for (std::size_t i = 0; i < items.size(); ++i) box->addItem(wanted[static_cast<int>(i)], QVariant::fromValue<qulonglong>(items[i]));
    // At first the meter that is called "Out", if there is one.
    const int kept = box->findData(before), out = box->findText("Out");
    box->setCurrentIndex(kept >= 0 ? kept : std::max(0, out));
    changed = true;
  };
  fill(source_, simulation_.responseSources());
  fill(output_, simulation_.responseOutputs());
  // A switch, a slider or a value can change the answer.
  std::vector<analog::Part> now = simulation_.analogCircuit();
  if (!changed && now == seen_) return;
  seen_ = std::move(now);
  calculate();
}

void BodeDialog::calculate() {
  const double from = from_->value(), to = std::max(to_->value(), from * 1.001); // narrow, for a crystal
  hertz_.clear();
  for (int i = 0; i < kPoints; ++i) hertz_.push_back(from * std::pow(to / from, static_cast<double>(i) / (kPoints - 1)));
  gains_.clear();
  if (source_->count() > 0 && output_->count() > 0)
    gains_ = simulation_.response(source_->currentData().toULongLong(), output_->currentData().toULongLong(), hertz_);

  QString text;
  if (source_->count() == 0) {
    text = tr("There is no input yet: add a sine source or another voltage source.");
  } else if (output_->count() == 0) {
    text = tr("There is no output yet: add a voltmeter where you want to measure.");
  } else if (gains_.empty()) {
    text = tr("There is no answer for this circuit. Check that it has a ground and that the output is wired to it.");
  } else {
    std::size_t best = 0;
    for (std::size_t i = 1; i < gains_.size(); ++i)
      if (decibels(gains_[i]) > decibels(gains_[best])) best = i;
    const double most = std::round(decibels(gains_[best]) * 10) / 10 + 0.0; // no "-0.0"
    text = tr("Highest gain: %1 dB at %2.").arg(most, 0, 'f', 1).arg(hertzText(hertz_[best]));
    // Where the gain crosses 3 dB below its highest, between two points.
    const double edge = most - 20 * std::log10(std::numbers::sqrt2);
    QStringList corners;
    for (std::size_t i = 1; i < gains_.size() && most > kQuietest; ++i) {
      const double a = decibels(gains_[i - 1]), b = decibels(gains_[i]);
      if ((a >= edge) != (b >= edge)) corners << hertzText(hertz_[i - 1] * std::pow(hertz_[i] / hertz_[i - 1], (edge - a) / (b - a)));
    }
    if (!corners.isEmpty()) text += " " + tr("3 dB below that at: %1.").arg(corners.join(", "));
    text += "\n" + tr("For a small signal around the operating point; all other sources stand still.");
  }
  summary_->setText(text);
  plot_->update();
}

} // namespace app
