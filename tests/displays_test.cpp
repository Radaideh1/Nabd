// SPDX-License-Identifier: GPL-3.0-or-later
// Displays over I2C: the picture that a program makes, dot by dot.
#include "bench.h"
#include "devices/device.h"
#include "screen.h"
#include "sketch.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <set>

using namespace test;
using Catch::Matchers::WithinAbs;
using devices::Picture;

namespace {

constexpr std::uint32_t kSupply = 1, kSda = 2, kScl = 3;

// An ESP32 with a display at GPIO 21 and 22.
struct Desk : Bench {
  io::ItemId esp = 0, screen = 0;
  std::size_t display = 0;
  Desk(const char *type, const std::string &before, const std::string &setup, const std::string &loop = "delay(1000);", bool volts5 = true, double contrast = 0.5) {
    display = part(type, {kSupply, 0, kScl, kSda});
    circuit.analogParts[display].setting = contrast;
    screen = circuit.analogItems[display];
    esp = board(before + "\nvoid setup() { Serial.begin(2000000); " + setup + " }\nvoid loop() { " + loop + " }", {{-1, 0}, {volts5 ? -4 : -2, kSupply}, {21, kSda}, {22, kScl}});
    start();
  }
  Picture picture() {
    if (const auto &error = boards.machine(esp)->error()) FAIL("line " << error->line << ": " << error->text);
    const auto p = boards.picture(screen, analog.time());
    REQUIRE(p);
    REQUIRE(p->dots.size() == static_cast<std::size_t>(p->width * p->height));
    return *p;
  }
  std::string notes() {
    std::string text;
    for (const mcu::Message &n : boards.machine(esp)->notes()) text += "[" + n.text + "]";
    return text;
  }
};
struct Oled : Desk {
  explicit Oled(const std::string &setup, const std::string &loop = "delay(1000);", const char *size = "128, 64")
      : Desk("ssd1306", std::string("#include <Wire.h>\n#include <Adafruit_GFX.h>\n#include <Adafruit_SSD1306.h>\nAdafruit_SSD1306 d(") + size + ", &Wire, -1);", "d.begin(SSD1306_SWITCHCAPVCC, 0x3C); d.setTextColor(SSD1306_WHITE); " + setup, loop, false) {}
};
struct Text : Desk {
  explicit Text(const std::string &setup, const std::string &loop = "delay(1000);", const char *type = "lcd1602", const char *size = "16, 2", bool volts5 = true, double contrast = 0.5)
      : Desk(type, std::string("#include <LiquidCrystal_I2C.h>\nLiquidCrystal_I2C lcd(0x27, ") + size + ");", "lcd.init(); lcd.backlight(); " + setup, loop, volts5, contrast) {}
};

int lit(const Picture &p) { return static_cast<int>(std::count(p.dots.begin(), p.dots.end(), 1)); }
std::string art(const Picture &p, int x0, int y0, int w, int h) {
  std::string all;
  for (int y = y0; y < y0 + h; ++y, all += '\n')
    for (int x = x0; x < x0 + w; ++x) all += dot(p, x, y) ? '#' : '.';
  return all;
}
} // namespace

