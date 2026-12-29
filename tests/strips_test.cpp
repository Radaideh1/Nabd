// SPDX-License-Identifier: GPL-3.0-or-later
// WS2812B in strips and rings, with FastLED and Adafruit_NeoPixel.
#include "sketch.h"
#include "station.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using namespace test;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using Colours = std::vector<std::uint32_t>;

namespace {

constexpr std::uint32_t kFive = 9, kWire = 2, kNext = 3, kBehind = 4;

// GPIO 4 has net 2; 5 V is net 9.
struct Leds : Station {
  void begin(const std::string &before, const std::string &setup, const std::string &loop = "delay(100);") { program(before, setup, loop, {{4, kWire}, {-4, kFive}}); }
  Colours colours(std::size_t part, double seconds = 0.05) {
    run(seconds);
    if (const auto &error = boards.machine(esp)->error()) FAIL("line " << error->line << ": " << error->text);
    const auto p = boards.picture(circuit.analogItems[part], analog.time());
    REQUIRE(p);
    REQUIRE(p->kind == devices::Picture::Kind::Colours);
    return p->colours;
  }
  double milliamperes(std::size_t part) { return 1000 * analog.solution().parts[part].currents[0]; }
};
const std::string kNeo = "#include <Adafruit_NeoPixel.h>\nAdafruit_NeoPixel s(24, 4, NEO_GRB + NEO_KHZ800);";
const std::string kFast = "#include <FastLED.h>\n#define DATA_PIN 4\nCRGB leds[8];";
std::string fast(const std::string &body) { return outputOf(body, "#include <FastLED.h>\nvoid p(CRGB c) { Serial.printf(\"%02X%02X%02X \", c.r, c.g, c.b); }\nCRGB leds[8];"); }

} // namespace

TEST_CASE("a strip shows the colours of NeoPixel after show()", "[strips]") {
  Leds s;
  const std::size_t strip = s.add("ws2812strip", {kFive, 0, kWire, kOpen});
  s.begin(kNeo, "s.begin(); s.setPixelColor(0, s.Color(255, 0, 0)); s.setPixelColor(1, 0, 255, 0); s.setPixelColor(7, 0x0000FF); s.setPixelColor(99, 1); s.show(); s.setPixelColor(2, 0xFFFFFF);", "delay(100); s.show();");
  CHECK(s.colours(strip) == Colours{0xFF0000, 0x00FF00, 0, 0, 0, 0, 0, 0x0000FF});
  CHECK_THAT(s.milliamperes(strip), WithinAbs(68 * *s.analog.solution().parts[strip].voltages[0] / 5, 0.5)); // 8 chips and 3 colours, a little less than at 5 V
  CHECK(s.colours(strip, 0.1)[2] == 0xFFFFFF);
  CHECK(s.notes() == "");
}

TEST_CASE("the order of the colours counts", "[strips]") {
  for (const auto &[order, shown] : {std::pair("NEO_GRB", 0x102030u), std::pair("NEO_RGB", 0x201030u), std::pair("NEO_BRG", 0x103020u), std::pair("NEO_GRBW", 0x102030u)}) {
    CAPTURE(order);
    Leds s;
    const std::size_t strip = s.add("ws2812strip", {kFive, 0, kWire, kOpen});
    s.begin(std::string("#include <Adafruit_NeoPixel.h>\nAdafruit_NeoPixel s(8, 4, ") + order + ");", "s.begin(); s.fill(0x102030); s.show();");
    CHECK(s.colours(strip)[0] == shown);
    CHECK((s.colours(strip)[1] == shown) == (std::string(order) != "NEO_GRBW")); // four bytes for each do not fit
  }
}

TEST_CASE("strips and rings behind each other, also with a resistor before DIN", "[strips]") {
  Leds s;
  const std::size_t strip = s.add("ws2812strip", {kFive, 0, kNext, kBehind}), ring = s.add("ws2812ring", {kFive, 0, kBehind, kNext});
  s.part("resistor", {kWire, kNext}, {330});
  s.begin(kNeo, "s.begin(); for (int i = 0; i < 24; i++) s.setPixelColor(i, i + 1); s.show();");
  const Colours first = s.colours(strip), second = s.colours(ring);
  REQUIRE(first.size() == 8);
  REQUIRE(second.size() == 16);
  for (std::uint32_t i = 0; i < 24; ++i) CHECK((i < 8 ? first[i] : second[i - 8]) == i + 1);
  CHECK(s.notes() == "");
}

