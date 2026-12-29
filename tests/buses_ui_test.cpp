// SPDX-License-Identifier: GPL-3.0-or-later
// Serial ports, SPI and more pins in the real window, and what goes over the wires.
#include "analog/part_type.h"
#include "symbols.h"
#include "ui_lab.h"

#include <QTabWidget>

#include <algorithm>

using namespace test_ui;
using Problem = Simulation::Problem;

namespace {

void showTalks(Lab &w) {
  w.window.board().findChild<QTabWidget *>()->setCurrentIndex(1);
  QApplication::processEvents();
}

} // namespace

TEST_CASE("the air quality comes over two serial ports", "[buses-ui]") {
  Lab w;
  w.open("Air quality");
  w.checkNoClashes();
  w.run(1.5);
  CHECK(w.sim.problem() == Problem::None);
  CHECK(w.monitor().contains("good"));
  w.sim.chooseNumber(w.find("mhz19"), 60);
  w.sim.chooseNumber(w.find("pms5003"), 50);
  w.run(2.2);
  CHECK(w.monitor().contains("open a window!"));
  CHECK(w.monitor().contains("too much dust!"));
  CHECK(w.sim.programNotes(w.find("esp32")).empty());
  CHECK(w.talks().isEmpty()); // nobody looks at it
  showTalks(w);
  CHECK(w.talks().contains("Serial1    \u2192 FF 01 85 00 00 00 00 00 7A"));
  CHECK(w.talks().contains("Serial2    \u2190 42 4D 00 1C"));
  w.screenshot("buses_air");
}

TEST_CASE("one board sets the light of another", "[buses-ui]") {
  Lab w;
  w.open("Two boards talk");
  w.checkNoClashes();
  const ItemId sender = w.find("esp32", "Sender"), receiver = w.find("esp32", "Receiver");
  w.sim.chooseNumber(w.find("potentiometer", "Knob"), 25);
  w.run(1.5);
  CHECK(w.sim.program(sender)->output.find("The other board says: 25 % it is\r\n") != std::string::npos);
  CHECK(w.sim.program(receiver)->light > 0.2);
  CHECK(w.sim.program(receiver)->light < 0.3);
  CHECK(w.sim.programNotes(sender).empty());
  CHECK(w.sim.programNotes(receiver).empty());
  showTalks(w);
  CHECK(w.talks().contains("\\r\\n\""));
  w.screenshot("buses_boards");
}

TEST_CASE("the oven keeps its temperature", "[buses-ui]") {
  Lab w;
  w.open("Oven with a thermocouple");
  w.checkNoClashes();
  const ItemId probe = w.find("max6675"), board = w.find("esp32");
  w.sim.chooseNumber(probe, 10);
  w.run(1.5);
  CHECK(w.monitor().contains("heater on"));
  CHECK(w.sim.program(board)->light > 0.9);
  w.sim.chooseNumber(probe, 50);
  w.run(1.5);
  CHECK(w.monitor().endsWith("heater off\n"));
  CHECK(w.sim.program(board)->light < 0.1);
  CHECK(w.sim.programNotes(board).empty());
  w.screenshot("buses_oven");
}

TEST_CASE("three knobs are read over SPI", "[buses-ui]") {
  Lab w;
  w.open("Three knobs on SPI");
  w.checkNoClashes();
  w.run(0.6);
  CHECK(w.sim.problem() == Problem::None);
  CHECK(w.monitor().startsWith("CH0  512 ############\nCH1  512 ############\nCH2  512 ############\n"));
  w.sim.chooseNumber(w.find("potentiometer", "B"), 0);
  w.run(1.1);
  CHECK(w.monitor().contains("CH0  512 ############\nCH1 1023 #########################\nCH2  512 ############\n"));
  showTalks(w);
  CHECK(w.talks().contains("SPI        \u2192 01 80 00  \u2190 00 02 00"));
  w.screenshot("buses_knobs");
}

