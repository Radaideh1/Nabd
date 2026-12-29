// SPDX-License-Identifier: GPL-3.0-or-later
// The examples with clocks, storage and the later displays, in the real window.
#include "devices/files.h"
#include "screen.h"
#include "ui_lab.h"

#include <algorithm>
#include <set>

using namespace test_ui;
using Problem = Simulation::Problem;

namespace {

struct Shown : Lab {
  devices::Picture picture(ItemId id) {
    auto p = sim.picture(id);
    REQUIRE(p);
    return *p;
  }
  void press(const char *label, double seconds = 0.1) {
    const ItemId button = find("pushcontact", label);
    sim.pressButton(button);
    run(seconds);
    sim.releaseButton(button);
    run(0.1);
  }
  std::string onCard(const char *name) {
    const auto files = devices::Files::from(sim.memory(find("sdcard")));
    const auto *file = files.find(name);
    std::string text = file ? std::string(file->data.begin(), file->data.end()) : "no file";
    std::erase(text, '\r');
    return text;
  }
  // As a number; places that are off are left out.
  std::string digits(ItemId id) {
    static constexpr int kSegments[] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    std::string text;
    for (const int dot : picture(id).dots) {
      const auto found = std::find(std::begin(kSegments), std::end(kSegments), dot & 0x7F);
      if (found != std::end(kSegments)) text += static_cast<char>('0' + (found - kSegments));
      else if ((dot & 0x7F) != 0) text += '?';
    }
    return text;
  }
  void fine(const char *picture) {
    CHECK(sim.problem() == Problem::None);
    for (const mcu::Message &note : sim.programNotes(find("esp32"))) FAIL_CHECK(note.text);
    screenshot(picture);
  }
};
std::size_t colours(const devices::Picture &p) { return std::set(p.colours.begin(), p.colours.end()).size(); }

} // namespace

TEST_CASE("the weather station writes to its SD card and finds the lines after a reset", "[storage-ui]") {
  Shown w;
  w.open("Weather station with an SD card");
  w.run(5.5);
  CHECK(w.monitor().toStdString() == "A new file begins\n2027-01-01T12:00:00;24.0;50;1015\n2027-01-01T12:00:05;24.0;50;1015\n");
  CHECK(w.onCard("/weather.csv") == "time;celsius;humidity;hPa\n2027-01-01T12:00:00;24.0;50;1015\n2027-01-01T12:00:05;24.0;50;1015\n");
  const auto oled = w.picture(w.find("sh1106"));
  CHECK(std::count(oled.dots.begin(), oled.dots.end(), 1) > 300);
  w.fine("storage_weather");
  w.sim.reset();
  w.sim.setRunning(false);
  w.run(0.5);
  CHECK(w.monitor().contains("2 lines are on the card already\n"));
  CHECK(w.onCard("/weather.csv").size() == 26 + 3 * 33);
}

TEST_CASE("the blinking board keeps its settings", "[storage-ui]") {
  Shown w;
  w.open("Settings that stay");
  w.run(0.2);
  w.press("Button");
  w.press("Button");
  CHECK(w.monitor() == "Start number 1, pause 1000 ms\nPause 500 ms\nPause 200 ms\n");
  w.sim.reset();
  w.sim.setRunning(false);
  w.run(0.2);
  CHECK(w.monitor().endsWith("Start number 2, pause 200 ms\n"));
  w.fine("storage_settings");
}

TEST_CASE("the counter keeps its number in an AT24C32", "[storage-ui]") {
  Shown w;
  w.open("Counter that remembers");
  w.run(0.2);
  const ItemId shown = w.find("max7219digits");
  CHECK(w.digits(shown) == "0");
  for (int i = 0; i < 12; ++i) w.press("Visitor");
  CHECK(w.digits(shown) == "12");
  w.fine("storage_counter");
  w.sim.reset();
  w.sim.setRunning(false);
  w.run(0.2);
  CHECK(w.digits(shown) == "12");
  CHECK(w.monitor().endsWith("We begin with 12\n"));
}

