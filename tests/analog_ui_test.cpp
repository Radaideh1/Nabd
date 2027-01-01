// SPDX-License-Identifier: GPL-3.0-or-later
// Resistors, sources and meters in the real window.
#include "analog/value_text.h"
#include "examples.h"
#include "io/project_file.h"
#include "items.h"
#include "palette.h"
#include "symbols.h"
#include "ui_window.h"
#include "value_dialog.h"

#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>

#include <functional>

using namespace test_ui;
using core::Logic;
using Problem = Simulation::Problem;

namespace {

struct Bench : Window {
  Simulation &sim = window.simulation();

  void open(const char *name) {
    for (const Example &example : examples())
      if (std::string(example.name) == name) return window.openExample(example);
    FAIL("no example " << name);
  }
  ItemId typed(const std::string &type, const std::string &label = "") {
    for (const auto &[id, c] : doc().components)
      if (c.type == type && c.label == label) return id;
    throw std::runtime_error("no " + type);
  }
  ItemId dropTurned(const char *type, Point p) { // the first pin on top
    const ItemId id = drop(type, p);
    key(Qt::Key_R);
    return id;
  }
  bool shown(const QString &text) {
    for (const QLabel *label : window.findChildren<QLabel *>())
      if (label->isVisible() && label->text().contains(text)) return true;
    return false;
  }
  // Runs in the next value dialog, which may take a moment to open.
  void inDialog(std::function<void(ValueDialog &)> run) {
    auto *timer = new QTimer(&window);
    timer->start(5);
    QObject::connect(timer, &QTimer::timeout, &window, [run, timer] {
      auto *dialog = qobject_cast<ValueDialog *>(QApplication::activeModalWidget());
      if (!dialog) return;
      timer->stop();
      run(*dialog);
    });
  }
  static void type(QLineEdit *field, const char *text) {
    field->selectAll();
    QTest::keyClicks(field, QString::fromUtf8(text));
  }
  void changeValue(ItemId part, const char *text) {
    inDialog([text](ValueDialog &dialog) {
      type(dialog.findChild<QLineEdit *>(), text);
      dialog.accept();
    });
    window.scene().select({part});
    trigger("Edit value...");
  }
};

} // namespace

TEST_CASE("a voltage divider drawn by hand works at once", "[analog-ui]") {
  Bench w;
  const ItemId battery = w.drop("battery", {-14, 0});
  const ItemId upper = w.dropTurned("resistor", {0, -7}), lower = w.dropTurned("resistor", {0, 5});
  const ItemId meter = w.dropTurned("voltmeter", {14, 5});
  w.key(Qt::Key_Escape);
  w.drag(w.pinAt(battery, 0), w.pinAt(upper, 0));
  w.drag(w.pinAt(upper, 1), w.pinAt(lower, 0));
  w.drag(w.pinAt(lower, 0), w.pinAt(meter, 0));
  w.drag(w.pinAt(battery, 1), w.pinAt(lower, 1));
  w.drag(w.pinAt(lower, 1), w.pinAt(meter, 1));
  CHECK(w.sim.problem() == Problem::MissingGround);
  CHECK(w.shown("no ground"));
  CHECK(w.sim.faulty(battery));
  CHECK_FALSE(w.sim.faulty(upper));
  CHECK(w.sim.reading(meter).empty());
  w.screenshot("no_ground");

  const ItemId ground = w.drop("ground", {0, 14});
  w.key(Qt::Key_Escape);
  w.drag(w.pinAt(ground, 0), w.pinAt(lower, 1));
  CHECK(w.sim.problem() == Problem::None);
  CHECK_FALSE(w.shown("no ground"));
  CHECK(w.sim.reading(meter) == "4.500 V"); // two times 1 kΩ
  w.changeValue(lower, "2k");
  CHECK(w.sim.reading(meter) == "6.000 V");
  CHECK(w.sim.details(lower) == "6.000 V, 3.000 mA, 18.00 mW");
  w.trigger("Undo");
  CHECK(w.sim.reading(meter) == "4.500 V");
  w.trigger("Redo");
  CHECK(w.sim.reading(meter) == "6.000 V");

  // Pausing does not matter: nothing here takes time.
  w.sim.setRunning(false);
  w.changeValue(upper, "1M");
  CHECK(w.sim.reading(meter) == "17.96 mV");

  // The wires carry a voltage, not a logic value.
  for (const auto &[id, wire] : w.doc().wires) {
    CHECK_FALSE(w.sim.wireValue(id));
    CHECK(w.sim.wireVoltage(id));
  }
}