TEST_CASE("wrong wires of a strip are told", "[strips]") {
  const auto notes = [](std::vector<std::uint32_t> nets, const char *body = "s.begin(); s.show();", double ohms = 0) {
    Leds s;
    if (!nets.empty()) s.add("ws2812strip", nets);
    if (ohms > 0) s.part("resistor", {kWire, kNext}, {ohms});
    s.begin(kNeo, body);
    s.run(0.05);
    return s.notes();
  };
  CHECK_THAT(notes({}), ContainsSubstring("No LEDs are connected to GPIO 4."));
  CHECK_THAT(notes({}, "rgbLedWrite(4, 1, 2, 3);"), ContainsSubstring("This board has no RGB LED"));
  CHECK_THAT(notes({kFive, 0, kOpen, kWire}), ContainsSubstring("connected to DOUT"));
  CHECK_THAT(notes({kOpen, 0, kWire, kOpen}), ContainsSubstring("no supply. They need 5 V and GND."));
  CHECK_THAT(notes({kFive, 0, kNext, kOpen}, "s.begin(); s.show();", 100e3), ContainsSubstring("No LEDs are connected"));
  CHECK_THAT(notes({kFive, 0, kWire, kOpen}, "s.setPin(35); s.show();"), ContainsSubstring("GPIO 35 can only be an input."));
  CHECK(notes({kFive, 0, kWire, kOpen}, "rgbLedWrite(4, 1, 2, 3);") == "");
}

TEST_CASE("LEDs keep their colours while the board starts again, and lose them with the supply", "[strips]") {
  Leds s;
  const std::size_t supply = s.part("battery", {7, 0}, {5, 0.1}), strip = s.add("ws2812strip", {7, 0, kWire, kOpen});
  s.begin("#include <Preferences.h>\nPreferences p;", "p.begin(\"a\"); if (!p.getBool(\"done\")) { p.putBool(\"done\", true); rgbLedWrite(4, 9, 0, 0); delay(20); ESP.restart(); } Serial.print(\"again\");");
  CHECK(s.colours(strip, 0.5)[0] == 0x090000);
  CHECK_THAT(s.output(s.esp), ContainsSubstring("again"));
  // The message is listed, with the pin and its bytes.
  const auto talks = s.boards.machine(s.esp)->takeTalks();
  REQUIRE_FALSE(talks.empty());
  CHECK(talks[0].bus == mcu::Talk::Bus::Lights);
  CHECK(talks[0].port == 4);
  CHECK(talks[0].out == std::vector<std::uint8_t>{0, 9, 0});
  s.circuit.analogParts[supply].values[0] = 0;
  s.apply();
  s.run(0.01);
  CHECK_FALSE(s.boards.picture(s.circuit.analogItems[strip], s.analog.time()));
}

