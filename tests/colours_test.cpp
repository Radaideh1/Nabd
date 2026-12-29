// SPDX-License-Identifier: GPL-3.0-or-later
// Colour displays on SPI, and the SH1106.
#include "screen.h"
#include "station.h"

#include <catch2/matchers/catch_matchers_string.hpp>

using namespace test;
using Catch::Matchers::ContainsSubstring;
using devices::Picture;

namespace {

// CS 5, DC 2, RST 4, SDA 23, SCK 18
struct Tft : Station {
  std::size_t screen = 0;
  Tft(const char *type, const std::string &before, const std::string &setup, bool light = true, std::uint32_t dc = 6) {
    screen = add(type, {kPlus, 0, 4, 5, dc, 7, 8, light ? kPlus : 0});
    program(before, setup, "delay(100);", {{5, 4}, {4, 5}, {2, 6}, {23, 7}, {18, 8}});
  }
  Picture picture(double seconds = 1.2) {
    run(seconds);
    if (const auto &error = boards.machine(esp)->error()) FAIL("line " << error->line << ": " << error->text);
    const auto p = boards.picture(circuit.analogItems[screen], analog.time());
    REQUIRE(p);
    return *p;
  }
};
std::uint32_t at(const Picture &p, int x, int y) { return p.colours.at(static_cast<std::size_t>(y * p.width + x)); }
struct Model {
  const char *type, *before, *begin;
  int width, height;
};
const Model kModels[] = {{"st7735", "#include <Adafruit_ST7735.h>\nAdafruit_ST7735 t(5, 2, 4);", "t.initR(INITR_BLACKTAB);", 128, 160},
                         {"st7789", "#include <Adafruit_ST7789.h>\nAdafruit_ST7789 t(5, 2, 4);", "t.init(240, 240);", 240, 240},
                         {"ili9341", "#include <Adafruit_ILI9341.h>\nAdafruit_ILI9341 t(5, 2, 4);", "t.begin();", 240, 320}};

} // namespace

TEST_CASE("colours and corners of a TFT in all four directions", "[colours]") {
  for (const Model &m : kModels)
    for (int r = 0; r < 4; ++r) {
      CAPTURE(m.type, r);
      Tft s(m.type, m.before, std::string(m.begin) + " t.setRotation(" + std::to_string(r) + "); t.fillScreen(0x001F); t.drawPixel(0, 0, 0xF800); t.fillRect(t.width() - 2, 0, 9, 1, 0x07E0);");
      const Picture p = s.picture();
      REQUIRE(p.width == m.width);
      REQUIRE(p.height == m.height);
      CHECK(p.lit);
      const int w = m.width - 1, h = m.height - 1;
      const std::pair<int, int> first[] = {{0, 0}, {w, 0}, {w, h}, {0, h}}, second[] = {{w, 0}, {w, h}, {0, h}, {0, 0}}; // clockwise
      CHECK(at(p, first[r].first, first[r].second) == 0xFF0000);
      CHECK(at(p, second[r].first, second[r].second) == 0x00FF00);
      CHECK(std::count(p.colours.begin(), p.colours.end(), 0x0000FFu) == m.width * m.height - 3);
      CHECK(s.notes() == "");
    }
}

TEST_CASE("letters of a TFT are the same as one piece and dot by dot", "[colours]") {
  const Model &m = kModels[0];
  Tft s(m.type, m.before, std::string(m.begin) + " t.fillScreen(0); t.setTextSize(2); t.setCursor(10, 20); t.setTextColor(0xFFFF, 0); t.print(\"A5\"); t.setCursor(10, 60); t.setTextColor(0xFFFF); t.print(\"A5\");");
  const Picture p = s.picture();
  int lit = 0, different = 0;
  for (int y = 20; y < 36; ++y)
    for (int x = 10; x < 34; ++x) lit += at(p, x, y) == 0xFFFFFF, different += at(p, x, y) != at(p, x, y + 40);
  CHECK(lit > 100);
  CHECK(different == 0);
}

TEST_CASE("a TFT without its light, and with DC at the wrong place", "[colours]") {
  const Model &m = kModels[0];
  const std::string fill = std::string(m.begin) + " t.fillScreen(0xFFFF);";
  Tft dark(m.type, m.before, fill, false), wrong(m.type, m.before, fill, true, 0);
  CHECK_FALSE(dark.picture().lit);
  // Nothing arrives as a colour: its memory keeps the dots that it had by chance.
  const Picture p = wrong.picture();
  CHECK(std::count(p.colours.begin(), p.colours.end(), 0xFFFFFFu) < 10);
  CHECK_THAT(std::string(wrong.boards.trouble(wrong.circuit.analogItems[wrong.screen], wrong.analog.time())), ContainsSubstring("DC of the display never changes"));
  CHECK_THAT(std::string(dark.boards.trouble(dark.circuit.analogItems[dark.screen], dark.analog.time())), ContainsSubstring("light of the display is off"));
}

TEST_CASE("an SH1106 shows what is drawn", "[colours]") {
  Station s;
  const std::size_t screen = s.onBus("sh1106");
  s.program("#include <Adafruit_SH110X.h>\nAdafruit_SH1106G d(128, 64, &Wire, -1);", "Serial.print(d.begin(0x3C, true)); d.drawPixel(0, 0, SH110X_WHITE); d.drawPixel(127, 63, SH110X_WHITE); d.fillRect(10, 20, 5, 4, SH110X_WHITE); d.display();", "delay(100);", kBus);
  s.run(0.3);
  CHECK(s.output(s.esp) == "1");
  const auto p = s.boards.picture(s.circuit.analogItems[screen], s.analog.time());
  REQUIRE(p);
  CHECK(dot(*p, 0, 0) == 1);
  CHECK(dot(*p, 127, 63) == 1);
  CHECK(dot(*p, 14, 23) == 1);
  CHECK(std::count(p->dots.begin(), p->dots.end(), 1) == 22);
}
