// SPDX-License-Identifier: GPL-3.0-or-later
// Names, wide gates, examples and themes in the real window.
#include "core/block_components.h"
#include "document_check.h"
#include "examples.h"
#include "items.h"
#include "theme.h"
#include "ui_window.h"

#include <QGraphicsSceneContextMenuEvent>
#include <QInputDialog>
#include <QLabel>
#include <QTreeWidget>
#include <QMenu>
#include <QTextBrowser>
#include <QTimer>

#include <stdexcept>

using namespace test_ui;
using core::Logic;

namespace {

constexpr Logic L0 = Logic::Zero, L1 = Logic::One, LX = Logic::X, LZ = Logic::Z;

struct Polish : Window {
  // Types a name into the next dialog, which may take a moment to open.
  void nameNext(const QString &text) {
    auto *timer = new QTimer(&window);
    timer->start(5);
    QObject::connect(timer, &QTimer::timeout, &window, [text, timer] {
      auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
      if (!dialog) return;
      timer->stop();
      dialog->setTextValue(text);
      dialog->accept();
    });
  }
  const ComponentItem *item(ItemId id) {
    for (const QGraphicsItem *i : window.scene().items())
      if (const auto *c = dynamic_cast<const ComponentItem *>(i); c && c->id() == id) return c;
    return nullptr;
  }
  bool shown(const QString &text) {
    for (const QLabel *label : window.findChildren<QLabel *>())
      if (label->text().contains(text)) return label->isVisible();
    return false;
  }
  ItemId named(const std::string &label) {
    for (const auto &[id, c] : doc().components)
      if (c.label == label) return id;
    throw std::runtime_error("no component named " + label);
  }
  void open(const char *name) {
    for (const Example &example : examples())
      if (std::string(example.name) == name) return window.openExample(example);
    FAIL("no example " << name);
  }
  // Sets switches, then compares the LED once the signals are through.
  bool gives(const std::map<std::string, Logic> &inputs, const std::string &led, Logic value) {
    Simulation &sim = window.simulation();
    for (const auto &[name, wanted] : inputs)
      if (const ItemId id = named(name); sim.inputPosition(id) != wanted) sim.toggle(id);
    for (int i = 0; i < 40; ++i) sim.step();
    return sim.pinValue(named(led), 0) == value;
  }
};

Logic bit(int number, int i) { return (number >> i & 1) != 0 ? L1 : L0; }

} // namespace

TEST_CASE("components can be named", "[polish]") {
  Polish w;
  const ItemId s = w.drop("switch", {0, 0}), g = w.drop("and", {12, 0});
  w.click({0, 0});
  w.nameNext("  مدخل  A ");
  w.key(Qt::Key_F2);
  CHECK(w.doc().components.at(s).label == "مدخل A");
  CHECK(w.item(s)->toolTip().contains("مدخل A"));
  CHECK(w.item(s)->labelArea().bottom() < 0); // above, the pin is on the right
  w.trigger("Undo");
  CHECK(w.doc().components.at(s).label.empty());
  w.trigger("Redo");

  // A double-click names a gate, but uses a switch twice.
  w.nameNext("Gate");
  QTest::mouseClick(w.canvas, Qt::LeftButton, {}, w.at({12, 0}));
  QTest::mouseDClick(w.canvas, Qt::LeftButton, {}, w.at({12, 0}));
  CHECK(QTest::qWaitFor([&] { return w.doc().components.at(g).label == "Gate"; }, 2000));

  // Naming does not disturb the simulation. Paused, so that the result does
  // not depend on the speed of the computer.
  Simulation &sim = w.window.simulation();
  sim.setRunning(false);
  sim.reset();
  sim.advance(0.05);
  const auto time = sim.time();
  CHECK(time > 0);
  w.window.scene().setLabel(g, "Other");
  CHECK(w.doc().components.at(g).label == "Other");
  CHECK(sim.time() == time);

  // Two components have no common name; copies keep theirs.
  w.trigger("Select all");
  CHECK_FALSE(w.window.scene().selectedComponent());
  w.trigger("Copy");
  w.trigger("Paste");
  CHECK(w.doc().components.size() == 4);
  CHECK(w.doc().components.rbegin()->second.label == "Other");
}

