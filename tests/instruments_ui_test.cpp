// SPDX-License-Identifier: GPL-3.0-or-later
// Key pad, pulser, memories and displays in the real window.
#include "core/instrument_components.h"
#include "data_dialog.h"
#include "examples.h"
#include "timing_diagram.h"
#include "ui_window.h"

#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>

#include <functional>

using namespace test_ui;
using core::Logic;

namespace {

constexpr Logic L0 = Logic::Zero, L1 = Logic::One, LX = Logic::X;

struct Lab : Window {
  Simulation &sim = window.simulation();

  Lab() { sim.setRunning(false); } // the tests move time themselves
  void open(const char *name) {
    for (const Example &example : examples())
      if (std::string(example.name) == name) return window.openExample(example);
    FAIL("no example " << name);
  }
  ItemId typed(const std::string &type) {
    for (const auto &[id, c] : doc().components)
      if (c.type == type) return id;
    throw std::runtime_error("no " + type);
  }
  // The pins from `first` on as a number, or -1 if one of them is not 0 or 1.
  int pins(ItemId id, std::uint32_t first, int count) {
    int number = 0;
    for (int i = 0; i < count; ++i) {
      const auto value = sim.pinValue(id, first + static_cast<std::uint32_t>(i));
      if (value != L0 && value != L1) return -1;
      number |= (value == L1 ? 1 : 0) << i;
    }
    return number;
  }
  void clickKey(ItemId pad, int key) {
    const Point p = doc().components.at(pad).position;
    const QPoint at = view.mapFromScene(QPointF(p.x - 3.07 + 1.45 * (key % 4), p.y - 2.7 + 1.8 * (key / 4)) * kGrid);
    QTest::mouseMove(canvas, at);
    QTest::mouseClick(canvas, Qt::LeftButton, {}, at);
  }
  void settle() { sim.advance(0.02); }
  // Runs in the next data dialog, which may take a moment to open.
  void inDialog(std::function<void(DataDialog &)> run) {
    auto *timer = new QTimer(&window);
    timer->start(5);
    QObject::connect(timer, &QTimer::timeout, &window, [run, timer] {
      auto *dialog = qobject_cast<DataDialog *>(QApplication::activeModalWidget());
      if (!dialog) return;
      timer->stop();
      run(*dialog);
    });
  }
};

} // namespace

TEST_CASE("a click on a key chooses its number", "[instruments-ui]") {
  Lab w;
  const ItemId pad = w.drop("hexkey", {0, 0});
  w.key(Qt::Key_Escape);
  w.settle();
  CHECK(w.pins(pad, 0, 4) == 0);
  for (const int key : {5, 10, 15, 0, 3, 12}) {
    CAPTURE(key);
    w.clickKey(pad, key);
    w.settle();
    CHECK(w.pins(pad, 0, 4) == key);
  }
  CHECK(w.window.isWindowModified()); // because of the drop only
  CHECK(w.doc().components.at(pad).params.data.empty());
  w.click({3, 2}); // the body beside the keys
  CHECK(w.sim.number(pad) == 12u);

  // The number stays when the drawing changes or is turned, and is saved.
  w.key(Qt::Key_R);
  w.settle();
  CHECK(w.sim.number(pad) == 12u);
  CHECK(w.pins(pad, 0, 4) == 12);
  CHECK(w.sim.withSwitchPositions(w.doc()).components.at(pad).params.data == std::vector<std::uint8_t>{12});
  // Turned a quarter clockwise, the first key is at the upper right.
  w.click({3, -3});
  CHECK(w.sim.number(pad) == 0u);
  w.key(Qt::Key_Return); // the next number
  CHECK(w.sim.number(pad) == 1u);
}

TEST_CASE("a pulser gives one pulse for each press", "[instruments-ui]") {
  Lab w;
  const ItemId pulser = w.drop("pulser", {-10, 0}), led = w.drop("led", {6, -1});
  w.drag(w.pinAt(pulser, 0), w.pinAt(led, 0));
  w.key(Qt::Key_Escape);
  w.settle();
  CHECK(w.sim.pinValue(pulser, 0) == L0);
  CHECK(w.sim.pinValue(pulser, 1) == L1);
  CHECK(w.window.timing().view().signalList().front().name == "Pulser 1");
  const QPoint button = w.view.mapFromScene(QPointF(-11.7, 0) * kGrid);
  for (int press = 0; press < 2; ++press) {
    QTest::mousePress(w.canvas, Qt::LeftButton, {}, button);
    w.sim.advance(0.02);
    CHECK(w.sim.pinValue(led, 0) == L1);
    CHECK(w.sim.pinValue(pulser, 1) == L0);
    w.sim.advance(0.09);
    w.sim.advance(0.09);
    CHECK(w.sim.pinValue(led, 0) == L0); // over, though still held
    QTest::mouseRelease(w.canvas, Qt::LeftButton, {}, button);
    w.settle(); // the first slice still sees the button down
    w.settle();
    CHECK(w.sim.pinValue(led, 0) == L0);
  }
}