TEST_CASE("values are checked while they are typed", "[analog-ui]") {
  Bench w;
  const ItemId battery = w.drop("battery", {0, 0});
  const auto values = [&] { return w.doc().components.at(battery).values; };
  CHECK(values() == std::vector<double>{9, 0});
  w.inDialog([](ValueDialog &dialog) {
    const auto fields = dialog.findChildren<QLineEdit *>();
    REQUIRE(fields.size() == 2);
    CHECK(fields[0]->text() == "9 V");
    QPushButton *ok = nullptr;
    for (QPushButton *button : dialog.findChildren<QPushButton *>())
      if (button->text().contains("OK")) ok = button;
    REQUIRE(ok);
    CHECK(ok->isEnabled());
    for (const char *wrong : {"abc", "-3", "10k5k", "1e9", "5 A"}) {
      CAPTURE(wrong);
      Bench::type(fields[0], wrong);
      CHECK_FALSE(ok->isEnabled());
    }
    if (const QString folder = qEnvironmentVariable("SCREENSHOTS"); !folder.isEmpty()) dialog.grab().save(folder + "/value_dialog.png");
    Bench::type(fields[0], "1.5 V");
    CHECK(ok->isEnabled());
    Bench::type(fields[1], "500m");
    CHECK(ok->isEnabled());
    ok->click();
  });
  // A double-click opens it as well.
  QTest::mouseDClick(w.canvas, Qt::LeftButton, {}, w.at({0, 0}));
  CHECK(QTest::qWaitFor([&] { return values() == std::vector<double>{1.5, 0.5}; }, 3000));
  w.inDialog([](ValueDialog &dialog) { dialog.reject(); });
  w.trigger("Edit value...");
  CHECK(values() == std::vector<double>{1.5, 0.5});
  w.trigger("Undo");
  CHECK(values() == std::vector<double>{9, 0});
}

TEST_CASE("a switch in a line and an ammeter", "[analog-ui]") {
  Bench w;
  w.open("Ohm's law");
  const ItemId contact = w.typed("contact"), meter = w.typed("ammeter");
  CHECK(w.sim.reading(meter) == "0.000 A");
  w.click(w.doc().components.at(contact).position);
  CHECK(w.sim.reading(meter) == "9.000 mA");
  w.screenshot("ohm_closed");
  w.window.scene().select({contact});
  w.key(Qt::Key_Return);
  CHECK(w.sim.inputPosition(contact) == Logic::Zero);
  CHECK(w.sim.reading(meter) == "0.000 A");
  w.sim.toggle(contact);

  // The position is saved with the circuit, and Reset does not open it.
  const io::Document saved = w.sim.withSwitchPositions(w.doc());
  CHECK(saved.components.at(contact).params.initial == Logic::One);
  CHECK((io::fromJson(io::toJson(saved), w.sim.registry()) == saved));
}

TEST_CASE("a click along the potentiometer moves its slider", "[analog-ui]") {
  Bench w;
  const ItemId pot = w.drop("potentiometer", {0, 0});
  w.key(Qt::Key_Escape);
  const auto clickAt = [&](double x, double y) {
    const QPoint at = w.view.mapFromScene(QPointF(x, y) * kGrid);
    QTest::mouseMove(w.canvas, at);
    QTest::mouseClick(w.canvas, Qt::LeftButton, {}, at);
  };
  CHECK(w.sim.number(pot) == 50u);
  clickAt(-1.7, 0);
  CHECK(w.sim.number(pot) == 0u);
  clickAt(1.7, 0);
  CHECK(w.sim.number(pot) == 100u);
  clickAt(0.85, 0);
  CHECK(w.sim.number(pot) == 75u);
  w.window.scene().select({pot});
  w.key(Qt::Key_Return);
  CHECK(w.sim.number(pot) == 85u);
  w.key(Qt::Key_Return), w.key(Qt::Key_Return);
  CHECK(w.sim.number(pot) == 100u);
  w.key(Qt::Key_Return);
  CHECK(w.sim.number(pot) == 0u);

  w.open("Adjustable voltage");
  const ItemId slider = w.typed("potentiometer"), meter = w.typed("voltmeter");
  CHECK(w.sim.reading(meter) == "5.000 V");
  w.sim.chooseNumber(slider, 80);
  CHECK(w.sim.reading(meter) == "8.000 V");
  w.screenshot("slider");

  w.open("Wheatstone bridge");
  const ItemId arm = w.typed("potentiometer"), bridge = w.typed("voltmeter");
  int balanced = 0;
  for (unsigned percent = 0; percent <= 100; percent += 5) {
    w.sim.chooseNumber(arm, percent);
    CHECK(w.sim.problem() == Problem::None);
    balanced += w.sim.reading(bridge) == "0.000 V";
  }
  CHECK(balanced == 1); // it can be reached with clicks
}