TEST_CASE("the recorder keeps its curve in flash memory", "[storage-ui]") {
  Shown w;
  w.open("Recorder with a flash memory");
  w.run(1);
  const ItemId screen = w.find("ili9341"), knob = w.find("potentiometer", "Knob"), button = w.find("pushcontact", "Record");
  const auto green = [&] {
    const auto p = w.picture(screen);
    return std::count_if(p.colours.begin(), p.colours.end(), [](std::uint32_t c) { return (c >> 8 & 0xFF) > 200 && (c >> 16) < 50 && (c & 0xFF) < 50; });
  };
  CHECK(green() == 0);
  w.sim.pressButton(button);
  w.run(0.3);
  w.sim.releaseButton(button);
  for (const unsigned percent : {80u, 30u, 60u, 10u, 50u}) {
    w.sim.chooseNumber(knob, percent);
    w.run(0.8);
  }
  w.run(1);
  CHECK(w.monitor() == "Saved\n");
  const auto before = green();
  CHECK(before > 240);
  w.fine("storage_recorder");
  w.sim.reset();
  w.sim.setRunning(false);
  w.run(1);
  CHECK(green() == before);
}

TEST_CASE("both clocks show their time", "[storage-ui]") {
  Shown w;
  w.open("Clock with four digits");
  w.run(1);
  const ItemId digits = w.find("tm1637");
  CHECK(w.digits(digits) == "1200");
  w.sim.pressButton(w.find("pushcontact", "Seconds"));
  w.run(2.3);
  CHECK(w.digits(digits) == "0003");
  w.fine("storage_digits");
  w.open("Clock with hands");
  w.run(1);
  const ItemId face = w.find("st7789");
  const auto first = w.picture(face);
  CHECK(colours(first) == 5); // black, white, yellow, red and cyan
  w.fine("storage_hands");
  w.run(1);
  CHECK(w.picture(face) != first);
}

TEST_CASE("the calculator calculates", "[storage-ui]") {
  Shown w;
  w.open("Calculator");
  w.run(0.2);
  const ItemId pad = w.find("keypad"), lcd = w.find("lcd1602p");
  const auto type = [&](const std::string &keys) {
    for (const char key : keys) {
      w.sim.pressKey(pad, static_cast<unsigned>(std::string("123A456B789C*0#D").find(key)) + 1);
      w.run(0.06);
      w.sim.releaseButton(pad);
      w.run(0.06);
    }
    return test::lines(w.picture(lcd));
  };
  CHECK(test::lines(w.picture(lcd)) == "Calculator      |                |");
  CHECK(type("12C") == "12 x            |                |");
  CHECK(type("12#") == "= 144           |144             |");
  w.fine("storage_calculator");
  CHECK(type("7D2#") == "= 3.5000        |3.5000          |");
  CHECK(type("2A3B9#") == "= -4            |-4              |");
  CHECK(type("5D0#") == "5 :             |Not by zero!    |");
  CHECK(type("*") == "                |0               |");
}

TEST_CASE("the bar of the colour display follows the temperature", "[storage-ui]") {
  Shown w;
  w.open("Weather in colours");
  w.run(1);
  const ItemId screen = w.find("st7735"), air = w.find("bme280");
  const auto inBar = [&] { // from the top
    const auto p = w.picture(screen);
    return p.colours.at(static_cast<std::size_t>(130 * p.width + 64));
  };
  const std::uint32_t mild = inBar();
  w.fine("storage_colours");
  w.sim.chooseNumber(air, 90);
  w.run(1);
  CHECK((inBar() >> 16) > (mild >> 16));
  CHECK((inBar() & 0xFF) < (mild & 0xFF));
  w.sim.chooseNumber(air, 0);
  w.run(1);
  CHECK(inBar() == 0);
}

TEST_CASE("text moves, the die rolls and the rainbow runs", "[storage-ui]") {
  Shown w;
  w.open("Moving text");
  w.run(2);
  const auto text = w.picture(w.find("max7219x4"));
  CHECK(std::count_if(text.dots.begin(), text.dots.end(), [](int d) { return d != 0; }) > 20);
  w.fine("storage_text");
  w.run(0.5);
  CHECK(w.picture(w.find("max7219x4")) != text);

  w.open("Electronic die");
  w.run(0.2);
  const auto points = [&] {
    const auto p = w.picture(w.find("max7219"));
    return std::count_if(p.dots.begin(), p.dots.end(), [](int d) { return d != 0; }) / 4;
  };
  CHECK(points() == 1);
  w.press("Roll", 0.5);
  CHECK(w.monitor().toStdString() == "You have a " + std::to_string(points()) + "\n");
  w.fine("storage_die");

  w.open("Rainbow on 24 LEDs");
  w.run(0.5);
  const auto strip = w.picture(w.find("ws2812strip")), ring = w.picture(w.find("ws2812ring"));
  CHECK(colours(strip) == 8);
  CHECK(colours(ring) == 16);
  w.fine("storage_rainbow");
  w.run(0.5);
  CHECK(w.picture(w.find("ws2812ring")) != ring);
}
