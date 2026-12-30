// SPDX-License-Identifier: GPL-3.0-or-later
// Analog circuits over time in the real window, and their curves.
#include "analog/part_type.h"
#include "curves.h"
#include "examples.h"
#include "items.h"
#include "ui_window.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <QComboBox>
#include <QDockWidget>
#include <QLabel>

#include <cmath>
#include <limits>
#include <numbers>

using namespace test_ui;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using Quantity = Probe::Quantity;

namespace {

struct Scope : Window {
  Simulation &sim = window.simulation();
  CurvesView &curves = window.curves().view();

  Scope() { sim.setRunning(false); } // the tests move time themselves
  void open(const char *name) {
    for (const Example &example : examples())
      if (std::string(example.name) == name) {
        window.openExample(example);
        QApplication::processEvents();
        return;
      }
    FAIL("no example " << name);
  }
  ItemId typed(const std::string &type) {
    for (const auto &[id, c] : doc().components)
      if (c.type == type) return id;
    throw std::runtime_error("no " + type);
  }
  ItemId named(const std::string &label) {
    for (const auto &[id, c] : doc().components)
      if (c.label == label) return id;
    throw std::runtime_error("no " + label);
  }
  void frames(double seconds) { // on the wall, as the window does it: a busy computer gets less far
    for (int left = static_cast<int>(std::lround(seconds * 50)); left > 0; --left) sim.advance(0.02);
  }
  void run(double seconds) { // the same, and then what is missing
    const double end = sim.analogTime() + seconds * sim.analogSpeed();
    frames(seconds);
    for (double before = -1; sim.analogTime() > before && end - sim.analogTime() > 1e-9 * end;) {
      before = sim.analogTime();
      sim.advance(std::min(0.02, (end - before) / sim.analogSpeed()));
    }
  }
  QStringList names() {
    QStringList list;
    for (const auto &curve : curves.curves()) list << curve.name;
    return list;
  }
  double highest(const std::string &label, double from) {
    const std::size_t c = index(label);
    double high = 0;
    for (std::size_t row = sim.curves().rowAfter(from); row < sim.curves().size(); ++row) high = std::max(high, sim.curves().value(row, c));
    return high;
  }
  double lowest(const std::string &label, double from) {
    const std::size_t c = index(label);
    double low = 1e9;
    for (std::size_t row = sim.curves().rowAfter(from); row < sim.curves().size(); ++row) low = std::min(low, sim.curves().value(row, c));
    return low;
  }
  // Runs for this much time of the circuit and shows its last part of `span`.
  double after(double seconds, double span) {
    sim.setAnalogSpeed(seconds / 3);
    run(3);
    return sim.analogTime() - span;
  }
  std::size_t index(const std::string &label) {
    const ItemId id = named(label);
    for (std::size_t c = 0; c < curves.curves().size(); ++c)
      if (curves.curves()[c].probe.item == id) return c;
    throw std::runtime_error("no curve of " + label);
  }
  bool shown() { return window.curves().isVisible(); }
};

} // namespace