TEST_CASE("a name stays readable and off the wires when turned", "[polish]") {
  Polish w;
  for (const char *type : {"switch", "led", "and", "not", "tristate", "srlatch", "dff", "jkff", "mux4", "counter4", "hexdisplay", "7400", "74193"}) {
    const ItemId id = w.drop(type, {0, 0});
    w.window.scene().setLabel(id, "Name");
    for (int turn = 0; turn < 4; ++turn) {
      CAPTURE(type, turn);
      const ComponentItem *item = w.item(id);
      const QRectF label = item->labelArea();
      CHECK(label.width() > 10);
      CHECK_FALSE(item->mapToScene(item->shape()).boundingRect().intersects(label));
      CHECK(item->sceneBoundingRect().contains(label));
      for (std::uint32_t pin = 0; pin < edit::pinCount(w.doc().components.at(id)); ++pin) {
        const QPointF from = toScene(w.pinAt(id, pin)), away = toScene(edit::endDirection(w.doc(), WireEnd::ofPin(id, pin)));
        CHECK_FALSE(label.intersects(QRectF(from, from + 10 * away).normalized().adjusted(-1, -1, 1, 1)));
      }
      w.trigger("Rotate");
    }
    w.trigger("Select all");
    w.key(Qt::Key_Delete);
  }
}

TEST_CASE("gates with more inputs come from the palette and work", "[polish]") {
  Polish w;
  for (const int inputs : {3, 4, 6, 8}) {
    CAPTURE(inputs);
    const ItemId gate = w.drop(("and:" + std::to_string(inputs)).c_str(), {0, 0});
    CHECK(w.doc().components.at(gate).params.inputs == static_cast<std::uint32_t>(inputs));
    CHECK(edit::pinCount(w.doc().components.at(gate)) == static_cast<std::uint32_t>(inputs) + 1);
    w.trigger("Select all");
    w.key(Qt::Key_Delete);
  }
  const auto before = w.doc();
  for (const char *bad : {"and:1", "and:9", "and:", "and:33", "not:3", "magic:3", ":3"}) {
    CAPTURE(bad);
    w.window.scene().placeComponent(bad, {0, 0});
    CHECK((w.doc() == before));
  }

  w.drop("74161", {-14, 0}), w.drop("7476", {14, 0});
  w.trigger("Rotate");
  w.window.findChild<QTreeWidget *>()->scrollToBottom();
  w.trigger("Fit circuit");
  w.screenshot("chips");
  w.trigger("Select all");
  w.key(Qt::Key_Delete);

  int y = -20;
  for (const char *type : {"and:3", "nor:4", "xor:6"}) w.window.scene().setLabel(w.drop(type, {0, y += 12}), type);
  w.window.findChild<QTreeWidget *>()->scrollToBottom();
  w.screenshot("wide_gates");
  w.trigger("Select all");
  w.key(Qt::Key_Delete);

  // Three switches on one gate.
  const ItemId gate = w.drop("and:3", {0, 0});
  for (int i = 0; i < 3; ++i) {
    const ItemId s = w.drop("switch", {-20, -8 + 8 * i});
    w.drag(w.pinAt(s, 0), w.pinAt(gate, static_cast<std::uint32_t>(i)));
    CHECK(w.connected(s, 0, gate, static_cast<std::uint32_t>(i)));
    w.click({-20, -8 + 8 * i});
    for (int k = 0; k < 10; ++k) w.window.simulation().step();
    CHECK(w.window.simulation().inputPosition(s) == L1);
  }
  const ItemId led = w.drop("led", {12, 0});
  w.drag(w.pinAt(gate, 3), w.pinAt(led, 0));
  for (int k = 0; k < 10; ++k) w.window.simulation().step();
  CHECK(w.window.simulation().pinValue(led, 0) == L1);
}

TEST_CASE("every example is a tidy drawing", "[polish]") {
  Polish w;
  CHECK(w.shown("Build your first circuit"));
  w.screenshot("welcome");
  CHECK(examples().size() >= 6);
  for (const Example &example : examples()) {
    CAPTURE(example.name);
    w.window.openExample(example);
    CHECK(problem(w.doc()) == "");
    w.checkNoClashes();
    CHECK(w.window.windowTitle().contains(example.name));
    CHECK(w.shown(example.description));
    CHECK_FALSE(w.shown("Build your first circuit"));
    CHECK_FALSE(w.shown("Outputs are wired together"));
    CHECK_FALSE(w.window.isWindowModified());
    QTest::qWait(300);
    CHECK_FALSE(w.shown("does not settle"));
    CHECK(w.window.simulation().problem() == Simulation::Problem::None); // nothing that would break a real part
    w.screenshot(("example_" + QString(example.name).replace(' ', '_')).toUtf8().constData());
  }
  w.trigger("New");
  CHECK(w.shown("Build your first circuit"));
  CHECK_FALSE(w.shown(examples().back().description));
}