TEST_CASE("faults are explained and marked", "[analog-ui]") {
  Bench w;
  w.open("Voltage divider");
  const ItemId battery = w.typed("battery"), meter = w.typed("voltmeter"), upper = w.typed("resistor", "R1");
  const ItemId ammeter = w.drop("ammeter", {-14, 9});
  w.key(Qt::Key_Escape);
  w.drag(w.pinAt(ammeter, 0), w.pinAt(battery, 0));
  CHECK(w.sim.problem() == Problem::None);
  w.drag(w.pinAt(ammeter, 1), w.pinAt(battery, 1));
  CHECK(w.sim.problem() == Problem::ShortCircuit);
  CHECK(w.shown("Short circuit"));
  CHECK(w.sim.faulty(battery));
  CHECK(w.sim.faulty(ammeter));
  CHECK_FALSE(w.sim.faulty(upper));
  CHECK(w.sim.reading(meter).empty());
  w.screenshot("short_circuit");
  w.trigger("Undo");
  CHECK(w.sim.problem() == Problem::None);
  CHECK_FALSE(w.shown("Short circuit"));
  CHECK(w.sim.reading(meter) == "6.000 V");

  // Digital parts work beside an analog circuit, and connected to it.
  const ItemId lever = w.drop("switch", {-14, 28}), led = w.drop("led", {0, 28});
  w.key(Qt::Key_Escape);
  w.drag(w.pinAt(lever, 0), w.pinAt(led, 0));
  w.sim.toggle(lever);
  w.sim.setRunning(false);
  for (int i = 0; i < 5; ++i) w.sim.step();
  CHECK(w.sim.pinValue(led, 0) == Logic::One);
  CHECK(w.sim.problem() == Problem::None);
  CHECK(w.sim.reading(meter) == "6.000 V");
  w.drag(w.pinAt(led, 0), w.pinAt(ammeter, 0));
  for (int i = 0; i < 5; ++i) w.sim.step();
  CHECK(w.sim.pinValue(led, 0) == Logic::One);
  // 12 V against the 5 V of the output: more than its 40 mA.
  CHECK(w.sim.problem() == Problem::Overload);
  CHECK(w.shown("Too much for the marked part"));
  CHECK(w.sim.faulty(lever));
  CHECK(w.sim.load(lever) == 0);
  CHECK(w.sim.reading(meter) == "6.000 V");
  w.trigger("Undo");
  CHECK(w.sim.problem() == Problem::None);
  CHECK(w.sim.reading(meter) == "6.000 V");
}

TEST_CASE("a current source needs a closed circuit", "[analog-ui]") {
  Bench w;
  const ItemId source = w.drop("isource", {0, 0}), ground = w.drop("ground", {0, 12}), contact = w.drop("contact", {10, -6});
  w.key(Qt::Key_Escape);
  w.drag(w.pinAt(source, 1), w.pinAt(ground, 0));
  CHECK(w.sim.problem() == Problem::None);
  w.drag(w.pinAt(source, 0), w.pinAt(contact, 0));
  CHECK(w.sim.problem() == Problem::NoCurrentPath);
  CHECK(w.shown("no way back"));
}

// A relay that a slow wave drives gives one current source a way back, then the other.
TEST_CASE("the marked part follows when one fault takes the place of another", "[analog-ui]") {
  Bench w;
  io::Document doc;
  const auto add = [&doc](const char *type, Point p) { return edit::addComponent(doc, type, p); };
  const auto join = [&doc](ItemId a, std::uint32_t pinA, ItemId b, std::uint32_t pinB) {
    doc.wires[doc.nextId++] = {.a = WireEnd::ofPin(a, pinA), .b = WireEnd::ofPin(b, pinB), .bends = {}};
  };
  const ItemId wave = add("square", {-20, 0}), relay = add("relay", {0, 0}), ground = add("ground", {-20, 20});
  const ItemId one = add("isource", {20, -10}), other = add("isource", {20, 10});
  doc.components.at(wave).values = {5, 0, 2};
  join(wave, 1, ground, 0), join(wave, 0, relay, 0), join(relay, 1, ground, 0), join(relay, 2, ground, 0);
  join(one, 0, relay, 3), join(one, 1, ground, 0);
  join(other, 0, relay, 4), join(other, 1, ground, 0);
  w.window.editor().load(doc);
  w.sim.setRunning(false);
  bool first = false, second = false;
  for (int i = 0; i < 400 && !(first && second); ++i) {
    w.sim.advance(0.016);
    REQUIRE(w.sim.problem() == Problem::NoCurrentPath);
    std::string chosen;
    bool pulled = false;
    double turn = 0;
    std::vector<double> currents;
    w.sim.describe(relay, chosen, pulled, turn, currents);
    (pulled ? second : first) = true;
    CHECK(w.sim.faulty(pulled ? other : one));
    CHECK_FALSE(w.sim.faulty(pulled ? one : other));
  }
  CHECK(first);
  CHECK(second);
}