TEST_CASE("the record keeps the lowest and highest of dense places", "[curves]") {
  CurveLog log;
  const Probe a{1, Quantity::Voltage}, b{2, Quantity::Current};
  log.setProbes({a});
  log.setSpan(1);
  for (int i = 0; i < 10; ++i) log.add(i * 0.01, {std::sin(i)}); // ten in one span
  log.add(1.5, {7});
  REQUIRE(log.size() == 3);
  CHECK(log.dense(0));
  CHECK(log.value(0, 0) == std::sin(5));
  CHECK(log.value(1, 0) == std::sin(8));
  CHECK(log.time(1) == 0.09);
  CHECK_FALSE(log.dense(2));
  log.setProbes({b, a}); // the old curve stays, the new one starts with a gap
  CHECK(std::isnan(log.value(2, 0)));
  CHECK(log.value(2, 1) == 7);
  CHECK(log.rowAfter(0.05) == 1);
  log.setSpan(0);
  for (int i = 0; i < 450'000; ++i) log.add(2 + i, {0, 1});
  CHECK(log.size() <= 200'000);
  CHECK(log.size() >= 90'000);
  CHECK(log.time(log.size() - 1) == 2 + 449'999);
  log.clear();
  CHECK(log.size() == 0);
}

TEST_CASE("charging a capacitor in the window", "[curves]") {
  Scope w;
  w.open("Charging a capacitor");
  CHECK(w.shown());
  CHECK(w.names() == QStringList{"Voltage", "Current"});
  CHECK(w.sim.analogSpeed() == 1);
  const ItemId meter = w.named("Voltage");
  CHECK(w.sim.reading(meter) == "0.000 V");
  w.run(1);
  CHECK(w.sim.reading(meter) == "0.000 V"); // the switch is open
  w.click(w.doc().components.at(w.named("Charge")).position);
  const double start = w.sim.analogTime();
  w.run(1);
  const double t = w.sim.analogTime() - start;
  CHECK_THAT(t, WithinAbs(1, 0.03));
  const auto value = w.curves.valueAt(0, w.sim.analogTime());
  REQUIRE(value);
  CHECK_THAT(value->first, WithinAbs(9 * (1 - std::exp(-t)), 0.001));
  w.run(4);
  w.sim.toggle(w.named("Charge"));
  w.sim.toggle(w.named("Discharge"));
  w.run(2);
  w.screenshot("curves_charging");
  // Only a line is drawn: nothing between the curve and the axis.
  const QRectF plot = w.curves.plotArea(Quantity::Voltage);
  const QImage image = w.curves.grab().toImage();
  const double ratio = image.devicePixelRatio();
  int painted = 0;
  for (int y = static_cast<int>(plot.top()); y < plot.bottom(); ++y)
    painted += image.pixelColor(static_cast<int>((plot.left() + plot.width() * 0.55) * ratio), static_cast<int>(y * ratio)) != w.curves.palette().color(QPalette::Base);
  CHECK(painted >= 2);
  CHECK(painted < 12);
  CHECK(w.curves.valueAt(1, w.sim.analogTime())->first < 0); // the current flows back
  // A jump of the current is a vertical line: two values at one time.
  CHECK_THAT(w.curves.range(Quantity::Current).second, WithinRel(0.01, 1e-9));
  CHECK_THAT(w.curves.range(Quantity::Current).first, WithinRel(-0.01, 1e-9));

  w.trigger("Reset");
  CHECK(w.sim.analogTime() == 0);
  CHECK(w.sim.reading(meter) == "0.000 V");
  CHECK(w.sim.curves().size() == 1);
  w.trigger("Step");
  CHECK(w.sim.analogTime() > 0);
  CHECK(w.sim.analogTime() <= 0.021);
}

TEST_CASE("the examples with waves show what they say", "[curves]") {
  Scope w;
  w.open("Low-pass filter");
  CHECK(w.sim.analogSpeed() == 1e-3); // one period of 1 kHz in a second
  w.run(8);
  const double gain = 1 / std::hypot(1, 2 * std::numbers::pi * 0.1);
  CHECK_THAT(w.highest("In", 3e-3), WithinRel(5.0, 1e-3));
  CHECK_THAT(w.highest("Out", 3e-3), WithinRel(5 * gain, 2e-3));
  w.screenshot("curves_low_pass");

  w.open("Resonance");
  w.run(8);
  CHECK_THAT(w.highest("At R", w.sim.analogTime() - 2e-3), WithinRel(5.0, 0.01));
  w.screenshot("curves_resonance");

  w.open("Ringing");
  w.run(4);
  CHECK(w.highest("At C", 0) > 8); // far beyond the 5 V of the source
  w.screenshot("curves_ringing");

  w.open("Current in a coil");
  w.run(4);
  CHECK_THAT(w.highest("Current", 0), WithinRel(0.05 * (1 - std::exp(-5.0)), 0.01));
  w.screenshot("curves_coil");

  // A circuit without time does not need the curves.
  w.open("Voltage divider");
  CHECK_FALSE(w.shown());
}

TEST_CASE("curves of wires and parts can be added", "[curves]") {
  Scope w;
  w.open("Low-pass filter");
  const ItemId r = w.named("R");
  w.window.scene().select({r});
  w.trigger("Show in the curves");
  CHECK(w.names() == QStringList{"In", "Out", "R voltage", "R current"});
  const auto colors = [&] {
    std::vector<int> list;
    for (const auto &curve : w.curves.curves()) list.push_back(curve.slot);
    return list;
  };
  CHECK(colors() == std::vector<int>{0, 1, 2, 3});
  w.run(2);
  const double now = w.sim.analogTime();
  const auto at = [&](std::size_t c) { return w.curves.valueAt(c, now)->first; };
  CHECK_THAT(at(2), WithinAbs(at(0) - at(1), 1e-9));
  CHECK_THAT(at(3), WithinAbs(at(2) / 1000, 1e-9));

  // Curves keep their color when others go.
  const ItemId wire = w.doc().wires.begin()->first;
  w.window.scene().select({wire});
  w.trigger("Show in the curves");
  CHECK(w.names().back() == "Wire 1");
  w.window.scene().select({r});
  w.trigger("Show in the curves"); // and away again
  CHECK(w.names() == QStringList{"In", "Out", "Wire 1"});
  CHECK(colors() == std::vector<int>{0, 1, 4});
  w.window.scene().select({w.named("C")});
  w.trigger("Show in the curves");
  w.window.scene().select({w.typed("sine")});
  w.trigger("Show in the curves");
  w.window.scene().select({r});
  w.trigger("Show in the curves");
  CHECK(w.names().size() == CurvesView::kMaxCurves);
  bool told = false;
  for (const QLabel *label : w.window.curves().findChildren<QLabel *>()) told = told || label->text().contains("Only 8 curves fit");
  CHECK(told);
  w.run(4);
  w.screenshot("curves_many");
  w.trigger("Dark");
  w.screenshot("curves_many_dark");
  w.trigger("Same as the system");
  w.window.scene().select({r});
  w.trigger("Delete");
  CHECK_FALSE(w.names().contains("R voltage"));
  w.run(0.1);
}

TEST_CASE("looking around in the curves", "[curves]") {
  Scope w;
  w.open("Low-pass filter");
  w.run(12);
  CHECK(w.curves.following());
  CHECK_THAT(w.curves.span(), WithinRel(8e-3, 1e-9));
  const QRectF area = w.curves.plotArea(Quantity::Voltage);
  CHECK_THAT(w.curves.timeAt(area.right()), WithinRel(w.sim.analogTime(), 1e-9));
  const QPoint middle = area.center().toPoint();
  const auto told = [&](const QString &text) {
    for (const QLabel *label : w.window.curves().findChildren<QLabel *>())
      if (label->text().contains(text)) return true;
    return false;
  };
  QTest::mouseMove(&w.curves, middle);
  CHECK(told("Time 8."));
  QTest::mouseClick(&w.curves, Qt::LeftButton, {}, middle);
  // One period to the left of the marker.
  const double period = w.curves.xOf(1e-3) - w.curves.xOf(0);
  QTest::mouseMove(&w.curves, middle - QPoint(static_cast<int>(std::lround(period)), 0));
  CHECK(told("from the marker"));
  CHECK((told("(1.0") || told("(99")));
  w.screenshot("curves_marker");

  // Dragging looks back, End goes to the newest time again.
  QTest::mousePress(&w.curves, Qt::LeftButton, {}, middle);
  QMouseEvent move(QEvent::MouseMove, middle + QPoint(100, 0), w.curves.mapToGlobal(middle + QPoint(100, 0)), Qt::NoButton, Qt::LeftButton, {});
  QApplication::sendEvent(&w.curves, &move);
  QTest::mouseRelease(&w.curves, Qt::LeftButton, {}, middle + QPoint(100, 0));
  CHECK_FALSE(w.curves.following());
  const double end = w.curves.timeAt(area.right());
  w.run(1);
  CHECK_THAT(w.curves.timeAt(area.right()), WithinRel(end, 1e-9)); // stays
  QTest::keyClick(&w.curves, Qt::Key_End);
  CHECK(w.curves.following());
  const double span = w.curves.span();
  QTest::keyClick(&w.curves, Qt::Key_Plus);
  CHECK_THAT(w.curves.span(), WithinRel(span / 2, 1e-9));
  CHECK(w.curves.following());

  // A click on a name selects the part.
  QTest::mouseClick(&w.curves, Qt::LeftButton, {}, {40, 20});
  CHECK(w.window.scene().selectedIds() == edit::Ids{w.named("In")});
}

TEST_CASE("the analog speed can be chosen", "[curves]") {
  Scope w;
  QComboBox *pace = nullptr;
  for (QComboBox *box : w.window.findChildren<QComboBox *>())
    if (box->accessibleName() == "Analog time in one second") pace = box;
  REQUIRE(pace);
  CHECK(pace->itemText(0) == "Automatic: 1 s");
  w.open("Low-pass filter");
  CHECK(pace->itemText(0) == "Automatic: 1 ms");
  const auto choose = [&](int index) {
    pace->setCurrentIndex(index);
    emit pace->activated(index);
  };
  choose(3);
  CHECK(w.sim.analogSpeed() == 0.01);
  CHECK(pace->itemText(0) == "Automatic");
  double before = w.sim.analogTime();
  w.run(1);
  CHECK_THAT(w.sim.analogTime() - before, WithinRel(0.01, 0.02));
  CHECK_THAT(w.curves.span(), WithinRel(0.08, 1e-9));
  // Far too fast: slower instead of blocking, and only the outline is kept.
  choose(1);
  QElapsedTimer clock;
  clock.start();
  w.frames(1);
  CHECK(clock.elapsed() < 5000);
  CHECK(w.sim.analogTime() > 0.05);
  w.screenshot("curves_dense");
  const auto value = w.curves.valueAt(0, w.sim.analogTime() * 0.9);
  REQUIRE(value);
  CHECK_THAT(value->first, WithinAbs(-5, 0.1));
  CHECK_THAT(value->second, WithinAbs(5, 0.1));
  choose(0);
  CHECK(w.sim.analogSpeed() == 1e-3);

  // 50 Hz beside 1 kHz: the slow one can be seen.
  w.window.scene().setValues(w.typed("sine"), {5, 50, 0});
  CHECK(w.sim.analogSpeed() == 0.02);
  CHECK(pace->itemText(0) == "Automatic: 20 ms");
}

TEST_CASE("a part with a curve of its voltage shows which side is +", "[curves]") {
  Scope w;
  w.open("Bridge rectifier");
  const auto marked = [&](ItemId id) {
    for (const QGraphicsItem *item : w.window.scene().items())
      if (const auto *part = dynamic_cast<const ComponentItem *>(item); part && part->id() == id) return part->values().plusMarked;
    throw std::runtime_error("not drawn");
  };
  const ItemId load = w.named("Load");
  CHECK_FALSE(marked(load));
  w.window.scene().select({load});
  w.trigger("Show in the curves");
  QApplication::processEvents();
  CHECK(marked(load));
  CHECK_FALSE(marked(w.named("Out"))); // a meter has its own sign
  w.run(0.2);
  w.screenshot("curves_plus");
  w.trigger("Show in the curves");
  QApplication::processEvents();
  CHECK_FALSE(marked(load));
}

// What a student calculates by hand, with 0.7 V across a diode or a base.
TEST_CASE("the examples of electronics give what the calculation gives", "[curves]") {
  Scope w;
  w.open("Diode clipper");
  double from = w.after(3e-3, 1e-3);
  CHECK_THAT(w.highest("Out", from), WithinAbs(0.68, 0.05));
  CHECK_THAT(w.lowest("Out", from), WithinAbs(-5, 0.05));

  w.open("Clipper with two levels");
  from = w.after(3e-3, 1e-3);
  CHECK_THAT(w.highest("Out", from), WithinAbs(3 + 0.68, 0.06));
  CHECK_THAT(w.lowest("Out", from), WithinAbs(-2 - 0.68, 0.06));

  w.open("Diode clamper");
  from = w.after(30e-3, 2e-3);
  CHECK_THAT(w.lowest("Out", from), WithinAbs(-0.65, 0.1));
  CHECK_THAT(w.highest("Out", from) - w.lowest("Out", from), WithinAbs(10, 0.15));

  w.open("Voltage doubler");
  from = w.after(60e-3, 1e-3);
  CHECK_THAT(w.lowest("Out", from), WithinAbs(2 * 5 - 2 * 0.65, 0.3));

  w.open("Emitter follower");
  from = w.after(3e-3, 1e-3);
  CHECK_THAT(w.highest("Out", from), WithinAbs(7 - 0.7, 0.1));
  CHECK_THAT(w.lowest("Out", from), WithinAbs(5 - 0.7, 0.1));

  w.open("Current mirror");
  w.after(1e-3, 0);
  const double reference = (12 - 0.65) / 11'000; // the ammeters show it in mA
  const auto milliamps = [&](const char *meter) { return std::stod(w.sim.reading(w.named(meter))); };
  CHECK_THAT(milliamps("Reference"), WithinRel(reference * 1000, 0.02));
  CHECK_THAT(milliamps("Copy"), WithinRel(reference * 1000, 0.05));

  w.open("Inverting amplifier");
  from = w.after(3e-3, 1e-3);
  CHECK_THAT(w.highest("Out", from), WithinRel(5.0, 0.01));
  CHECK_THAT(w.lowest("Out", from), WithinRel(-5.0, 0.01));
  CHECK_THAT(w.curves.valueAt(w.index("Out"), from + 0.25e-3)->first, WithinAbs(-10 * w.curves.valueAt(w.index("In"), from + 0.25e-3)->first, 0.1));

  w.open("Non-inverting amplifier");
  from = w.after(3e-3, 1e-3);
  CHECK_THAT(w.highest("Out", from), WithinRel(5.5, 0.01));
  CHECK_THAT(w.curves.valueAt(w.index("Out"), from + 0.25e-3)->first, WithinAbs(11 * w.curves.valueAt(w.index("In"), from + 0.25e-3)->first, 0.1));

  w.open("Summing amplifier");
  from = w.after(1e-3, 0.5e-3);
  CHECK_THAT(w.lowest("Out", from), WithinRel(-3.0, 0.01));

  w.open("Integrator");
  from = w.after(60e-3, 2e-3);
  // 1 V into 10 kOhm and 100 nF: 1000 V in a second, for half a millisecond.
  CHECK_THAT(w.highest("Out", from) - w.lowest("Out", from), WithinRel(0.5, 0.05));

  w.open("Schmitt trigger");
  from = w.after(30e-3, 20e-3);
  double rises = 0;
  for (std::size_t row = w.sim.curves().rowAfter(from) + 1; row < w.sim.curves().size(); ++row)
    if (w.sim.curves().value(row - 1, w.index("Out")) < 0 && w.sim.curves().value(row, w.index("Out")) > 0) rises = w.sim.curves().value(row, w.index("In"));
  CHECK_THAT(rises, WithinAbs(-12 * 2200.0 / 12200, 0.15)); // Out goes up when In falls below
}