TEST_CASE("the examples do what they say", "[polish]") {
  Polish w;
  w.window.simulation().setRunning(false);
  w.open("Half adder");
  for (int n = 0; n < 4; ++n) {
    const int sum = (n & 1) + (n >> 1);
    CHECK(w.gives({{"A", bit(n, 0)}, {"B", bit(n, 1)}}, "Sum", bit(sum, 0)));
    CHECK(w.gives({}, "Carry", bit(sum, 1)));
  }
  w.open("Full adder");
  for (int n = 0; n < 8; ++n) {
    const int sum = (n & 1) + (n >> 1 & 1) + (n >> 2);
    CHECK(w.gives({{"A", bit(n, 0)}, {"B", bit(n, 1)}, {"Carry in", bit(n, 2)}}, "Sum", bit(sum, 0)));
    CHECK(w.gives({}, "Carry out", bit(sum, 1)));
  }
  w.open("Majority vote");
  for (int n = 0; n < 8; ++n)
    CHECK(w.gives({{"A", bit(n, 0)}, {"B", bit(n, 1)}, {"C", bit(n, 2)}}, "Majority", (n & 1) + (n >> 1 & 1) + (n >> 2) >= 2 ? L1 : L0));
  w.open("2-to-1 multiplexer");
  for (int n = 0; n < 8; ++n)
    CHECK(w.gives({{"D0", bit(n, 0)}, {"D1", bit(n, 1)}, {"Select", bit(n, 2)}}, "Out", bit(n, n >> 2)));
  w.open("Shared bus");
  CHECK(w.gives({}, "Bus", LZ));
  CHECK(w.gives({{"A", L1}, {"Send A", L1}}, "Bus", L1));
  CHECK(w.gives({{"Send B", L1}}, "Bus", LX));
  CHECK(w.gives({{"Send A", L0}}, "Bus", L0));

  w.open("Set-reset latch");
  Simulation &sim = w.window.simulation();
  CHECK(w.gives({}, "Q", LX));
  for (const auto &[button, q] : {std::pair{"Set", L1}, {"Reset", L0}, {"Set", L1}}) {
    sim.pressButton(w.named(button));
    CHECK(w.gives({}, "Q", q));
    sim.releaseButton(w.named(button));
    CHECK(w.gives({}, "Q", q));
    CHECK(w.gives({}, "Not Q", q == L1 ? L0 : L1));
  }

  // Ten full clock periods in the reset state and after it.
  const auto period = [&sim] {
    for (int i = 0; i < 10; ++i) sim.advance(0.1);
  };
  const auto bits = [&](const std::vector<std::string> &names) {
    std::string text;
    for (const std::string &name : names) text += "01ZX"[static_cast<int>(*sim.pinValue(w.named(name), 0))];
    return text;
  };
  const auto press = [&](const char *button) {
    sim.pressButton(w.named(button));
    sim.advance(0.01);
    sim.releaseButton(w.named(button));
    sim.advance(0.01);
  };
  w.open("3-bit counter");
  CHECK(bits({"4", "2", "1"}) == "XXX");
  press("Reset");
  CHECK(bits({"4", "2", "1"}) == "000");
  for (const char *count : {"001", "010", "011", "100", "101", "110", "111", "000", "001"}) {
    period();
    CHECK(bits({"4", "2", "1"}) == count);
  }
  w.screenshot("counter");

  w.open("4-bit shift register");
  press("Reset");
  CHECK(bits({"Q0", "Q1", "Q2", "Q3"}) == "0000");
  sim.toggle(w.named("Data"));
  period();
  CHECK(bits({"Q0", "Q1", "Q2", "Q3"}) == "1000");
  sim.toggle(w.named("Data"));
  for (const char *next : {"0100", "0010", "0001", "0000"}) {
    period();
    CHECK(bits({"Q0", "Q1", "Q2", "Q3"}) == next);
  }

  w.open("Counter with display");
  const auto typed = [&](const std::string &type) {
    for (const auto &[id, c] : w.doc().components)
      if (c.type == type) return id;
    throw std::runtime_error("no " + type);
  };
  const auto pins = [&](ItemId id, std::uint32_t count) { // as a number, or -1
    int number = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
      const Logic v = *sim.pinValue(id, i);
      if (v != L0 && v != L1) return -1;
      number |= (v == L1) << i;
    }
    return number;
  };
  CHECK(pins(typed("segdisplay"), 7) == -1);
  press("Reset");
  for (unsigned count = 0; count < 18; ++count) {
    CHECK(pins(typed("segdisplay"), 7) == static_cast<int>(core::segmentsOf(count % 16)));
    if (count == 5) w.screenshot("digit");
    period();
  }

  w.open("Stored number");
  const ItemId stored = typed("hexdisplay");
  sim.advance(0.01);
  CHECK(pins(stored, 4) == -1);
  sim.toggle(w.named("1"));
  sim.toggle(w.named("8"));
  sim.advance(0.01);
  CHECK(pins(stored, 4) == -1);
  press("Store");
  CHECK(pins(stored, 4) == 9);
  w.screenshot("stored");
  sim.toggle(w.named("2"));
  sim.advance(0.01);
  CHECK(pins(stored, 4) == 9);
  press("Store");
  CHECK(pins(stored, 4) == 11);

  w.open("One of four");
  for (int n = 0; n < 4; ++n)
    for (int i = 0; i < 4; ++i) CHECK(w.gives({{"A0", bit(n, 0)}, {"A1", bit(n, 1)}}, std::to_string(i), i == n ? L1 : L0));

  w.open("One NAND of a 7400");
  for (int n = 0; n < 4; ++n) CHECK(w.gives({{"A", bit(n, 0)}, {"B", bit(n, 1)}}, "Y", n == 3 ? L0 : L1));

  w.open("Counter from 0 to 9");
  const ItemId digit = typed("segdisplayca");
  const unsigned lit[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7C, 0x07, 0x7F, 0x67};
  sim.advance(0.01);
  CHECK(pins(digit, 7) == static_cast<int>(~lit[0] & 127));
  sim.toggle(w.named("Run"));
  sim.advance(0.01);
  for (unsigned count = 0; count < 23; ++count) {
    CHECK(pins(digit, 7) == static_cast<int>(~lit[count % 10] & 127));
    if (count == 5) w.screenshot("decade");
    period();
  }

  w.open("Adding with a 74283");
  const ItemId sum = typed("hexdisplay");
  for (int n = 0; n < 256; ++n) {
    for (int i = 0; i < 8; ++i) {
      const ItemId input = w.named(QString("%1 %2").arg(i < 4 ? 'A' : 'B').arg(1 << i % 4).toStdString());
      if (sim.inputPosition(input) != bit(n, i)) sim.toggle(input);
    }
    sim.advance(0.02);
    const int total = (n & 15) + (n >> 4);
    CAPTURE(n);
    CHECK(pins(sum, 4) == total % 16);
    CHECK(sim.pinValue(w.named("16"), 0) == core::fromBool(total > 15));
    if (n == 0x97) w.screenshot("addition");
  }

  w.open("Counter from 00 to 99");
  sim.advance(0.01);
  sim.toggle(w.named("Run"));
  int wrong = 0;
  sim.advance(0.01);
  for (int count = 0; count < 215; ++count) {
    wrong += pins(w.named("Ones"), 4) != count % 10 || pins(w.named("Tens"), 4) != count / 10 % 10;
    if (count == 47) w.screenshot("two_digits");
    period();
  }
  CHECK(wrong == 0);

  w.open("Running light with a 4017");
  press("Reset");
  wrong = 0;
  for (int count = 0; count < 25; ++count) {
    for (int i = 0; i < 10; ++i) wrong += sim.pinValue(w.named(std::to_string(i)), 0) != core::fromBool(i == count % 10);
    if (count == 3) w.screenshot("running_light");
    period();
  }
  CHECK(wrong == 0);

  w.open("Latch and flip-flop");
  period(); // the clock is low again after 1.0 s, high from 0.5 s
  CHECK(bits({"Latch", "Flip-flop"}) == "00");
  for (int i = 0; i < 6; ++i) sim.advance(0.1); // high
  sim.toggle(w.named("D"));
  sim.advance(0.05);
  CHECK(bits({"Latch", "Flip-flop"}) == "10"); // only the latch follows
  period();
  CHECK(bits({"Latch", "Flip-flop"}) == "11");

  w.open("Clock with enable");
  sim.setRunning(true);
  sim.setClockFrequency(20);
  CHECK(QTest::qWaitFor([&] { return sim.pinValue(w.named("Out"), 0) == L0; }, 2000));
  sim.toggle(w.named("Enable"));
  CHECK(QTest::qWaitFor([&] { return sim.pinValue(w.named("Out"), 0) == L1; }, 2000));
  CHECK(QTest::qWaitFor([&] { return sim.pinValue(w.named("Out"), 0) == L0; }, 2000));
}

