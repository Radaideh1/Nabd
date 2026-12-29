// SPDX-License-Identifier: GPL-3.0-or-later
// Digits, dots and strips made of LEDs.
#include "screen.h"
#include "station.h"

#include <catch2/matchers/catch_matchers_string.hpp>

using namespace test;
using Catch::Matchers::ContainsSubstring;
using devices::Picture;

namespace {

struct Lamp : Station {
  std::size_t lamp = 0;
  Lamp(const char *type, std::vector<std::uint32_t> nets, const std::string &before, const std::string &setup, const std::string &loop, std::vector<std::pair<int, std::uint32_t>> wires) {
    lamp = add(type, std::move(nets));
    wires.push_back({-4, 9}); // 5 V
    program(before, setup, loop, std::move(wires));
  }
  Picture picture(double seconds = 0.2) {
    run(seconds);
    if (const auto &error = boards.machine(esp)->error()) FAIL("line " << error->line << ": " << error->text);
    const auto p = boards.picture(circuit.analogItems[lamp], analog.time());
    REQUIRE(p);
    return *p;
  }
};
struct Matrix : Lamp { // CS 5, CLK 18, DIN 23
  Matrix(const char *type, const std::string &before, const std::string &setup, const std::string &loop = "delay(100);") : Lamp(type, {9, 0, 2, 3, 4}, before, setup, loop, {{23, 2}, {5, 3}, {18, 4}}) {}
};
struct Digits : Lamp {
  explicit Digits(const std::string &setup, const std::string &loop = "delay(100);", bool swapped = false) : Lamp("tm1637", {2, 3, kPlus, 0}, swapped ? "#include <TM1637Display.h>\nTM1637Display d(5, 4);" : "#include <TM1637Display.h>\nTM1637Display d(4, 5);", setup, loop, {{4, 2}, {5, 3}}) {}
};

// Reads seven segments; a point follows its digit.
std::string digits(const Picture &p) {
  static const std::map<int, char> kNames{{0, ' '}, {0x3F, '0'}, {0x06, '1'}, {0x5B, '2'}, {0x4F, '3'}, {0x66, '4'}, {0x6D, '5'}, {0x7D, '6'}, {0x07, '7'}, {0x7F, '8'}, {0x6F, '9'}, {0x77, 'A'}, {0x7C, 'b'}, {0x79, 'E'}, {0x71, 'F'}, {0x40, '-'}, {0x38, 'L'}, {0x76, 'H'}, {0x73, 'P'}};
  std::string all;
  REQUIRE(p.kind == Picture::Kind::Segments);
  for (const std::uint8_t segments : p.dots) {
    const auto name = kNames.find(segments & 0x7F);
    all += name == kNames.end() ? '?' : name->second;
    if ((segments & 0x80) != 0) all += '.';
  }
  return all;
}
std::string art(const Picture &p, int from = 0, int count = 8) {
  std::string all;
  for (int y = 0; y < p.height; ++y, all += '\n')
    for (int x = from; x < from + count; ++x) all += dot(p, x, y) != 0 ? '#' : '.';
  return all;
}

} // namespace

TEST_CASE("a TM1637 shows numbers", "[lamps]") {
  for (const auto &[call, shown] : {std::pair("d.showNumberDec(1234);", "1234"), std::pair("d.showNumberDec(42);", "  42"), std::pair("d.showNumberDec(-5);", "  -5"), std::pair("d.showNumberDec(7, true);", "0007"), std::pair("d.showNumberDec(0);", "   0"),
                                    std::pair("d.showNumberDecEx(1230, 0b01000000, true);", "12.30"), std::pair("d.showNumberHexEx(0xBEEF);", "bEEF"), std::pair("d.showNumberDec(1111); d.showNumberDec(25, false, 2, 1);", "1251"), std::pair("d.showNumberDec(8888); d.clear();", "    "),
                                    std::pair("uint8_t s[] = {SEG_A, d.encodeDigit(8)}; d.setSegments(s, 2, 2);", "  ?8")}) {
    CAPTURE(call);
    Digits s(std::string("d.setBrightness(7); ") + call);
    CHECK(digits(s.picture()) == shown);
    CHECK(s.picture().on == 1);
    CHECK(s.notes() == "");
  }
  Digits dim("d.setBrightness(0); d.showNumberDec(1);"), off("d.setBrightness(7, false); d.showNumberDec(1);"), swapped("d.showNumberDec(1);", "delay(100);", true);
  CHECK(dim.picture().on < 0.5);
  CHECK(digits(off.picture()) == "    ");
  CHECK(digits(swapped.picture()) == "    ");
  CHECK_THAT(swapped.notes(), ContainsSubstring("No TM1637 answers. Are CLK and DIO swapped"));
}

