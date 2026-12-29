// SPDX-License-Identifier: GPL-3.0-or-later
// Boards with a program in the real window.
#include "board_panel.h"
#include "devices/files.h"
#include "examples.h"
#include "items.h"
#include "ui_window.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>

#include <cmath>

using namespace test_ui;
using Catch::Matchers::WithinAbs;
using Problem = Simulation::Problem;

namespace {

struct Lab : Window {
  Simulation &sim = window.simulation();
  QTemporaryDir folder;

  Lab() { sim.setRunning(false); } // the tests move time themselves
  void open(const char *name) {
    for (const Example &example : examples())
      if (std::string(example.name) == name) {
        window.openExample(example);
        QApplication::processEvents();
        sim.setRunning(false);
        return;
      }
    FAIL("no example " << name);
  }
  ItemId find(const std::string &type, const std::string &label = "") {
    for (const auto &[id, c] : doc().components)
      if (c.type == type && c.label == label) return id;
    throw std::runtime_error("no " + type);
  }
  void run(double seconds) { // on the wall
    for (int frames = static_cast<int>(std::lround(seconds * 50)); frames > 0; --frames) sim.advance(0.02);
  }
  QString write(const char *name, const QByteArray &text) {
    const QString path = folder.filePath(name);
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(text);
    return path;
  }
  QString monitor() { return window.board().findChild<QPlainTextEdit *>("serial")->toPlainText(); }
  bool says(const QString &text) {
    const auto labels = window.board().findChildren<QLabel *>();
    return std::any_of(labels.begin(), labels.end(), [&](const QLabel *l) { return l->isVisible() && l->text().contains(text); });
  }
  std::string chosen(ItemId id) {
    std::string text;
    bool moved = false;
    double turn = 0;
    std::vector<double> currents;
    sim.describe(id, text, moved, turn, currents);
    return text;
  }
};

} // namespace

TEST_CASE("the example Blink blinks", "[boards-ui]") {
  Lab w;
  w.open("Blink");
  w.checkNoClashes();
  const ItemId led = w.find("lightdiode", "LED"), board = w.find("esp32");
  int right = 0;
  for (int i = 0; i < 200; ++i) { // four seconds
    w.sim.advance(0.02);
    const double phase = std::fmod(w.sim.analogTime(), 1.0);
    const bool on = w.sim.load(led) > 0.1;
    right += on == (phase < 0.5) ? 1 : 0;
    CHECK((w.sim.program(board)->light > 0.5) == on);
    if (i == 110) w.screenshot("board_blink");
  }
  CHECK(right >= 190); // the frames in which it changes can be either
  CHECK(w.sim.problem() == Problem::None);
  CHECK(w.monitor().startsWith("on\noff\non\noff\n"));
  CHECK_THAT(w.sim.analogTime(), WithinAbs(4, 1e-6));

  w.trigger("Reset");
  CHECK(w.sim.analogTime() == 0);
  w.run(0.1);
  CHECK(w.monitor() == "on\n");
  w.trigger("Step");
  CHECK_THAT(w.sim.analogTime(), WithinAbs(0.12, 1e-6));
}

TEST_CASE("the example with a button turns the LED on and off", "[boards-ui]") {
  Lab w;
  w.open("Button and LED");
  w.checkNoClashes();
  const ItemId led = w.find("lightdiode", "LED"), button = w.find("pushcontact", "Button");
  w.run(0.2);
  CHECK(w.sim.load(led) < 1e-3);
  for (const bool on : {true, false, true}) {
    w.sim.pressButton(button);
    w.run(0.1);
    CHECK((w.sim.load(led) > 0.1) == on);
    w.sim.releaseButton(button);
    w.run(0.1);
    CHECK((w.sim.load(led) > 0.1) == on);
  }
  CHECK(w.monitor() == "LED on\nLED off\nLED on\n");
  CHECK(w.sim.analogTime() > 0.7); // a click does not start the circuit again
  w.screenshot("board_button");
}