TEST_CASE("a class made from Print shows everything that Serial.print() shows", "[displays][mcu]") {
  const std::string shout = "#include <Print.h>\nclass Loud : public Print {\npublic:\n  using Print::write;\n  size_t write(uint8_t c) override { Serial.write(c); count++; return 1; }\n  int count = 0;\n};\nLoud a;";
  CHECK(outputOf("a.print(\"one \"); a.print('x'); a.print(-12); a.print(' '); a.print(255, HEX); a.print(' '); a.print(5, BIN); a.print(' '); a.print(3.14159); a.print(' '); a.print(2.5, 0); Serial.print(a.count);", shout) == "one x-12 FF 101 3.14 322");
  CHECK(outputOf("String s = \"text\"; a.println(s); a.println(7); a.println(); a.println(1.5, 1); a.print(F(\"end\"));", shout) == "text\n7\n\n1.5\nend");
  CHECK(outputOf("a.printf(\"%d %s %.2f|\", 42, \"abc\", 1.005); Serial.print(a.count);", shout) == "42 abc 1.00|12");
  CHECK(outputOf("uint8_t b = 65; unsigned long u = 4000000000UL; long long l = -5000000000LL; a.print(b); a.print(' '); a.print(u); a.print(' '); a.print(l); a.print(' '); a.print(true); a.print(' '); a.println(b);", shout) == "65 4000000000 -5000000000 1 65\n");
  CHECK(outputOf("Loud b; b.print(\"ab\"); a.print(\"c\"); Serial.print(b.count); Serial.print(a.count); Loud *p = &a; p->printf(\"%d\", 5);", shout) == "abc215");
  const auto error = [](const std::string &text) {
    const mcu::Compiled result = mcu::compile(text + "\nvoid setup() { }\nvoid loop() { }", mcu::esp32());
    return result.errors.empty() ? "" : std::to_string(result.errors[0].line) + ": " + result.errors[0].text;
  };
  CHECK(error("class A : public Print { };").starts_with("1: Print needs its library."));
  CHECK(error("struct A { };\nclass B : public A { };").empty());
  CHECK(error("#include <Print.h>\nclass A : public Print {\n  int x\n};").starts_with("3: "));
}

TEST_CASE("an OLED shows letters", "[displays]") {
  Oled s("d.clearDisplay(); d.setCursor(0, 0); d.print(\"Ag\"); d.setTextSize(2); d.setCursor(100, 40); d.print('1'); d.display();");
  s.run(0.3);
  const Picture p = s.picture();
  CHECK((p.width == 128 && p.height == 64 && p.cellWidth == 0));
  CHECK(art(p, 0, 0, 12, 8) ==
        ".###........\n"
        "#...#..####.\n"
        "#...#.#...#.\n"
        "#...#.#...#.\n"
        "#####..####.\n"
        "#...#.....#.\n"
        "#...#..###..\n"
        "............\n");
  CHECK(art(p, 100, 40, 12, 16) ==
        "....##......\n"
        "....##......\n"
        "..####......\n"
        "..####......\n"
        "....##......\n"
        "....##......\n"
        "....##......\n"
        "....##......\n"
        "....##......\n"
        "....##......\n"
        "....##......\n"
        "....##......\n"
        "..######....\n"
        "..######....\n"
        "............\n"
        "............\n");
  CHECK(lit(p) == 18 + 16 + 4 * 10);
  CHECK(s.notes().empty());
  CHECK_THAT(p.on, WithinAbs(0.35 + 0.65 * 0xCF / 255, 1e-9));
}

TEST_CASE("nothing appears on an OLED before display()", "[displays]") {
  Oled s("d.clearDisplay(); d.display(); d.fillRect(10, 20, 30, 5, SSD1306_WHITE);", "delay(500); d.display(); while (true) delay(1000);");
  s.run(0.3);
  CHECK(lit(s.picture()) == 0);
  s.run(0.4);
  CHECK(lit(s.picture()) == 150);
  // Its memory holds anything when the power comes, but always the same.
  Oled noisy(""), again("");
  noisy.run(0.2), again.run(0.2);
  CHECK(lit(noisy.picture()) > 3000);
  CHECK(noisy.picture() == again.picture());
}