TEST_CASE("a MAX7219 with LedControl", "[lamps]") {
  const std::string lc = "#include <LedControl.h>\nLedControl lc(23, 18, 5, 1);";
  Matrix sleeping("max7219", lc, "lc.setRow(0, 0, 255);");
  CHECK(art(sleeping.picture()).find('#') == std::string::npos);
  Matrix s("max7219", lc, "lc.shutdown(0, false); lc.setIntensity(0, 15); lc.clearDisplay(0); lc.setRow(0, 0, B10110000); lc.setLed(0, 7, 7, true); lc.setColumn(0, 1, B00001111);");
  CHECK(art(s.picture()) == "#.##....\n........\n........\n........\n.#......\n.#......\n.#......\n.#.....#\n");
  CHECK(s.picture().on == 1);
  Matrix d("max7219digits", lc, "lc.shutdown(0, false); lc.clearDisplay(0); lc.setDigit(0, 0, 5, false); lc.setDigit(0, 1, 3, true); lc.setDigit(0, 2, 10, false); lc.setChar(0, 7, '-', false); lc.setChar(0, 6, 'H', false);");
  CHECK(digits(d.picture()) == "-H   A3.5");
  // Its own code for digits, and only some of them.
  Matrix coded("max7219digits", "#include <SPI.h>\nvoid put(byte a, byte b) { digitalWrite(5, LOW); SPI.transfer(a); SPI.transfer(b); digitalWrite(5, HIGH); }",
               "pinMode(5, OUTPUT); digitalWrite(5, HIGH); SPI.begin(); put(12, 1); put(9, 255); put(11, 3); for (int i = 0; i < 8; i++) put(i + 1, i + 10);");
  CHECK(digits(coded.picture()) == "    LHE-");
}

TEST_CASE("four matrices in a row show a text", "[lamps]") {
  const std::string parola = "#include <MD_Parola.h>\n#include <MD_MAX72xx.h>\n#include <SPI.h>\n#define HARDWARE_TYPE MD_MAX72XX::FC16_HW\nMD_Parola p = MD_Parola(HARDWARE_TYPE, 5, 4);\n";
  Matrix s("max7219x4", parola, "p.begin(); p.setIntensity(3); p.displayClear(); p.setTextAlignment(PA_LEFT); p.print(\"Hi 5\");");
  CHECK(art(s.picture(), 0, 16) == "#...#..#.....###\n#...#........#..\n#...#.##.....###\n#####..#........\n#...#..#........\n#...#..#.....#..\n#...#.###.....##\n................\n");
  CHECK(s.notes() == "");
  // It comes from the right, stays and leaves to the left.
  Matrix moves("max7219x4", parola, "p.begin(); p.displayText(\"ll\", PA_LEFT, 20, 500, PA_SCROLL_LEFT, PA_SCROLL_LEFT);", "if (p.displayAnimate()) { Serial.print('!'); p.displayReset(); }");
  const auto left = [](const Picture &p) {
    for (int x = 0; x < p.width; ++x)
      for (int y = 0; y < p.height; ++y)
        if (dot(p, x, y) != 0) return x;
    return -1;
  };
  const int first = left(moves.picture(0.2)), second = left(moves.picture(0.2));
  CHECK(first - second == 10);
  CHECK(left(moves.picture(0.5)) == 0);
  CHECK(moves.output(moves.esp).empty());
  moves.run(1);
  CHECK(moves.output(moves.esp) == "!");
  // Points, columns and rows; the first chip is on the right.
  Matrix raw("max7219x4", "#include <MD_MAX72xx.h>\nMD_MAX72XX m(MD_MAX72XX::FC16_HW, 23, 18, 5, 4);", "m.begin(); m.clear(); m.setPoint(2, 0, true); m.setColumn(31, 0x81); m.transform(MD_MAX72XX::TSD);");
  const Picture p = raw.picture();
  CHECK(dot(p, 31, 3) == 1);
  CHECK(dot(p, 0, 1) == 1);
  CHECK(std::count(p.dots.begin(), p.dots.end(), 1) == 2);
}