TEST_CASE("the example with a potentiometer measures it", "[boards-ui]") {
  Lab w;
  w.open("Potentiometer and LED");
  w.checkNoClashes();
  const ItemId led = w.find("lightdiode", "LED"), knob = w.find("potentiometer", "Knob");
  const auto bright = [&](unsigned position) {
    w.sim.chooseNumber(knob, position);
    w.run(0.5);
    CHECK(w.sim.problem() == Problem::None);
    double sum = 0;
    for (int i = 0; i < 10; ++i) w.run(0.02), sum += w.sim.load(led);
    return sum / 10;
  };
  const double full = std::max(bright(0), bright(100)), half = bright(50);
  CHECK(std::min(bright(0), bright(100)) < 1e-3);
  CHECK(full > 0.1);
  CHECK_THAT(half / full, WithinAbs(0.5, 0.03));
  bright(50);
  CHECK((w.monitor().contains("2047 = 1.65 V") || w.monitor().contains("2048 = 1.65 V")));
  w.screenshot("board_potentiometer");
}

TEST_CASE("the example with two tasks blinks as fast as the potentiometer says", "[boards-ui]") {
  Lab w;
  w.open("Two tasks and a queue");
  w.checkNoClashes();
  const ItemId led = w.find("lightdiode", "LED"), knob = w.find("potentiometer", "Knob");
  const auto changes = [&](unsigned position) { // in two seconds
    w.sim.chooseNumber(knob, position);
    w.run(1.1);
    int count = 0;
    bool was = w.sim.load(led) > 0.05;
    for (int i = 0; i < 100; ++i) {
      w.run(0.02);
      const bool is = w.sim.load(led) > 0.05;
      count += is != was, was = is;
    }
    CHECK(w.sim.problem() == Problem::None);
    return count;
  };
  const int a = changes(0), b = changes(100);
  CHECK(std::max(a, b) >= 35); // 50 ms
  CHECK(std::min(a, b) <= 2);  // a second
  CHECK(std::min(a, b) >= 1);
  CHECK(w.monitor().contains("The pause is 1000 ms now"));
  CHECK(w.monitor().contains("The pause is 50 ms now"));
  w.screenshot("board_tasks");
}

TEST_CASE("a program file is chosen, watched and saved with the project", "[boards-ui]") {
  Lab w;
  const ItemId board = w.drop("esp32", {0, 0});
  w.key(Qt::Key_Escape);
  CHECK(w.chosen(board) == "no program");
  const QString path = w.write("first.ino", "\xEF\xBB\xBFvoid setup() { Serial.begin(115200); Serial.print(\"one \"); }\nvoid loop() { }");
  REQUIRE(w.window.useProgram(board, path));
  CHECK(w.chosen(board) == "first.ino");
  CHECK(w.window.findChild<QDockWidget *>("board")->isVisible());
  w.run(0.1);
  CHECK(w.monitor() == "one ");
  CHECK(w.says("Program: first.ino"));

  // Saved in the other program: it starts again without a click, and without an undo step.
  const int steps = w.window.editor().undoStack().count();
  w.write("first.ino", "void setup() { Serial.begin(115200); Serial.print(\"two \"); }\nvoid loop() { }");
  REQUIRE(QTest::qWaitFor([&] { return w.sim.program(board)->text.find("two") != std::string::npos; }, 10000));
  w.run(0.1);
  CHECK(w.monitor() == "two ");
  CHECK(w.window.editor().undoStack().count() == steps);

  // A mistake is shown with its line, and the correction starts the program.
  w.write("first.ino", "void setup() {\n  pinMode(2, OUTPUT)\n}\nvoid loop() { }");
  w.window.programFiles().readAll();
  CHECK(w.says("Line"));
  CHECK(w.says("does not start"));
  CHECK(w.chosen(board).starts_with("error, line "));
  w.screenshot("board_mistake");
  w.write("first.ino", "void setup() { Serial.begin(115200); Serial.print(\"three \"); }\nvoid loop() { }");
  w.window.programFiles().readAll();
  w.run(0.1);
  CHECK(w.monitor() == "three ");
  CHECK_FALSE(w.says("Line"));

  // The project names the file beside it without the folder, and keeps the newest text.
  const QString project = w.folder.filePath("lab.circuit");
  REQUIRE(w.window.saveFile(project));
  QFile saved(project);
  REQUIRE(saved.open(QIODevice::ReadOnly));
  const QByteArray json = saved.readAll();
  CHECK(json.contains("\"codeFile\": \"first.ino\""));
  CHECK(json.contains("three"));
  saved.close();

  // It opens with the file as it is then, or without the file.
  w.write("first.ino", "void setup() { Serial.begin(115200); Serial.print(\"four \"); }\nvoid loop() { }");
  REQUIRE(w.window.openFile(project));
  w.sim.setRunning(false);
  w.run(0.1);
  CHECK(w.monitor() == "four ");
  REQUIRE(QFile::remove(path));
  REQUIRE(w.window.openFile(project));
  w.sim.setRunning(false);
  w.run(0.1);
  CHECK(w.monitor() == "three ");
  CHECK(w.says("cannot be read"));
}