TEST_CASE("the shapes of the graphics library", "[displays]") {
  const auto drawn = [](const std::string &what) {
    Oled s("d.clearDisplay(); " + what + " d.display();");
    s.run(0.6);
    return s.picture();
  };
  SECTION("rectangles and lines") {
    const Picture p = drawn("d.drawRect(0, 0, 128, 64, SSD1306_WHITE); d.fillRect(10, 10, 20, 20, SSD1306_WHITE); d.fillRect(12, 12, 4, 4, SSD1306_BLACK); d.drawLine(40, 10, 60, 30, SSD1306_WHITE); d.drawFastVLine(70, 5, 50, SSD1306_INVERSE);");
    CHECK(lit(p) == 2 * 128 + 2 * 62 + 400 - 16 + 21 + 50);
    CHECK((dot(p, 127, 63) && dot(p, 50, 20) && !dot(p, 13, 13) && dot(p, 70, 54) && !dot(p, 70, 55)));
  }
  SECTION("circles: every dot near the radius") {
    const Picture p = drawn("d.drawCircle(32, 32, 20, SSD1306_WHITE); d.fillCircle(96, 32, 20, SSD1306_WHITE);");
    for (int y = 0; y < 64; ++y)
      for (int x = 0; x < 128; ++x) {
        const double left = std::hypot(x - 32, y - 32), right = std::hypot(x - 96, y - 32);
        CAPTURE(x, y);
        if (x < 64 && dot(p, x, y)) REQUIRE(std::abs(left - 20) < 0.8);
        if (x >= 64 && right < 19.4) REQUIRE(dot(p, x, y));
        if (x >= 64 && right > 20.8) REQUIRE(!dot(p, x, y));
        REQUIRE(dot(p, x, y) == dot(p, x < 64 ? 64 - x : std::min(192 - x, 127), y)); // the same on both sides
      }
  }
  SECTION("round corners and triangles") {
    const Picture p = drawn("d.fillRoundRect(0, 0, 40, 30, 8, SSD1306_WHITE); d.drawRoundRect(50, 0, 40, 30, 8, SSD1306_WHITE); d.fillTriangle(0, 60, 20, 40, 40, 60, SSD1306_WHITE);");
    CHECK((!dot(p, 0, 0) && !dot(p, 39, 29) && dot(p, 0, 15) && dot(p, 39, 15) && dot(p, 20, 0) && dot(p, 20, 29)));
    CHECK((dot(p, 50, 15) && dot(p, 89, 15) && dot(p, 70, 0) && dot(p, 70, 29) && !dot(p, 70, 15) && !dot(p, 50, 0)));
    int count = 0;
    for (int y = 40; y <= 60; ++y)
      for (int x = 0; x <= 40; ++x) count += dot(p, x, y);
    CHECK(count == 21 * 21); // rows of 1, 3, 5 ... 41 dots
  }
  SECTION("turned by a quarter, and pictures") {
    const Picture p = drawn("static const uint8_t arrow[] = {0x18, 0x3C, 0x7E, 0xFF}; d.drawBitmap(20, 30, arrow, 8, 4, SSD1306_WHITE); d.setRotation(1); d.drawPixel(3, 5, SSD1306_WHITE); d.fillRect(10, 0, 4, 2, SSD1306_WHITE);");
    CHECK(art(p, 20, 30, 8, 4) == "...##...\n..####..\n.######.\n########\n");
    CHECK(dot(p, 122, 3));
    CHECK(lit(p) == 20 + 1 + 8);
    CHECK((dot(p, 127, 10) && dot(p, 126, 13)));
  }
}

TEST_CASE("a rotated picture has the same shapes", "[displays]") {
  // Every way to draw has to agree with drawPixel().
  for (int turn = 0; turn < 4; ++turn) {
    const std::string body = "d.clearDisplay(); d.setRotation(" + std::to_string(turn) + "); ";
    Oled fast(body + "d.drawFastHLine(-3, 5, 20, SSD1306_WHITE); d.drawFastVLine(9, 3, 100, SSD1306_WHITE); d.fillRect(20, 11, 9, 17, SSD1306_WHITE); d.display();");
    Oled slow(body + "for (int i = -3; i < 17; i++) d.drawPixel(i, 5, 1); for (int i = 3; i < 103; i++) d.drawPixel(9, i, 1); for (int i = 0; i < 9; i++) for (int j = 0; j < 17; j++) d.drawPixel(20 + i, 11 + j, 1); d.display();");
    fast.run(0.4), slow.run(0.4);
    CAPTURE(turn);
    CHECK(fast.picture().dots == slow.picture().dots);
    CHECK(lit(fast.picture()) > 200);
  }
}

