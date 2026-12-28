// SPDX-License-Identifier: GPL-3.0-or-later
// The timing diagram in the real window.
#include "examples.h"
#include "timing_diagram.h"
#include "ui_window.h"
#include "value_style.h"

#include <QScrollBar>

using namespace test_ui;
using core::Logic;
using core::Tick;

namespace {

constexpr Logic L0 = Logic::Zero, L1 = Logic::One, LX = Logic::X;

struct Scope : Window {
  Simulation &sim = window.simulation();
  TimingView &diagram = window.timing().view();

  Scope() { sim.setRunning(false); } // the tests move time themselves
  void connect(ItemId a, std::uint32_t pinA, ItemId b, std::uint32_t pinB) {
    io::Document doc = window.editor().document();
    const WireEnd from = WireEnd::ofPin(a, pinA), to = WireEnd::ofPin(b, pinB);
    edit::addWire(doc, from, to, edit::route(doc, edit::routeEnd(doc, from), edit::routeEnd(doc, to)));
    window.editor().apply("wire", doc);
  }
  QStringList names() {
    QStringList list;
    for (const auto &signal : diagram.signalList()) list << signal.name;
    return list;
  }
  const SignalLog::Track &track(int row) { return *sim.log().track(diagram.signalList().at(static_cast<std::size_t>(row)).net); }
  void open() {
    trigger("Timing diagram");
    QApplication::processEvents();
  }
  void run(double seconds) { // on the user's clock, in the slices of the timer
    for (int i = 0; i < seconds * 50; ++i) sim.advance(0.02);
  }
};

} // namespace

TEST_CASE("the timing diagram records inputs and outputs", "[timing]") {
  Scope w;
  const ItemId clock = w.drop("clock", {-14, -6}), s = w.drop("switch", {-14, 4});
  const ItemId gate = w.drop("and", {0, 0}), led = w.drop("led", {12, 0});
  CHECK(w.names().isEmpty()); // nothing is connected yet
  w.connect(clock, 0, gate, 0);
  w.connect(s, 0, gate, 1);
  w.connect(gate, 2, led, 0);
  CHECK(w.names() == QStringList{"Clock 1", "Switch 1", "LED 1"});
  w.window.scene().setLabel(led, "Out");
  CHECK(w.names() == QStringList{"Clock 1", "Switch 1", "Out"});

  w.run(2.2); // 2200 units: edges of the clock every 500
  w.sim.toggle(s);
  const Tick toggled = w.sim.time();
  w.run(1);
  const auto &c = w.track(0), &a = w.track(1), &y = w.track(2);
  REQUIRE(c.size() > 6);
  CHECK(c.front().value == LX); // before the first evaluation
  for (std::size_t i = 2; i < c.size(); ++i) {
    CHECK(c[i].time - c[i - 1].time == 500);
    CHECK(c[i].value == invert(c[i - 1].value));
  }
  CHECK(a.back().value == L1);
  CHECK(a.back().time == toggled + 1); // the delay of the switch
  // The LED follows the clock, one gate delay later, once the switch is on.
  CHECK(changeAt(y, toggled)->value == L0);
  const auto edge = changeAt(c, w.sim.time());
  CHECK(changeAt(y, edge->time)->value == invert(edge->value));
  CHECK(changeAt(y, edge->time + 1)->value == edge->value);
  CHECK(changeAt(y, edge->time + 1)->time == edge->time + 1);

  w.trigger("Reset");
  CHECK(w.track(0).size() == 1);
  CHECK(w.track(0).front().time == 0);
}

TEST_CASE("moving a part keeps the record, a new wire starts it again", "[timing]") {
  Scope w;
  const ItemId clock = w.drop("clock", {-10, 0}), led = w.drop("led", {4, 0});
  w.connect(clock, 0, led, 0);
  w.run(2);
  const std::size_t size = w.track(0).size();
  REQUIRE(size > 3);
  w.drag({4, 0}, {6, 3});
  CHECK(w.track(0).size() == size);
  const ItemId second = w.drop("led", {4, 10});
  w.connect(clock, 0, second, 0);
  CHECK(w.track(0).size() == 1);
  CHECK(w.names() == QStringList{"Clock 1", "LED 1", "LED 2"});
}