TEST_CASE("FastLED on a strip", "[strips]") {
  const auto shown = [](const std::string &setup, const std::string &loop = "delay(100);", double seconds = 0.05) {
    Leds s;
    const std::size_t strip = s.add("ws2812strip", {kFive, 0, kWire, kOpen});
    s.begin(kFast, setup, loop);
    const Colours all = s.colours(strip, seconds);
    CHECK(s.notes() == "");
    return all;
  };
  const std::string add = "FastLED.addLeds<WS2812B, DATA_PIN, GRB>(leds, 8); ";
  CHECK(shown(add + "leds[0] = CRGB::Red; leds[1] = CRGB(1, 2, 3); leds[2] = 0x0A0B0C; leds[3] = CHSV(96, 255, 255); leds[4].setRGB(7, 8, 9); FastLED.show();") == Colours{0xFF0000, 0x010203, 0x0A0B0C, 0x00FF00, 0x070809, 0, 0, 0});
  CHECK(shown("FastLED.addLeds<NEOPIXEL, DATA_PIN>(leds, 8); leds[0] = CRGB::Red; FastLED.show();")[0] == 0xFF0000);
  CHECK(shown("FastLED.addLeds<WS2812B, 4>(leds, 8); leds[0] = CRGB::Red; FastLED.show();")[0] == 0x00FF00); // RGB is the usual one there
  CHECK(shown(add + "FastLED.setBrightness(127); fill_solid(leds, 8, CRGB::White); FastLED.show();") == Colours(8, 0x7F7F7F));
  CHECK(shown("FastLED.addLeds<WS2811, 4, GRB>(leds, 8).setCorrection(TypicalLEDStrip); fill_solid(leds, 8, CRGB(255, 255, 255)); FastLED.show();")[0] == 0xFFB0F0);
  CHECK(shown(add + "FastLED.showColor(CRGB(5, 6, 7));") == Colours(8, 0x050607));
  CHECK(shown(add + "fill_solid(leds, 8, CRGB::Blue); FastLED.show(); FastLED.clear(); FastLED.show();") == Colours(8, 0));
  CHECK(shown("FastLED.addLeds<WS2812B, 4, GRB>(leds, 2, 3); fill_solid(leds, 8, CRGB(0, 0, 4)); leds[2] = CRGB(1, 1, 1); FastLED.show();") == Colours{0x010101, 4, 4, 0, 0, 0, 0, 0});
  // White takes 8 * 60 mA, so 100 mA allow about a fifth.
  const std::uint32_t less = shown(add + "FastLED.setMaxPowerInVoltsAndMilliamps(5, 100); fill_solid(leds, 8, CRGB::White); FastLED.show();")[0] & 0xFF;
  CHECK((less > 40 && less < 90));
  // A dot that runs, and something from time to time.
  CHECK(shown(add, "static int at = 0; EVERY_N_MILLISECONDS(20) { fadeToBlackBy(leds, 8, 255); leds[at++ % 8] = CRGB::Lime; FastLED.show(); }", 0.071) == Colours{0, 0, 0x00FF00, 0, 0, 0, 0, 0});
}

TEST_CASE("arithmetic of FastLED", "[strips][mcu]") {
  CHECK(fast("CRGB a(200, 10, 0); a += CRGB(100, 5, 1); p(a); a -= CRGB(0, 20, 0); p(a); a.nscale8(128); p(a); a.fadeToBlackBy(128); p(a); a[2] = 7; p(a); p(-a); p(a + a); p(CRGB(4, 6, 8) / 2); p(CRGB(1, 9, 1) |= CRGB(3, 3, 3));") == "FF0F01 FF0001 800000 400000 400007 BFFFF8 80000E 020304 030903 ");
  CHECK(fast("for (int h = 0; h < 256; h += 32) p(CHSV(h, 255, 255)); p(CHSV(0, 0, 255)); p(CHSV(0, 255, 0));") == "FF0000 AB5500 ABAA00 00FF00 00AB55 0000FF 5500AB AA0055 FFFFFF 000000 ");
  CHECK(fast("Serial.print(sin8(0)); Serial.print(' '); Serial.print(sin8(64)); Serial.print(' '); Serial.print(sin8(192)); Serial.print(' '); Serial.print(scale8(200, 127)); Serial.print(' '); Serial.print(qadd8(200, 100)); Serial.print(' '); Serial.print(triwave8(200)); Serial.print(' '); Serial.print(lerp8by8(0, 100, 128)); Serial.print(' '); Serial.print(map8(255, 10, 20));") == "128 255 0 100 255 110 50 20");
  CHECK(fast("bool ok = true; for (int i = 0; i < 300; i++) { uint8_t a = random8(10, 20), b = beatsin8(60, 50, 100); ok = ok && a >= 10 && a < 20 && b >= 50 && b <= 100; delay(3); } Serial.print(ok);") == "1");
  CHECK(fast("CRGBPalette16 pal = HeatColors_p; p(ColorFromPalette(pal, 0)); p(ColorFromPalette(pal, 80)); p(ColorFromPalette(pal, 88, 255, NOBLEND)); p(ColorFromPalette(RainbowColors_p, 160)); pal = CRGBPalette16(CRGB::Black, CRGB::Blue); p(pal[15]); fill_palette(leds, 8, 0, 32, pal, 255, LINEARBLEND); p(leds[0]);") == "000000 FF0000 FF0000 0000FF 0000FF 000000 ");
  CHECK(fast("fill_rainbow(leds, 8, 0, 32); leds[0] = leds[7]; fill_gradient_RGB(leds, 3, CRGB::Black, CRGB(100, 0, 200)); p(leds[1]); p(blend(CRGB::Black, CRGB::White, 128)); if (leds[0]) p(1); if (leds[2] == CRGB(100, 0, 200)) p(2); p(HeatColor(255)); Serial.print(sizeof(leds));") == "320064 808080 000002 FFFFFC 24");
}