TEST_CASE("text on an OLED wraps, has a background and can be measured", "[displays]") {
  Oled s("d.clearDisplay(); d.print(\"0123456789012345678901\"); Serial.printf(\"%d %d,\", d.getCursorX(), d.getCursorY());"
         "d.setTextColor(SSD1306_BLACK, SSD1306_WHITE); d.setCursor(0, 32); d.print(' '); d.println(); Serial.printf(\"%d,\", d.getCursorY());"
         "int16_t x, y; uint16_t w, h; d.setTextSize(2); d.getTextBounds(\"Hello\", 10, 20, &x, &y, &w, &h); Serial.printf(\"%d %d %d %d\", x, y, w, h); d.display();");
  s.run(0.3);
  CHECK(s.output(s.esp) == "6 8,40,10 20 60 16");
  CHECK(art(s.picture(), 0, 32, 7, 9) == "######.\n######.\n######.\n######.\n######.\n######.\n######.\n######.\n.......\n");
}

TEST_CASE("commands of an SSD1306 change what is seen", "[displays]") {
  Oled s("d.clearDisplay(); d.fillRect(0, 0, 10, 8, SSD1306_WHITE); d.display();",
         "static int n = 0; switch (n++) { case 0: delay(200); break; case 1: d.invertDisplay(true); delay(100); break; case 2: d.invertDisplay(false); d.dim(true); delay(100); break;"
         "case 3: d.dim(false); d.ssd1306_command(SSD1306_DISPLAYOFF); delay(100); break; case 4: d.ssd1306_command(SSD1306_DISPLAYON); delay(100); break; case 5: d.startscrollright(0, 7); delay(1000); break;"
         "case 6: d.stopscroll(); delay(1000); break; default: delay(1000); }");
  s.run(0.15);
  CHECK(lit(s.picture()) == 80);
  s.run(0.1);
  CHECK(lit(s.picture()) == 128 * 64 - 80);
  s.run(0.1);
  CHECK(lit(s.picture()) == 80);
  CHECK_THAT(s.picture().on, WithinAbs(0.35, 1e-9));
  s.run(0.1);
  CHECK(lit(s.picture()) == 0);
  s.run(0.1);
  CHECK(lit(s.picture()) == 80);
  CHECK(dot(s.picture(), 0, 0));
  s.run(0.6); // 88 pictures in a second, one step after five of them
  CHECK(lit(s.picture()) == 80);
  CHECK((!dot(s.picture(), 0, 0) && dot(s.picture(), 14, 0)));
  s.run(0.8);
  const Picture stopped = s.picture();
  s.run(0.3);
  CHECK(s.picture() == stopped);
  CHECK((lit(stopped) == 80 && !dot(stopped, 0, 0)));
}

TEST_CASE("an SSD1306 without a library", "[displays]") {
  // Page addressing, as after a reset: page 2, column 0x35.
  Desk s("ssd1306", "#include <Wire.h>\nvoid c(uint8_t v) { Wire.beginTransmission(0x3C); Wire.write(0x00); Wire.write(v); Wire.endTransmission(); }",
         "Wire.begin(); c(0xA1); c(0xC8); c(0x8D); c(0x14); for (int p = 0; p < 8; p++) { c(0xB0 + p); c(0x00); c(0x10); for (int i = 0; i < 128; i += 16) { Wire.beginTransmission(0x3C); Wire.write(0x40); for (int k = 0; k < 16; k++) Wire.write(0); Wire.endTransmission(); } }"
         "c(0xAF); c(0xB2); c(0x05); c(0x13); Wire.beginTransmission(0x3C); Wire.write(0x40); Wire.write(0x81); Wire.write(0xFF); Wire.endTransmission(); Wire.requestFrom(0x3C, 1); Serial.print(Wire.read());",
         "delay(1000);", false);
  s.run(0.3);
  CHECK(lit(s.picture()) == 10);
  CHECK((dot(s.picture(), 0x35, 16) && !dot(s.picture(), 0x35, 17) && dot(s.picture(), 0x35, 23) && dot(s.picture(), 0x36, 20)));
  CHECK(s.output(s.esp) == "0");
}