TEST_CASE("wires can be added to the timing diagram", "[timing]") {
  Scope w;
  const ItemId s = w.drop("switch", {-14, 0}), n = w.drop("not", {0, 0}), m = w.drop("not", {12, 0}), led = w.drop("led", {24, 0});
  w.connect(s, 0, n, 0);
  w.connect(n, 1, m, 0);
  w.connect(m, 1, led, 0);
  const ItemId middle = std::next(w.doc().wires.begin())->first;
  w.window.scene().select({middle});
  w.trigger("Wire in the timing diagram");
  CHECK(w.names() == QStringList{"Switch 1", "LED 1", "Wire 1"});
  w.run(0.1);
  CHECK(w.track(2).back().value == L1);
  // A click on the name selects the wire in the drawing.
  w.window.scene().select({});
  QTest::mouseClick(w.diagram.viewport(), Qt::LeftButton, {}, {10, w.diagram.rowTop(2) + 10});
  CHECK(w.window.scene().selectedIds() == edit::Ids{middle});
  w.trigger("Wire in the timing diagram"); // and away again
  CHECK(w.names().size() == 2);
  w.trigger("Wire in the timing diagram");
  w.trigger("Delete");
  CHECK(w.names().size() == 2);
}

TEST_CASE("the timing diagram on the screen", "[timing]") {
  Scope w;
  if (qEnvironmentVariableIsSet("LIGHT_THEME")) w.window.resize(1300, 850);
  for (const Example &example : examples())
    if (QString(example.name) == "3-bit counter") w.window.openExample(example);
  REQUIRE_FALSE(w.names().isEmpty());
  CHECK_FALSE(w.diagram.isVisible());
  w.open();
  REQUIRE(w.diagram.isVisible());
  w.run(1);
  for (const auto &[id, c] : w.doc().components)
    if (c.type == "button") w.sim.pressButton(id), w.run(0.1), w.sim.releaseButton(id);
  w.run(30);
  CHECK(w.diagram.following());
  QApplication::processEvents();
  w.screenshot("timing");

  // The picture shows the value of the first signal in the middle of a level.
  const auto &track = w.track(0);
  const auto &change = track.at(track.size() - 3);
  const QImage image = w.diagram.viewport()->grab().toImage();
  const double ratio = image.devicePixelRatio();
  const auto colorAt = [&](double time, int y) {
    return image.pixelColor(static_cast<int>(w.diagram.xOf(time) * ratio), static_cast<int>((w.diagram.rowTop(0) + y) * ratio));
  };
  const double middle = static_cast<double>(change.time) + 200;
  const int here = change.value == L1 ? 7 : 24, there = 31 - here;
  CHECK(colorAt(middle, here) != w.diagram.palette().color(QPalette::Base));
  CHECK(colorAt(middle, there) == w.diagram.palette().color(QPalette::Base));

  // Scrolling back stops following; the button goes on.
  w.diagram.horizontalScrollBar()->setValue(0);
  CHECK_FALSE(w.diagram.following());
  const int x = w.diagram.xOf(100);
  w.run(1);
  CHECK(w.diagram.xOf(100) == x);
  w.diagram.followLatest();
  CHECK(w.diagram.following());

  // Zoom from single delays to the whole time, also with far too many changes.
  for (int i = 0; i < 12; ++i) w.diagram.zoomIn();
  QApplication::processEvents();
  w.sim.setClockFrequency(1000);
  w.run(3);
  for (int i = 0; i < 25; ++i) {
    w.diagram.zoomOut();
    w.diagram.viewport()->grab();
    if (i == 15) w.screenshot("timing_dense");
  }
  CHECK(w.diagram.following());

  // Marker and distance.
  QString info;
  QObject::connect(&w.diagram, &TimingView::infoChanged, [&](const QString &text) { info = text; });
  w.trigger("Reset");
  w.sim.setClockFrequency(1);
  w.run(2);
  while (w.diagram.scale() < 0.2) w.diagram.zoomIn();
  w.diagram.horizontalScrollBar()->setValue(0);
  const int y = w.diagram.rowTop(0) + 5;
  QTest::mouseClick(w.diagram.viewport(), Qt::LeftButton, {}, {w.diagram.xOf(500), y});
  QTest::mouseMove(w.diagram.viewport(), {w.diagram.xOf(1000), y});
  CHECK(info.contains("from the marker"));
}
