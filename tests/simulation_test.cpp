// SPDX-License-Identifier: GPL-3.0-or-later
// The drawn circuit at work, in the real window.
#include "items.h"
#include "ui_window.h"

#include <QComboBox>
#include <QElapsedTimer>
#include <QLabel>

using namespace test_ui;
using core::Logic;

namespace {

constexpr Logic L0 = Logic::Zero, L1 = Logic::One, LX = Logic::X;

struct Bench : Window {
  Simulation &sim = window.simulation();

  Logic led(ItemId id) { return sim.pinValue(id, 0).value(); }
  // Waits for the real timer, as a user would.
  bool becomes(ItemId id, Logic value) {
    return QTest::qWaitFor([&] { return led(id) == value; }, 3000);
  }
  bool warningVisible() {
    for (const QLabel *label : window.findChildren<QLabel *>())
      if (label->text().contains("does not settle")) return label->isVisible();
    return false;
  }
  void connect(ItemId a, std::uint32_t pinA, ItemId b, std::uint32_t pinB) {
    io::Document doc = window.editor().document();
    const WireEnd from = WireEnd::ofPin(a, pinA), to = WireEnd::ofPin(b, pinB);
    edit::addWire(doc, from, to, edit::route(doc, edit::routeEnd(doc, from), edit::routeEnd(doc, to)));
    window.editor().apply("wire", doc);
  }
};

} // namespace

TEST_CASE("the half adder works live", "[simulation]") {
  Bench w;
  const auto h = w.drawHalfAdder();
  w.view.clearFocus();
  bool a = false, b = false;
  const Point atA = w.doc().components.at(h.a).position, atB = w.doc().components.at(h.b).position;
  const int edits = w.window.editor().undoStack().count();
  for (int i = 0; i < 8; ++i) { // every change of one switch, both ways
    CAPTURE(a, b);
    CHECK(w.becomes(h.sum, a != b ? L1 : L0));
    CHECK(w.becomes(h.carry, a && b ? L1 : L0));
    if (i == 1) w.screenshot("live_a");
    if (i % 2 == 0) {
      w.click(atA);
      a = !a;
    } else {
      w.click(atB);
      b = !b;
    }
  }
  CHECK(w.window.editor().undoStack().count() == edits); // using is not editing

  // Moving a gate does not disturb the simulation.
  const core::Tick before = w.sim.time();
  w.drag({0, 5}, {1, 8});
  CHECK(w.doc().components.at(h.andGate).position == Point{1, 8});
  CHECK(w.sim.time() >= before);

  // Dragging a switch moves it without changing it.
  w.drag(atA, atA + Point{-1, -1});
  CHECK(w.sim.inputPosition(h.a) == (a ? L1 : L0));
  CHECK(w.doc().components.at(h.a).position == atA + Point{-1, -1});
}

TEST_CASE("pause, step and reset", "[simulation]") {
  Bench w;
  const ItemId s = w.drop("switch", {-10, 0}), n = w.drop("not", {0, 0}), led = w.drop("led", {10, 0});
  w.connect(s, 0, n, 0);
  w.connect(n, 1, led, 0);
  CHECK(w.becomes(led, L1));
  w.trigger("Pause");
  CHECK_FALSE(w.sim.running());
  const core::Tick stopped = w.sim.time();
  w.click({-10, 0});
  QTest::qWait(50);
  CHECK(w.sim.time() == stopped);
  CHECK(w.sim.inputPosition(s) == L1); // the switch moves, nothing else yet
  CHECK(w.led(led) == L1);
  w.trigger("Step");
  CHECK(w.sim.pinValue(s, 0) == L1);
  CHECK(w.led(led) == L1);
  w.trigger("Step");
  CHECK(w.led(led) == L0);

  w.trigger("Reset");
  CHECK(w.sim.time() == 0);
  CHECK(w.led(led) == LX);
  CHECK(w.sim.inputPosition(s) == L1);
  w.screenshot("paused_reset");
  w.trigger("Run");
  CHECK(w.becomes(led, L0));
}

TEST_CASE("even a very short press of a button is seen", "[simulation]") {
  Bench w;
  // An SR latch keeps what the button did.
  const ItemId set = w.drop("button", {-15, 6}), clear = w.drop("switch", {-15, -6});
  const ItemId q = w.drop("nor", {0, -5}), nq = w.drop("nor", {0, 5}), led = w.drop("led", {12, -5});
  w.connect(clear, 0, q, 0);
  w.connect(set, 0, nq, 1);
  w.connect(q, 2, nq, 0);
  w.connect(nq, 2, q, 1);
  w.connect(q, 2, led, 0);
  w.checkNoClashes();
  std::size_t dots = 0;
  for (const QGraphicsItem *item : w.window.scene().items())
    if (const auto *wire = dynamic_cast<const WireItem *>(item)) dots += wire->dots().size();
  CHECK(dots == 1); // where the output of the first gate branches
  CHECK(w.led(led) == LX);
  w.click({-15, -6}); // reset on, then off
  CHECK(w.becomes(led, L0));
  w.click({-15, -6});
  w.click({-15, 6});
  CHECK(w.becomes(led, L1));
  CHECK(QTest::qWaitFor([&] { return w.sim.inputPosition(set) == L0; }, 3000));
  CHECK(w.becomes(led, L1));
  w.screenshot("latch");
}