TEST_CASE("a program for 32 rows leaves every second row of 64 dark", "[displays]") {
  Oled s("d.clearDisplay(); d.fillScreen(SSD1306_WHITE); d.display();", "delay(1000);", "128, 32");
  s.run(0.3);
  const Picture p = s.picture();
  CHECK(lit(p) == 128 * 32);
  for (int y = 0; y < 62; ++y) CHECK(dot(p, 5, y) != dot(p, 5, y + 1));
}

TEST_CASE("an LCD shows text at its places", "[displays]") {
  Text s("lcd.print(\"Hello, world!\"); lcd.setCursor(3, 1); lcd.printf(\"%.1f C\", 23.5); lcd.setCursor(12, 1); lcd.print(42);");
  s.run(0.3);
  const Picture p = s.picture();
  CHECK((p.width == 80 && p.height == 16 && p.cellWidth == 5 && p.cellHeight == 8));
  CHECK(lines(p) == "Hello, world!   |   23.5 C   42  |");
  CHECK((p.lit && p.on > 0.95 && p.off < 0.05));
  CHECK(s.notes().empty());

  Text big("for (int i = 0; i < 4; i++) { lcd.setCursor(i, i); lcd.print(\"row \"); lcd.print(i); }", "delay(1000);", "lcd2004", "20, 4");
  big.run(0.3);
  CHECK(lines(big.picture()) == "row 0               | row 1              |  row 2             |   row 3            |");
}

TEST_CASE("an LCD keeps 40 letters in a line and can move them", "[displays]") {
  Text s("lcd.print(\"abcdefghijklmnopqrstuvwxyz\");", "static int n = 0; delay(100); if (n++ < 3) lcd.scrollDisplayLeft(); else if (n == 6) lcd.clear();");
  s.run(0.12);
  CHECK(lines(s.picture()) == "abcdefghijklmnop|                |");
  s.run(0.35);
  CHECK(lines(s.picture()) == "defghijklmnopqrs|                |");
  s.run(0.4);
  CHECK(lines(s.picture()) == "                |                |");
  // The 41st letter goes to the other line.
  Text full("for (int i = 0; i < 42; i++) lcd.print((char)('0' + i % 10));");
  full.run(0.3);
  CHECK(lines(full.picture()) == "0123456789012345|01              |");
}

TEST_CASE("own letters, the cursor and the light of an LCD", "[displays]") {
  Text s("uint8_t heart[8] = {0, 10, 31, 31, 14, 4, 0, 0}; lcd.createChar(1, heart); lcd.setCursor(0, 0); lcd.write(1); lcd.print((char)223); lcd.cursor();", "delay(300); lcd.noCursor(); lcd.blink(); lcd.noBacklight(); delay(5000);");
  s.run(0.3);
  Picture p = s.picture();
  CHECK(art(p, 0, 0, 5, 8) == ".....\n.#.#.\n#####\n#####\n.###.\n..#..\n.....\n.....\n");
  CHECK(art(p, 5, 0, 5, 3) == "###..\n#.#..\n###..\n");
  CHECK(art(p, 10, 6, 5, 2) == ".....\n#####\n");
  CHECK(p.lit);
  std::set<int> seen;
  for (int i = 0; i < 20; ++i) {
    s.run(0.1);
    if (i > 1) seen.insert(lit(s.picture()));
  }
  CHECK(seen.size() == 2); // the cursor blinks
  CHECK(*seen.rbegin() - *seen.begin() == 40);
  CHECK(!s.picture().lit);
}

TEST_CASE("why an LCD can stay empty", "[displays]") {
  // Nobody has started it: dark boxes in the first line.
  Desk raw("lcd1602", "", "");
  raw.run(0.1);
  CHECK(lit(raw.picture()) == 80 * 8);
  CHECK((dot(raw.picture(), 0, 0) && !dot(raw.picture(), 0, 8) && raw.picture().lit));
  // The contrast is turned down, or 3.3 V are not enough.
  Text low("lcd.print(\"Hi\");", "delay(1000);", "lcd1602", "16, 2", true, 0), weak("lcd.print(\"Hi\");", "delay(1000);", "lcd1602", "16, 2", false, 1), high("lcd.print(\"Hi\");", "delay(1000);", "lcd1602", "16, 2", true, 1);
  low.run(0.3), weak.run(0.3), high.run(0.3);
  CHECK(lines(weak.picture()) == "Hi              |                |");
  CHECK(low.picture().on < 0.4);
  CHECK(weak.picture().on == 0);
  CHECK((high.picture().on == 1 && high.picture().off > 0.3));
  // The wrong address.
  Desk wrong("lcd1602", "#include <LiquidCrystal_I2C.h>\nLiquidCrystal_I2C lcd(0x3F, 16, 2);", "lcd.init(); lcd.print(1);");
  wrong.run(0.3);
  CHECK(wrong.notes().find("Nobody has the I\u00B2C address 0x3F") != std::string::npos);
  CHECK(wrong.notes().find("There is 0x27.") != std::string::npos);
}