TEST_CASE("the light runs over two wires, and back", "[buses-ui]") {
  Lab w;
  w.open("Running light with a PCF8574");
  w.checkNoClashes();
  const ItemId chip = w.find("pcf8574");
  const auto next = [&] {
    showTalks(w);
    const QStringList all = w.talks().split('\n', Qt::SkipEmptyParts);
    std::vector<QString> written;
    for (const QString &line : all)
      if (line.contains("0x20  \u2192")) written.push_back(line.section("\u2192 ", 1).trimmed());
    return written;
  };
  w.run(1.4);
  auto lights = next();
  REQUIRE(lights.size() >= 5);
  CHECK((lights[lights.size() - 2] == "FE" ? "FD" : lights[lights.size() - 2] == "FD" ? "FB" : lights[lights.size() - 2] == "FB" ? "F7" : "FE") == lights.back());
  CHECK(w.sim.hasPower(chip) == true);
  CHECK(w.sim.programNotes(w.find("esp32")).empty());
  w.screenshot("buses_pins");
}

TEST_CASE("two equal sensors take turns", "[buses-ui]") {
  Lab w;
  w.open("Two equal sensors");
  w.checkNoClashes();
  w.sim.chooseNumber(w.find("aht20", "Inside"), 50);
  w.sim.chooseNumber(w.find("aht20", "Outside"), 25);
  w.run(2.5);
  CHECK(w.monitor().contains("Inside 20.0 C, outside 0.0 C\n"));
  CHECK(w.sim.programNotes(w.find("esp32")).empty());
  w.screenshot("buses_equal");
}

TEST_CASE("the lock opens with its code", "[buses-ui]") {
  Lab w;
  w.open("Code lock");
  w.checkNoClashes();
  const ItemId keys = w.find("mpr121"), board = w.find("esp32");
  const Point at = w.doc().components.at(keys).position;
  const auto touch = [&](int key) { // a click on its picture
    w.click({at.x + key % 3, at.y - 2 + 2 * (key / 3) - key / 3});
    w.run(0.1);
  };
  w.run(0.3);
  touch(3), touch(1);
  CHECK(w.sim.program(board)->light < 0.1);
  touch(4);
  w.run(0.1);
  CHECK(w.monitor() == "Key 3\nKey 1\nKey 4\nOpen!\n");
  CHECK(w.sim.program(board)->light > 0.9);
  w.screenshot("buses_lock");
  touch(4); // once more: the finger goes away
  CHECK(w.sim.number(keys) == 0u);
}

TEST_CASE("a message that nobody answers is marked", "[buses-ui]") {
  Lab w;
  w.open("Search the I\u00B2C bus");
  showTalks(w);
  w.run(0.5);
  CHECK(w.talks().contains("I\u00B2C  0x24  \u2717 no answer\n"));
  CHECK(w.talks().contains("I\u00B2C  0x23  \u2713\n"));
}

TEST_CASE("every module can be looked at", "[buses-ui]") {
  Lab w;
  int column = 0, row = 0;
  for (const Symbol &symbol : symbols()) {
    const std::string group = symbol.category;
    const bool high = group == "Converters, meters, more pins";
    if (group != "Climate and air sensors" && group != "Light, colour and gestures" && group != "Distance, position and motion" && group != "Weight, turning, flow, wind, rain" && !high) continue;
    CAPTURE(symbol.type);
    CHECK(analog::findPartType(symbol.type));
    const auto pins = symbol.pins({});
    CHECK(pins.size() == analog::findPartType(symbol.type)->pins);
    for (std::size_t i = 0; i < pins.size(); ++i)
      for (std::size_t k = 0; k < i; ++k) CHECK(pins[i].position != pins[k].position);
    if (high && row < 100) column = 0, row = 100;
    w.drop(symbol.type, {14 * column, row == 100 ? 55 : 14 * row});
    if (++column == 11) column = 0, ++row;
  }
  w.trigger("Fit circuit");
  w.window.resize(1700, 1100);
  QApplication::processEvents();
  w.trigger("Fit circuit");
  w.screenshot("buses_modules");
  w.trigger("Dark");
  w.screenshot("buses_modules_dark");
  w.trigger("Light");
}