TEST_CASE("programs as tutorials for LED strips have them", "[strips]") {
  const char *kReel = R"(#include <FastLED.h>
#define DATA_PIN    4
#define LED_TYPE    WS2811
#define COLOR_ORDER GRB
#define NUM_LEDS    24
#define ARRAY_SIZE(A) (sizeof(A) / sizeof((A)[0]))
CRGB leds[NUM_LEDS];
CRGBPalette16 currentPalette;
TBlendType currentBlending;
bool gReverse = false;
typedef void (*SimplePatternList[])();
void rainbow(); void withGlitter(); void confetti(); void sinelon(); void juggle(); void bpm(); void fire(); void palette();
SimplePatternList gPatterns = { rainbow, withGlitter, confetti, sinelon, juggle, bpm, fire, palette };
uint8_t gCurrent = 0, gHue = 0;
void addGlitter(fract8 chance) { if (random8() < chance) { leds[random16(NUM_LEDS)] += CRGB::White; } }
void rainbow() { fill_rainbow(leds, NUM_LEDS, gHue, 7); }
void withGlitter() { rainbow(); addGlitter(80); }
void confetti() { fadeToBlackBy(leds, NUM_LEDS, 10); int pos = random16(NUM_LEDS); leds[pos] += CHSV(gHue + random8(64), 200, 255); }
void sinelon() { fadeToBlackBy(leds, NUM_LEDS, 20); int pos = beatsin16(13, 0, NUM_LEDS - 1); leds[pos] += CHSV(gHue, 255, 192); }
void bpm() { CRGBPalette16 p = PartyColors_p; uint8_t beat = beatsin8(62, 64, 255); for (int i = 0; i < NUM_LEDS; i++) leds[i] = ColorFromPalette(p, gHue + (i * 2), beat - gHue + (i * 10)); }
void juggle() { fadeToBlackBy(leds, NUM_LEDS, 20); byte dothue = 0; for (int i = 0; i < 8; i++) { leds[beatsin16(i + 7, 0, NUM_LEDS - 1)] |= CHSV(dothue, 200, 255); dothue += 32; } }
void fire() {
  static uint8_t heat[NUM_LEDS];
  for (int i = 0; i < NUM_LEDS; i++) heat[i] = qsub8(heat[i], random8(0, ((55 * 10) / NUM_LEDS) + 2));
  for (int k = NUM_LEDS - 1; k >= 2; k--) heat[k] = (heat[k - 1] + heat[k - 2] + heat[k - 2]) / 3;
  if (random8() < 120) { int y = random8(7); heat[y] = qadd8(heat[y], random8(160, 255)); }
  for (int j = 0; j < NUM_LEDS; j++) { CRGB color = HeatColor(heat[j]); int n; if (gReverse) n = (NUM_LEDS - 1) - j; else n = j; leds[n] = color; }
}
void palette() {
  currentPalette = OceanColors_p; currentBlending = LINEARBLEND;
  CRGB purple = CHSV(HUE_PURPLE, 255, 255); CRGB black = CRGB::Black;
  if (gHue > 100) currentPalette = CRGBPalette16(purple, purple, black, black, purple, purple, black, black, purple, purple, black, black, purple, purple, black, black);
  uint8_t index = gHue; for (int i = 0; i < NUM_LEDS; ++i) { leds[i] = ColorFromPalette(currentPalette, index, 255, currentBlending); index += 3; }
}
void setup() { delay(100); Serial.begin(115200); FastLED.addLeds<LED_TYPE, DATA_PIN, COLOR_ORDER>(leds, NUM_LEDS).setCorrection(TypicalLEDStrip); FastLED.setBrightness(96); }
void nextPattern() { gCurrent = (gCurrent + 1) % ARRAY_SIZE(gPatterns); Serial.print(gCurrent); }
void loop() { gPatterns[gCurrent](); FastLED.show(); FastLED.delay(1000 / 120); EVERY_N_MILLISECONDS(20) { gHue++; } EVERY_N_MILLIS(100) { nextPattern(); } })";
  const char *kNeoTest = R"(#include <Adafruit_NeoPixel.h>