TEST_CASE("an LCD tells that it is busy and what it holds", "[displays]") {
  Desk s("lcd1602", "#include <LiquidCrystal_I2C.h>\nLiquidCrystal_I2C lcd(0x27, 16, 2);\n"
                    "void w(uint8_t v) { Wire.beginTransmission(0x27); Wire.write(v); Wire.endTransmission(); }\n"
                    "int half(uint8_t rs) { w(0xFA | rs); w(0xFE | rs); Wire.requestFrom(0x27, 1); int v = Wire.read() >> 4; w(0xFA | rs); return v; }\n"
                    "int whole(uint8_t rs) { int high = half(rs); return high << 4 | half(rs); }",
         "lcd.init(); lcd.print(\"abc\"); Serial.printf(\"%d \", whole(0)); lcd.setCursor(1, 0); int b = whole(1); int c = whole(1); Serial.printf(\"%c%c %d \", b, c, whole(0)); lcd.command(1); Serial.print(whole(0) >> 7); delay(3); Serial.print(whole(0));");
  s.run(0.3);
  CHECK(s.output(s.esp) == "3 bc 3 10");
}

TEST_CASE("a display does not depend on how a time is divided", "[displays]") {
  Text once("lcd.print(\"a\");", "static int n = 0; lcd.setCursor(0, 1); lcd.print(n++); delay(13);"), often("lcd.print(\"a\");", "static int n = 0; lcd.setCursor(0, 1); lcd.print(n++); delay(13);");
  once.run(0.5);
  for (int i = 0; i < 500; ++i) often.run(0.001);
  CHECK(once.picture() == often.picture());
  CHECK(lines(once.picture()) != "a               |0               |");
}

namespace {
// An LCD with a wire for each bit. GPIO 13 to 27 are at these of its pins.
struct Wired : Bench {
  io::ItemId esp = 0, screen = 0;
  Wired(const char *constructor, const std::string &setup, bool eight = false, const std::string &more = "") {
    // 0 ground, 1 is 5 V, then V0, RS, RW, E, D0 to D7, the light
    std::vector<std::uint32_t> nets{0, 1, 2, 3, 0, 5, kOpen, kOpen, kOpen, kOpen, 10, 11, 12, 13, 14, 0};
    std::vector<std::pair<int, std::uint32_t>> wires{{-1, 0}, {-4, 1}, {19, 3}, {23, 5}, {18, 10}, {17, 11}, {16, 12}, {15, 13}};
    if (more == "write") nets[4] = 4, wires.push_back({22, 4});
    if (more == "open") nets[4] = kOpen;
    if (more == "high") nets[4] = 1;
    if (more == "dark") nets[2] = kOpen;
    if (eight)
      for (const auto &[gpio, pin] : {std::pair(27, 6u), std::pair(26, 7u), std::pair(25, 8u), std::pair(33, 9u)}) nets[pin] = pin, wires.push_back({gpio, pin});
    if (more != "dark") part("potentiometer", {1, 0, 2}, {10e3}, 0.9);
    part("resistor", {1, 14}, {220});
    screen = circuit.analogItems[part("lcd1602p", nets)];
    esp = board(std::string("#include <LiquidCrystal.h>\nLiquidCrystal lcd(") + constructor + ");\nvoid setup() { lcd.begin(16, 2); " + setup + " }\nvoid loop() { delay(100); }", wires);
    start();
    run(0.3);
    if (const auto &error = boards.machine(esp)->error()) FAIL("line " << error->line << ": " << error->text);
  }
  Picture picture() { return *boards.picture(screen, analog.time()); }
  std::string why() { return std::string(boards.trouble(screen, analog.time())); }
};
} // namespace