TEST_CASE("undo takes back the choice of a program", "[boards-ui]") {
  Lab w;
  const ItemId board = w.drop("esp32", {0, 0});
  const QString first = w.write("a.ino", "void setup() { }\nvoid loop() { }"), second = w.write("b.ino", "void setup() { }\nvoid loop() { delay(1); }");
  REQUIRE(w.window.useProgram(board, first));
  REQUIRE(w.window.useProgram(board, second));
  CHECK(w.chosen(board) == "b.ino");
  w.write("a.ino", "void setup() { }\nvoid loop() { delay(7); }"); // while it is not used
  w.trigger("Undo");
  CHECK(w.chosen(board) == "a.ino");
  CHECK(w.sim.program(board)->text.find("delay(7)") != std::string::npos);
  w.trigger("Undo");
  CHECK(w.chosen(board) == "no program");
  w.trigger("Redo");
  CHECK(w.chosen(board) == "a.ino");
}

TEST_CASE("only programs of this computer are read", "[boards-ui]") {
  Lab w;
  const QString text = w.write("notes.txt", "secret");
  CHECK_FALSE(ProgramFiles::usable(text));
  CHECK_FALSE(ProgramFiles::usable("//server/share/a.ino"));
  CHECK_FALSE(ProgramFiles::usable("\\\\server\\share\\a.ino"));
  CHECK_FALSE(ProgramFiles::usable("a.ino"));
  QString why;
  CHECK_FALSE(ProgramFiles::read(text, &why));
  CHECK_FALSE(why.isEmpty());
  CHECK_FALSE(ProgramFiles::read(w.folder.filePath("missing.ino"), &why));
  CHECK_FALSE(ProgramFiles::read(w.write("large.ino", QByteArray(600'000, ' ')), &why));

  // A project cannot make the program look at other files.
  io::Document doc;
  for (const char *path : {"notes.txt", "//server/share/a.ino", "\\\\server\\share\\a.ino", "../../x.exe", "sub/a.ino"})
    doc.components[doc.nextId++] = {.type = "esp32", .position = {}, .codeFile = path};
  ProgramFiles::makeAbsolute(doc, w.folder.filePath("p.circuit"));
  for (ItemId id = 1; id <= 4; ++id) CHECK(doc.components[id].codeFile.empty());
  CHECK(QString::fromStdString(doc.components[5].codeFile) == QDir::cleanPath(w.folder.filePath("sub/a.ino")));
  ProgramFiles::makeRelative(doc, w.folder.filePath("p.circuit"));
  CHECK(doc.components[5].codeFile == "sub/a.ino");
}

TEST_CASE("the panel opens the file at the line of a mistake", "[boards-ui]") {
  if (ProgramFiles::findVisualStudioCode().isEmpty()) SKIP("Visual Studio Code is not installed");
  Lab w;
  QStringList last;
  w.window.programFiles().start = [&](const QString &, const QStringList &arguments) {
    last = arguments;
    return true;
  };
  const ItemId board = w.drop("esp32", {0, 0});
  const QString path = w.write("a.ino", "void setup() { }\nvoid loop() {\n  digitalWrit(2, HIGH);\n}");
  REQUIRE(w.window.useProgram(board, path));
  emit w.window.board().openRequested(board, 3);
  CHECK(last == QStringList{"--goto", QDir::toNativeSeparators(path) + ":3"});
  emit w.window.board().openRequested(board, 0);
  CHECK(last == QStringList{QDir::toNativeSeparators(path)});
}

TEST_CASE("text for the board, several boards, and too much voltage", "[boards-ui]") {
  Lab w;
  const ItemId first = w.drop("esp32", {-12, 0}), second = w.drop("esp32", {12, 0});
  REQUIRE(w.window.useProgram(first, w.write("a.ino", "void setup() { Serial.begin(115200); }\nvoid loop() { if (Serial.available()) Serial.println(Serial.readStringUntil('\\n').toInt() * 2); }")));
  REQUIRE(w.window.useProgram(second, w.write("b.ino", "void setup() { Serial.begin(115200); Serial.println(\"b\"); }\nvoid loop() { }")));
  w.run(0.1);
  CHECK(w.monitor() == "b\n");
  w.window.board().showBoard(first);
  CHECK(w.monitor().isEmpty());
  auto *line = w.window.board().findChild<QLineEdit *>();
  QTest::keyClicks(line, "21");
  QTest::keyClick(line, Qt::Key_Return);
  w.run(0.1);
  CHECK(w.monitor() == "42\n");
  CHECK(line->text().isEmpty());
  CHECK(w.window.board().findChild<QComboBox *>()->count() == 2);
  w.window.board().showBoard(second);
  CHECK(w.monitor() == "b\n");

  // 5 V at a pin that stands 3.3 V.
  io::Document doc = w.doc();
  const ItemId source = edit::addComponent(doc, "vsource", {40, 0}), ground = edit::addComponent(doc, "ground", {40, 20});
  doc.components[source].values = {5};
  const auto wire = [&](WireEnd a, WireEnd b) { edit::addWire(doc, a, b, edit::route(doc, edit::routeEnd(doc, a), edit::routeEnd(doc, b))); };
  wire(WireEnd::ofPin(source, 0), WireEnd::ofPin(second, 25));
  wire(WireEnd::ofPin(source, 1), WireEnd::ofPin(ground, 0));
  w.window.editor().apply("5 V", doc);
  w.run(0.1);
  CHECK(w.sim.problem() == Problem::BoardOverload);
  CHECK(w.sim.faulty(second));
  CHECK_FALSE(w.sim.faulty(first));
  w.screenshot("board_overload");
}

TEST_CASE("each board can be placed and shows its LED", "[boards-ui]") {
  Lab w;
  w.sim.setRunning(false);
  int x = -60;
  for (const char *type : {"esp32", "esp32s3", "esp32c3", "esp32c3mini", "esp32c6", "esp32s2"}) {
    CAPTURE(type);
    const ItemId board = w.drop(type, {x, 0});
    x += 24;
    w.sim.setProgramText(board, "void setup() { pinMode(LED_BUILTIN, OUTPUT); digitalWrite(LED_BUILTIN, LOW); }\nvoid loop() { delay(50); digitalWrite(LED_BUILTIN, HIGH); }");
    REQUIRE(w.sim.program(board)->translated);
    const bool small = std::string(type) == "esp32c3mini"; // its LED lights while the pin is LOW
    w.sim.advance(0.02);
    CHECK((w.sim.program(board)->light > 0.3) == small);
    w.run(0.1);
    w.sim.advance(0.02);
    CHECK((w.sim.program(board)->light > 0.3) == !small);
    const bool plain = small || std::string(type) == "esp32";
    CHECK(w.sim.program(board)->color.has_value() == !plain);
    if (plain) continue;
    w.sim.setProgramText(board, "void setup() { rgbLedWrite(RGB_BUILTIN, 0, 100, 50); }\nvoid loop() { }");
    w.run(0.1);
    CHECK(w.sim.program(board)->color == std::optional<QRgb>(qRgb(0, 255, 128)));
  }
  w.trigger("Fit circuit");
  w.screenshot("boards_all");
  CHECK(w.sim.problem() == Problem::None);
}

TEST_CASE("a program with several files is watched and saved with the project", "[boards-ui]") {
  Lab w;
  const ItemId board = w.drop("esp32", {0, 0});
  w.key(Qt::Key_Escape);
  REQUIRE(QDir(w.folder.path()).mkpath("lab/src"));
  w.write("lab/pins.h", "#define WORD \"one \"\n");
  w.write("lab/src/show.h", "#include \"../../secret.h\"\n#include \"more.h\"\nvoid show(const char *s);\n");
  w.write("lab/src/show.cpp", "#include \"show.h\"\nvoid show(const char *s) { Serial.print(s); }\n");
  w.write("lab/src/more.h", "\n");
  w.write("lab/other.h", "this is not used");
  w.write("secret.h", "outside of the folder");
  const QString path = w.write("lab/main.ino", "#include \"pins.h\"\n#include \"src/show.h\"\nvoid setup() { Serial.begin(115200); show(WORD); }\nvoid loop() { }");
  REQUIRE(w.window.useProgram(board, path));
  const auto names = [&] {
    std::string all;
    for (const auto &[name, text] : w.sim.program(board)->more) all += name + " ";
    return all;
  };
  CHECK(names() == "pins.h src/more.h src/show.cpp src/show.h ");
  CHECK(w.says("../../secret.h was not found"));
  CHECK(w.says("src/show.h, line 1"));

  w.write("lab/src/show.h", "#include \"more.h\"\nvoid show(const char *s);\n");
  w.window.programFiles().readAll();
  w.run(0.1);
  CHECK(w.monitor() == "one ");

  // A change of any of them starts it again.
  w.write("lab/pins.h", "#define WORD \"two \"\n");
  REQUIRE(QTest::qWaitFor([&] { return w.sim.program(board)->more.at("pins.h").find("two") != std::string::npos; }, 10000));
  w.run(0.1);
  CHECK(w.monitor() == "two ");

  // The project has all of them, so it runs without the folder.
  const QString project = w.folder.filePath("lab.circuit");
  REQUIRE(w.window.saveFile(project));
  REQUIRE(QDir(w.folder.filePath("lab")).removeRecursively());
  REQUIRE(w.window.openFile(project));
  w.sim.setRunning(false);
  w.run(0.1);
  CHECK(w.monitor() == "two ");
  CHECK(names() == "pins.h src/more.h src/show.cpp src/show.h ");
}

TEST_CASE("the tabs of the Arduino IDE belong to a program in a folder of its name", "[boards-ui]") {
  Lab w;
  REQUIRE(QDir(w.folder.path()).mkpath("car"));
  const std::string main = "void setup() { drive(); }\nvoid loop() { }";
  w.write("car/motor.ino", "void drive() { }");
  CHECK(ProgramFiles::readMore(w.write("car/car.ino", main.c_str()), main).contains("motor.ino"));
  CHECK(ProgramFiles::readMore(w.write("car/test.ino", main.c_str()), main).empty()); // another program beside it
}

TEST_CASE("what a board keeps is in the project, and an undo brings it back", "[boards-ui]") {
  Lab w;
  const ItemId board = w.drop("esp32", {0, 0});
  w.sim.setProgramText(board, "#include <Preferences.h>\nPreferences p;\nvoid setup() { Serial.begin(115200); p.begin(\"app\"); int n = p.getInt(\"n\"); p.putInt(\"n\", n + 1); Serial.println(n); }\nvoid loop() { delay(100); }");
  const auto starts = [&] {
    w.run(0.1);
    return w.sim.program(board)->output;
  };
  CHECK(starts() == "0\r\n");
  w.sim.reset();
  CHECK(starts() == "1\r\n");
  const QString path = w.folder.filePath("kept.circuit");
  REQUIRE(w.window.saveFile(path));
  REQUIRE(w.window.openFile(path));
  w.sim.setRunning(false);
  CHECK(starts() == "2\r\n");
  w.window.editor().apply("Delete", {});
  w.sim.reset();
  w.trigger("Undo");
  CHECK(starts() == "3\r\n");
  w.sim.erase(board);
  w.sim.reset();
  CHECK(starts() == "0\r\n");
}

TEST_CASE("stored data shows files and values, and erases them after a question", "[boards-ui]") {
  Lab w;
  w.window.resize(1200, 800);
  const ItemId board = w.drop("esp32", {0, 0}), card = w.drop("sdcard", {40, 0});
  auto *tabs = w.window.board().findChild<QTabWidget *>();
  tabs->setCurrentIndex(2);
  for (QWidget *dock = w.window.board().parentWidget(); dock; dock = dock->parentWidget())
    if (qobject_cast<QDockWidget *>(dock)) dock->show(), dock->raise();
  devices::Files files;
  files.makeFolder("/data");
  files.create("/data/log.txt");
  const std::string text = "12:00 21.5\n";
  files.write("/data/log.txt", 0, std::vector<std::uint8_t>(text.begin(), text.end()));
  io::Document next = w.doc();
  next.components[card].memory = files.bytes();
  w.window.editor().apply("Card", next);
  w.sim.setProgramText(board, "#include <Preferences.h>\nPreferences p;\nvoid setup() { p.begin(\"app\"); p.putInt(\"n\", -7); p.putString(\"name\", \"lamp\"); }\nvoid loop() { delay(100); }");
  w.run(0.1);
  QTest::qWait(300);
  w.run(0.1);
  auto *all = w.window.board().findChild<QTreeWidget *>("stored");
  REQUIRE(all->isVisible());
  QStringList names;
  for (QTreeWidgetItemIterator i(all); *i; ++i) names << (*i)->text(0) + '=' + (*i)->text(1);
  CHECK(names.join(' ').toStdString() == "ESP32 board=4 of 504 places app= n=-7 name=\"lamp\" SD card=43 bytes data/= log.txt=11 bytes");
  all->setCurrentItem(all->findItems("log.txt", Qt::MatchRecursive | Qt::MatchExactly).at(0));
  CHECK(w.window.board().findChild<QPlainTextEdit *>("content")->toPlainText().toStdString() == text);
  w.screenshot("stored-data");
  for (const auto answer : {QMessageBox::No, QMessageBox::Yes}) {
    QTimer::singleShot(0, [answer] { qobject_cast<QMessageBox *>(QApplication::activeModalWidget())->button(answer)->click(); });
    w.window.board().findChild<QPushButton *>("erase")->click();
    CHECK(w.sim.memory(card).empty() == (answer == QMessageBox::Yes));
  }
  CHECK_FALSE(w.sim.memory(board).empty());
}

TEST_CASE("a key of the key pad is held by the mouse, and an LCD with sixteen wires shows it", "[boards-ui]") {
  Lab w;
  w.window.resize(1300, 1000);
  const ItemId pad = w.drop("keypad", {-26, 0});
  w.drop("lcd1602p", {0, 0});
  w.sim.advance(0.02);
  w.window.scene().select({});
  w.view.fitCircuit();
  const QPoint key = w.at({-26 + 2, -5}); // of the first row, the third one
  QTest::mousePress(w.view.viewport(), Qt::LeftButton, {}, key);
  w.sim.advance(0.02);
  CHECK(w.sim.numbers(pad) == std::vector<unsigned>{1u << 2});
  w.screenshot("lcd-and-keys");
  QTest::mouseRelease(w.view.viewport(), Qt::LeftButton, {}, key);
  w.sim.advance(0.02);
  CHECK(w.sim.numbers(pad).empty());
}

TEST_CASE("a strip and a ring of LEDs show their colours", "[boards-ui]") {
  Lab w;
  w.window.resize(1300, 1000);
  const ItemId board = w.drop("esp32", {0, 22}), strip = w.drop("ws2812strip", {-16, -4}), ring = w.drop("ws2812ring", {16, -4});
  const auto pins = io::findBoard("esp32")->pins;
  const auto pin = static_cast<std::uint32_t>(std::find(pins.begin(), pins.end(), 4) - pins.begin());
  io::Document doc = w.doc();
  const auto wire = [&](WireEnd a, WireEnd b) { edit::addWire(doc, a, b, edit::route(doc, edit::routeEnd(doc, a), edit::routeEnd(doc, b))); };
  for (const ItemId part : {strip, ring}) {
    wire(WireEnd::ofPin(board, 14), WireEnd::ofPin(part, 0));
    wire(WireEnd::ofPin(board, 13), WireEnd::ofPin(part, 1));
  }
  wire(WireEnd::ofPin(board, pin), WireEnd::ofPin(strip, 2));
  wire(WireEnd::ofPin(strip, 3), WireEnd::ofPin(ring, 2));
  w.window.editor().apply("wires", doc);
  w.sim.setProgramText(board, "#include <FastLED.h>\nCRGB leds[24];\nvoid setup() { FastLED.addLeds<WS2812B, 4, GRB>(leds, 24); fill_rainbow(leds, 24, 0, 11); leds[3] = CRGB::Black; leds[5] = CRGB(8, 0, 0); FastLED.show(); }\nvoid loop() { delay(10); }");
  REQUIRE(w.sim.program(board)->translated);
  w.run(0.1);
  w.window.scene().select({});
  w.view.fitCircuit();
  w.screenshot("led-strips");
  const auto lit = w.sim.picture(ring);
  REQUIRE(lit);
  CHECK(std::none_of(lit->colours.begin(), lit->colours.end(), [](std::uint32_t c) { return c == 0; }));
  w.window.board().showBoard(board);
  w.window.board().findChild<QTabWidget *>()->setCurrentIndex(1);
  w.run(0.1);
}