TEST_CASE("the clock follows the chosen speed", "[simulation]") {
  Bench w;
  const ItemId clock = w.drop("clock", {0, 0});
  w.sim.setRunning(false);
  const auto edges = [&](double hertz) {
    w.sim.setClockFrequency(hertz);
    w.sim.reset();
    int count = 0;
    Logic last = L0;
    for (int i = 0; i < 2000; ++i) { // two seconds
      w.sim.advance(0.001);
      const Logic now = w.sim.pinValue(clock, 0).value();
      if (now != LX && now != last) ++count, last = now;
    }
    return count;
  };
  CHECK(edges(1) == 3); // at 0.5, 1 and 1.5 s; the one at 2 s is just missed
  CHECK(edges(10) == 39);

  QComboBox *speed = nullptr;
  for (QComboBox *box : w.window.findChildren<QComboBox *>())
    if (box->accessibleName() == "Clock speed") speed = box;
  REQUIRE(speed);
  CHECK(speed->findData(1.0) >= 0);
  speed->setCurrentIndex(speed->findData(5.0));
  emit speed->activated(speed->currentIndex());
  CHECK(w.sim.clockFrequency() == 5);
}

TEST_CASE("an oscillating circuit gives a warning and the window stays usable", "[simulation]") {
  Bench w;
  const ItemId enable = w.drop("switch", {-15, -1}), nand = w.drop("nand", {0, 0}), led = w.drop("led", {15, 0});
  w.connect(enable, 0, nand, 0);
  w.connect(nand, 2, nand, 1);
  w.connect(nand, 2, led, 0);
  w.checkNoClashes();
  CHECK(w.becomes(led, L1));
  CHECK_FALSE(w.warningVisible());

  w.click({-15, -1});
  CHECK(QTest::qWaitFor([&] { return w.warningVisible(); }, 3000));
  int marked = 0;
  for (const auto &[id, wire] : w.doc().wires) marked += w.sim.wireUnstable(id);
  CHECK(marked > 0);
  CHECK(marked < static_cast<int>(w.doc().wires.size())); // not the switch
  w.screenshot("oscillation");

  w.sim.setClockFrequency(1000); // a million ticks per second
  QElapsedTimer frame;
  for (int i = 0; i < 10; ++i) {
    frame.start();
    w.sim.advance(1);
    CHECK(frame.elapsed() < 500);
  }
  w.sim.setClockFrequency(1);
  w.click({-15, -1});
  CHECK(QTest::qWaitFor([&] { return !w.warningVisible(); }, 3000));
  CHECK(w.becomes(led, L1));
}

TEST_CASE("a long signal path is not called unstable", "[simulation]") {
  Simulation sim;
  io::Document doc;
  ItemId last = edit::addComponent(doc, "switch", {0, 0});
  const ItemId input = last;
  for (int i = 0; i < 1500; ++i) {
    const ItemId next = edit::addComponent(doc, "buffer", {10 * i, 0});
    doc.wires[doc.nextId++] = {WireEnd::ofPin(last, i == 0 ? 0 : 1), WireEnd::ofPin(next, 0), {}};
    last = next;
  }
  sim.setDocument(doc);
  for (int i = 0; i < 40; ++i) sim.advance(0.05);
  sim.toggle(input);
  for (int i = 0; i < 40; ++i) {
    sim.advance(0.05);
    REQUIRE_FALSE(sim.unstable());
  }
  CHECK(sim.pinValue(last, 1) == L1);
}

TEST_CASE("switch positions survive edits but not the switch", "[simulation]") {
  Bench w;
  const ItemId s = w.drop("switch", {0, 0});
  w.click({0, 0});
  CHECK(w.sim.inputPosition(s) == L1);
  w.drop("led", {10, 5}); // a changed circuit starts again
  CHECK(w.becomes(s, L1));
  w.trigger("Undo");
  w.trigger("Undo");
  const ItemId other = w.drop("button", {0, 0});
  CHECK(other == s); // the number is used again
  CHECK(w.sim.inputPosition(other) == L0);
}