TEST_CASE("an LCD with sixteen wires", "[displays]") {
  const char *text = "lcd.print(\"Hello\"); lcd.setCursor(4, 1); lcd.print(3.14); uint8_t box[8] = {31, 17, 17, 17, 17, 17, 31, 0}; lcd.createChar(0, box); lcd.setCursor(15, 1); lcd.write((uint8_t)0);";
  struct Way {
    const char *constructor;
    bool eight;
    const char *more;
  };
  for (const Way &way : {Way{"19, 23, 18, 17, 16, 15", false, ""}, Way{"19, 22, 23, 18, 17, 16, 15", false, "write"}, Way{"19, 23, 27, 26, 25, 33, 18, 17, 16, 15", true, ""}}) {
    Wired s(way.constructor, text, way.eight, way.more);
    CHECK(lines(s.picture()) == "Hello           |    3.14       ?|");
    CHECK(art(s.picture(), 75, 8, 5, 3) == "#####\n#...#\n#...#\n");
    CHECK(s.why() == "");
    CHECK(s.picture().lit);
    CHECK(s.picture().on == 1);
    CHECK(s.picture().off < 0.2);
  }
}

TEST_CASE("an LCD with sixteen wires says what is missing", "[displays]") {
  Wired open("19, 23, 18, 17, 16, 15", "lcd.print(1);", false, "open"), high("19, 23, 18, 17, 16, 15", "lcd.print(1);", false, "high"), dark("19, 23, 18, 17, 16, 15", "lcd.print(1);", false, "dark");
  CHECK(open.why().starts_with("RW is not connected."));
  CHECK(high.why().starts_with("RW is HIGH"));
  CHECK(lines(high.picture()).find('1') == std::string::npos);
  CHECK(dark.why().starts_with("V0 is not connected"));
  CHECK(dark.picture().on == 0);
}

TEST_CASE("a program reads a key pad", "[displays]") {
  const std::string pad = "#include <Keypad.h>\nchar keys[4][4] = {{'1','2','3','A'},{'4','5','6','B'},{'7','8','9','C'},{'*','0','#','D'}};\nbyte r[4] = {13, 12, 14, 27}, c[4] = {26, 25, 33, 32};\nKeypad k = Keypad(makeKeymap(keys), r, c, 4, 4);\n";
  struct Pad : Bench {
    std::size_t keys = part("keypad", {1, 2, 3, 4, 5, 6, 7, 8});
    io::ItemId esp = 0;
    explicit Pad(const std::string &program) {
      esp = board(program, {{-1, 0}, {13, 1}, {12, 2}, {14, 3}, {27, 4}, {26, 5}, {25, 6}, {33, 7}, {32, 8}});
      start();
      run(0.05);
    }
    void hold(unsigned mask, double seconds = 0.1) { set(keys, mask), run(seconds); }
  };
  Pad p(pad + "void setup() { Serial.begin(115200); }\nvoid loop() { char x = k.getKey(); if (x) Serial.print(x); }");
  for (int key = 0; key < 16; ++key) p.hold(1u << key), p.hold(0);
  CHECK(p.output(p.esp) == "123A456B789C*0#D");
  p.hold(1, 1); // once only, however long it is held
  CHECK(p.output(p.esp) == "1");

  Pad two(pad + "void setup() { Serial.begin(115200); }\nvoid loop() { if (k.getKeys()) for (int i = 0; i < LIST_MAX; i++) if (k.key[i].stateChanged) { Serial.print(k.key[i].kchar); Serial.print(\"IPHR\"[k.key[i].kstate]); } }");
  two.hold(1), two.hold(1 | 1 << 5), two.hold(1 << 5, 0.6), two.hold(0);
  CHECK(two.output(two.esp) == "1P5P1R1I5H5R5I");
}