TEST_CASE("analog parts have their own groups in the palette", "[analog-ui]") {
  Bench w;
  auto *palette = w.window.findChild<Palette *>();
  auto *search = palette->findChild<QLineEdit *>();
  auto *tree = palette->findChild<QTreeWidget *>();
  search->setText("analog");
  int count = 0;
  for (int i = 0; i < tree->topLevelItemCount(); ++i)
    for (int row = 0; row < tree->topLevelItem(i)->childCount(); ++row) count += !tree->topLevelItem(i)->child(row)->isHidden();
  CHECK(count == 178);
  w.trigger("Dark");
  w.open("Wheatstone bridge");
  w.window.scene().select({w.typed("battery")});
  w.screenshot("analog_palette");
  w.trigger("Same as the system");
  for (const auto &[text, type] : {std::pair("resistor", "resistor"), std::pair("ground", "ground"), std::pair("battery", "battery")}) {
    CAPTURE(text);
    w.window.scene().select({});
    search->setText(text);
    QTest::keyClick(search, Qt::Key_Return);
    CHECK(w.doc().components.rbegin()->second.type == type);
  }
}

// --- What is drawn again ---

// Drawing costs far more than calculating a small circuit, so nothing may be
// drawn again that looks the same as before.
TEST_CASE("only what looks different is drawn again", "[analog-ui]") {
  Bench w;
  const ItemId source = w.dropTurned("sine", {0, 0}), resistor = w.dropTurned("resistor", {10, 0}), ground = w.drop("ground", {0, 8});
  w.drag(w.pinAt(source, 0), w.pinAt(resistor, 0));
  w.drag(w.pinAt(source, 1), w.pinAt(resistor, 1));
  w.drag(w.pinAt(source, 1), w.pinAt(ground, 0));
  w.key(Qt::Key_Escape);
  REQUIRE(w.sim.problem() == Problem::None);
  w.sim.setRunning(false);
  int drawn = 0;
  QObject::connect(&w.window.scene(), &QGraphicsScene::changed, &w.window, [&](const QList<QRectF> &areas) { drawn += static_cast<int>(areas.size()); });
  const auto run = [&] {
    QApplication::processEvents();
    drawn = 0;
    for (int i = 0; i < 10; ++i) w.sim.advance(0.016), QApplication::processEvents();
    return drawn;
  };
  const ItemId wire = w.doc().wires.begin()->first;
  const auto before = w.sim.wireVoltage(wire);
  CHECK(run() == 0);
  CHECK(w.sim.wireVoltage(wire) != before); // it did run
  // The tool tip still tells the voltage of this moment.
  const QGraphicsItem *item = nullptr;
  for (const QGraphicsItem *i : w.window.scene().items())
    if (const auto *d = dynamic_cast<const DocumentItem *>(i); d && d->id() == wire) item = d;
  REQUIRE(item);
  CHECK(item->toolTip().toStdString() == analog::formatReading(*w.sim.wireVoltage(wire), "V"));

  // A voltmeter shows another number each time: only its place changes.
  w.sim.setRunning(false);
  const ItemId meter = w.dropTurned("voltmeter", {20, 0});
  w.drag(w.pinAt(meter, 0), w.pinAt(resistor, 0));
  w.drag(w.pinAt(meter, 1), w.pinAt(resistor, 1));
  w.key(Qt::Key_Escape);
  CHECK(run() > 5);
  CHECK(run() <= 20);
}

TEST_CASE("symbols that show their load say so", "[analog-ui]") {
  const SymbolColors colors{Qt::black, Qt::white};
  int shown = 0;
  for (const Symbol &symbol : symbols()) {
    const analog::PartType *part = analog::findPartType(symbol.type);
    if (!part) continue;
    std::vector<double> values;
    for (const analog::Parameter &p : part->parameters) values.push_back(p.standard);
    const auto picture = [&](double load) {
      QImage image(200, 200, QImage::Format_RGB32);
      image.fill(Qt::white);
      QPainter g(&image);
      g.translate(100, 100);
      g.scale(10, 10);
      SymbolState state;
      state.values = values;
      state.load = load;
      symbol.draw(g, {}, colors, state);
      return image;
    };
    CAPTURE(symbol.type);
    CHECK(symbol.showsLoad == (picture(0) != picture(0.9)));
    shown += symbol.showsLoad;
  }
  CHECK(shown >= 4);
}