TEST_CASE("joined outputs are pointed out", "[polish]") {
  Polish w;
  const ItemId a = w.drop("switch", {0, 0}), b = w.drop("switch", {0, 10});
  CHECK_FALSE(w.shown("Outputs are wired together"));
  w.drag(w.pinAt(a, 0), w.pinAt(b, 0));
  CHECK(w.shown("Outputs are wired together"));
  w.trigger("Undo");
  CHECK_FALSE(w.shown("Outputs are wired together"));
}

TEST_CASE("the right mouse button opens a menu for the component", "[polish]") {
  Polish w;
  const ItemId gate = w.drop("and", {0, 0});
  w.key(Qt::Key_Escape);
  CHECK_FALSE(w.window.scene().selectedComponent());
  const auto rightClick = [&](Point p) {
    QTest::mouseClick(w.canvas, Qt::RightButton, {}, w.at(p));
    QContextMenuEvent event(QContextMenuEvent::Mouse, w.at(p), w.canvas->mapToGlobal(w.at(p)));
    QApplication::sendEvent(w.canvas, &event);
    auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    const bool opened = menu != nullptr;
    if (menu) menu->close();
    return opened;
  };
  CHECK(rightClick({0, 0}));
  CHECK(w.window.scene().selectedComponent() == gate);
  // While a wire is drawn, the button cancels it and does nothing else.
  w.click(w.pinAt(gate, 2));
  CHECK_FALSE(rightClick({10, 10}));
  CHECK(w.doc().wires.empty());
  CHECK(rightClick({0, 0}));
}