#ifdef __AVR__
 #include <avr/power.h>
#endif
#define LED_PIN    4
#define LED_COUNT 24
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
void setup() { Serial.begin(115200); strip.begin(); strip.show(); strip.setBrightness(50); }
void colorWipe(uint32_t color, int wait) { for (int i = 0; i < strip.numPixels(); i++) { strip.setPixelColor(i, color); strip.show(); delay(wait); } }
void theaterChase(uint32_t color, int wait) { for (int a = 0; a < 2; a++) for (int b = 0; b < 3; b++) { strip.clear(); for (int c = b; c < strip.numPixels(); c += 3) strip.setPixelColor(c, color); strip.show(); delay(wait); } }
void rainbow(int wait) { for (long firstPixelHue = 0; firstPixelHue < 65536; firstPixelHue += 4096) { strip.rainbow(firstPixelHue); strip.show(); delay(wait); } }
void loop() { colorWipe(strip.Color(255, 0, 0), 2); theaterChase(strip.Color(127, 127, 127), 5); rainbow(5); Serial.print('.'); })";
  for (const char *text : {kReel, kNeoTest}) {
    Leds s;
    const std::size_t strip = s.add("ws2812strip", {kFive, 0, kWire, kBehind}), ring = s.add("ws2812ring", {kFive, 0, kBehind, kOpen});
    s.esp = s.board(text, {{-1, 0}, {4, kWire}, {-4, kFive}});
    s.start();
    int different = 0, lit = 0;
    Colours before;
    for (int i = 0; i < 20; ++i) {
      Colours now = s.colours(strip), more = s.colours(ring, 0.001);
      now.insert(now.end(), more.begin(), more.end());
      different += now != before;
      lit += std::any_of(now.begin(), now.end(), [](std::uint32_t c) { return c != 0; });
      before = std::move(now);
    }
    CHECK(different > 12);
    CHECK(lit > 12);
    CHECK(s.output(s.esp).size() >= 3);
    CHECK(s.notes() == "");
  }
}

TEST_CASE("a typedef for a list of functions", "[strips][mcu]") {
  const std::string two = "void a() { Serial.print('a'); }\nvoid b() { Serial.print('b'); }\n";
  CHECK(outputOf("for (int i = 0; i < 3; i++) all[i](); Serial.print(sizeof(all) / sizeof(all[0]));", two + "typedef void (*List[])();\nList all = {a, b, a};") == "aba3");
  CHECK(outputOf("all[1](); all[0](); Serial.print(sizeof(all) / sizeof(all[0]));", two + "const int N = 2;\ntypedef void (*List[N])();\nList all = {a, b};") == "ba2");
}

TEST_CASE("the RGB LED of a board with FastLED", "[strips]") {
  for (const char *pin : {"48", "RGB_BUILTIN"}) {
    Station s;
    s.esp = s.board(std::string("#include <FastLED.h>\nCRGB leds[1];\nvoid setup() { FastLED.addLeds<NEOPIXEL, ") + pin + ">(leds, 1); leds[0] = CRGB(1, 2, 3); FastLED.show(); }\nvoid loop() { delay(10); }", {{-1, 0}}, "esp32s3");
    s.start();
    s.run(0.1);
    const mcu::Machine::Color c = s.boards.machine(s.esp)->color();
    CHECK((c.red == 1 && c.green == 2 && c.blue == 3));
    CHECK(s.notes() == "");
  }
}