TEST_CASE("the data of a memory can be edited", "[instruments-ui]") {
  Lab w;
  const ItemId rom = w.drop("rom", {0, 0});
  const auto data = [&](ItemId id) { return w.doc().components.at(id).params.data; };
  w.inDialog([](DataDialog &dialog) {
    auto *table = dialog.findChild<QTableWidget *>();
    CHECK(table->rowCount() == static_cast<int>(core::kRomBytes));
    QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualItemRect(table->item(0, 0)).center()); // bit 7
    QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualItemRect(table->item(0, 7)).center()); // bit 0
    CHECK(table->item(0, 8)->text() == "81");
    table->item(2, 8)->setText("a5");
    CHECK(table->item(2, 0)->text() == "1");
    CHECK(table->item(2, 1)->text() == "0");
    table->item(3, 8)->setText("nonsense");
    CHECK(table->item(3, 8)->text() == "00");
    table->item(3, 8)->setText("100");
    CHECK(table->item(3, 8)->text() == "00");
    if (const QString folder = qEnvironmentVariable("SCREENSHOTS"); !folder.isEmpty()) dialog.grab().save(folder + "/data_dialog.png");
    dialog.accept();
  });
  w.trigger("Edit data...");
  CHECK(data(rom) == std::vector<std::uint8_t>{0x81, 0, 0xA5});
  w.trigger("Undo");
  CHECK(data(rom).empty());
  w.trigger("Redo");
  CHECK(data(rom).size() == 3);
  w.inDialog([](DataDialog &dialog) { dialog.reject(); });
  w.trigger("Edit data...");
  CHECK(data(rom).size() == 3);

  const ItemId source = w.drop("sequencer", {24, 0});
  CHECK(data(source).size() == 8);
  w.inDialog([](DataDialog &dialog) {
    dialog.findChild<QSpinBox *>()->setValue(3);
    CHECK(dialog.bytes() == std::vector<std::uint8_t>{1, 2, 4});
    for (QLineEdit *edit : dialog.findChildren<QLineEdit *>())
      if (edit->accessibleName() == "Text") edit->setText("Hi!");
    for (QPushButton *button : dialog.findChildren<QPushButton *>())
      if (button->text().contains("Fill")) button->click();
    dialog.accept();
  });
  QTest::mouseDClick(w.canvas, Qt::LeftButton, {}, w.at({24, 0}));
  CHECK(QTest::qWaitFor([&] { return data(source) == std::vector<std::uint8_t>{'H', 'i', '!'}; }, 3000));

  // Nothing to edit in a gate.
  const ItemId gate = w.drop("and", {0, 20});
  w.window.editSelectedData();
  CHECK(data(gate).empty());
}

TEST_CASE("the examples with instruments do what they say", "[instruments-ui]") {
  Lab w;
  const auto period = [&] { for (int i = 0; i < 10; ++i) w.sim.advance(0.1); };

  w.open("Digits from a ROM");
  const ItemId keys = w.typed("hexkey"), digit = w.typed("segdisplay");
  const int lit[16] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x77, 0x7C, 0x39, 0x5E, 0x79, 0x71};
  for (int key = 15; key >= 0; --key) {
    CAPTURE(key);
    w.clickKey(keys, key);
    w.settle();
    CHECK(w.pins(digit, 0, 7) == lit[key]);
    if (key == 5) w.screenshot("rom");
  }

  w.open("Letters one by one");
  const ItemId display = w.typed("asciidisplay");
  w.settle();
  std::string text;
  for (int i = 0; i < 12; ++i) {
    text += static_cast<char>(w.pins(display, 0, 7));
    if (i == 1) w.screenshot("letters");
    period();
  }
  CHECK(text == "HELLO HELLO ");

  w.open("Traffic light");
  w.settle();
  std::string lights;
  for (int i = 0; i < 9; ++i) {
    lights += static_cast<char>('0' + w.pins(w.typed("stoplight"), 0, 3));
    if (i == 3) w.screenshot("traffic");
    period();
  }
  CHECK(lights == "111344421");

  w.open("Open collector");
  std::vector<ItemId> switches;
  for (const auto &[id, c] : w.doc().components)
    if (c.type == "switch") switches.push_back(id);
  REQUIRE(switches.size() == 2);
  for (const Logic expected : {L1, L0, L0, L0}) { // none, A, both, B
    w.settle();
    CHECK(w.sim.pinValue(w.typed("led"), 0) == expected);
    static int step = 0;
    w.sim.toggle(switches[static_cast<std::size_t>(step++ % 2)]);
  }
}

TEST_CASE("every new part can be placed and drawn", "[instruments-ui]") {
  Lab w;
  const char *const parts[] = {"hexkey", "pulser", "sequencer", "rom", "ram", "asciidisplay", "stoplight", "logicdisplay", "pullup", "pulldown", "tristaten",
                               "andoc", "nandoc", "notoc", "xoroc", "xnoroc", "anddm", "ordm", "nanddm", "nordm", "notdm", "74245", "74181", "4094"};
  int i = 0;
  for (const char *part : parts) {
    w.view.resetZoom();
    w.view.centerOn(QPointF(18 * (i % 6), 28 * (i / 6)) * kGrid);
    w.drop(part, {18 * (i % 6), 28 * (i / 6)});
    ++i;
  }
  CHECK(w.doc().components.size() == std::size(parts));
  w.window.scene().clearSelection();
  w.trigger("Fit circuit");
  w.settle();
  w.screenshot("new_parts");
  for (int row = 0; row < 4; ++row)
    for (int half = 0; half < 2; ++half) { // large enough to read
      w.view.resetTransform();
      w.view.scale(1.5, 1.5);
      w.view.centerOn(QPointF(18 + 54 * half, 28 * row) * kGrid);
      w.screenshot(QString("part_%1_%2").arg(row).arg(half).toLatin1().constData());
    }
  const ItemId ram = w.typed("ram");
  CHECK(w.sim.pinValue(ram, 0) != L1); // no contents that nobody wrote
  CHECK(w.sim.pinValue(w.typed("pullup"), 0) == L1);
  CHECK(w.sim.pinValue(w.typed("pulldown"), 0) == L0);
  CHECK(w.sim.pinValue(w.typed("notdm"), 1) == LX);
}