TEST_CASE("the list of keys comes from the menus", "[polish]") {
  Polish w;
  QString text;
  QTimer::singleShot(0, &w.window, [&] {
    if (QWidget *dialog = QApplication::activeModalWidget()) {
      text = dialog->findChild<QTextBrowser *>()->toPlainText();
      dialog->close();
    }
  });
  w.trigger("Keyboard and mouse");
  for (const char *part : {"F5", "Ctrl+S", "Save as", "Rotate", "F2", "Wire tool", "Arrow keys"}) {
    CAPTURE(part);
    CHECK(text.contains(part));
  }
}

TEST_CASE("the theme changes at once and is remembered", "[polish]") {
  const QPalette before = QApplication::palette();
  Polish w;
  w.drawHalfAdder();
  const auto background = [&] {
    QApplication::processEvents();
    return w.view.grab().toImage().pixelColor(3, 3).lightness();
  };
  // The colors inside and on the edge of the AND gate.
  const auto gate = [&] {
    QApplication::processEvents();
    const QImage image = w.canvas->grab().toImage();
    const double ratio = image.devicePixelRatio();
    const auto color = [&](QPointF scene) { return image.pixelColor((w.view.mapFromScene(scene).toPointF() * ratio).toPoint()).lightness(); };
    return std::pair{color({0, 50}), color({-20, 45})};
  };
  w.trigger("Dark");
  CHECK(savedTheme() == Theme::Dark);
  CHECK(background() < 80);
  CHECK(gate().first < 80);
  CHECK(gate().second > 150);
  w.screenshot("theme_dark");
  w.trigger("Light");
  CHECK(savedTheme() == Theme::Light);
  CHECK(background() > 200);
  CHECK(gate().first > 200);
  CHECK(gate().second < 100);
  w.screenshot("theme_light");
  w.trigger("Same as the system");
  CHECK(savedTheme() == Theme::System);
  QApplication::setPalette(before);
}

TEST_CASE("the time in the status bar is never cut off", "[polish]") {
  Polish w;
  w.open("Blink");
  Simulation &sim = w.window.simulation();
  sim.setRunning(false);
  QLabel *time = nullptr;
  for (QLabel *label : w.window.findChildren<QLabel *>())
    if (label->text().startsWith("Paused, time")) time = label;
  REQUIRE(time);
  const int width = time->width();
  for (int i = 0; i < 300; ++i) {
    sim.advance(0.0137);
    CAPTURE(time->text().toStdString());
    REQUIRE(time->sizeHint().width() <= time->width());
  }
  QApplication::processEvents();
  CHECK(time->width() == width); // and the rest does not jump
}

TEST_CASE("the names of the pins lie beside the sliders", "[polish]") {
  for (const Symbol &symbol : symbols()) {
    if (!symbol.numberAt || !analog::findPartType(symbol.type) || symbol.type == std::string("potentiometer")) continue; // that one has no names
    const io::Component part = [&] {
      io::Document doc;
      return doc.components.at(edit::addComponent(doc, symbol.type, {0, 0}));
    }();
    for (const PinShape &pin : symbol.pins(part.params)) {
      if (pin.direction.x == 0) continue;
      CAPTURE(symbol.type, pin.position.x, pin.position.y);
      CHECK_FALSE(symbol.numberAt(QPointF(pin.position.x - 1.8 * pin.direction.x, pin.position.y)));
    }
  }
}
