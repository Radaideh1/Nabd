// SPDX-License-Identifier: GPL-3.0-or-later
#include "sketch.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <cstdlib>

using Catch::Matchers::WithinAbs;
using mcu::Nanoseconds;
using mcu::PinState;

namespace {
constexpr Nanoseconds kMs = Sketch::kMillisecond, kUs = Sketch::kMicrosecond;
bool near(Nanoseconds a, Nanoseconds b, Nanoseconds tolerance = 20 * kUs) { return std::llabs(a - b) <= tolerance; }
} // namespace

TEST_CASE("blink switches the pin in time", "[mcu]") {
  Sketch s("void setup() { pinMode(LED_BUILTIN, OUTPUT); }\nvoid loop() { digitalWrite(LED_BUILTIN, HIGH); delay(500); digitalWrite(LED_BUILTIN, LOW); delay(500); }");
  CHECK(s.machine.pin(2).mode == PinState::Mode::Off);
  s.change(); // pinMode()
  CHECK(s.machine.pin(2).mode == PinState::Mode::Output);
  for (int n = 0; n < 10; ++n) {
    const Nanoseconds t = s.change();
    INFO(n);
    CHECK(near(t, n * 500 * kMs, 100 * kUs));
    CHECK(s.high(2) == (n % 2 == 0));
  }
  CHECK(s.machine.notes().empty());
}

TEST_CASE("the time does not depend on how often the machine is called", "[mcu]") {
  const std::string source = "int n = 0;\nvoid setup() { Serial.begin(9600); pinMode(4, OUTPUT); attachInterrupt(5, up, CHANGE); tone(18, 1000, 7); }\nvoid up() { n++; }\nvoid loop() { digitalWrite(4, !digitalRead(4)); Serial.println(micros()); Serial.println(n); delayMicroseconds(random(3000)); }";
  Sketch a(source), b(source);
  for (int i = 1; i <= 40; ++i) {
    a.until(i * 5 * kMs);
    for (Nanoseconds t = (i - 1) * 5 * kMs; t < i * 5 * kMs; t += 77'777)
      while (b.machine.run(t, 13) != mcu::Machine::Stop::Time) {}
    b.until(i * 5 * kMs);
    a.machine.setLevel(5, i % 2 != 0), b.machine.setLevel(5, i % 2 != 0);
  }
  CHECK(a.machine.time() == b.machine.time());
  const std::string text = a.machine.takeOutput();
  CHECK(text.size() > 100);
  CHECK(text == b.machine.takeOutput());
}

TEST_CASE("a program reads the levels of its pins", "[mcu]") {
  Sketch s("void setup() { pinMode(4, INPUT_PULLUP); pinMode(5, INPUT_PULLDOWN); pinMode(2, OUTPUT); }\nvoid loop() { digitalWrite(2, digitalRead(4) == LOW); }");
  s.machine.setLevel(4, true);
  s.until(1 * kMs);
  CHECK(s.machine.pin(4).mode == PinState::Mode::PullUp);
  CHECK(s.machine.pin(5).mode == PinState::Mode::PullDown);
  CHECK_FALSE(s.high(2));
  s.machine.setLevel(4, false);
  s.until(1 * kMs + 10 * kUs);
  CHECK(s.high(2));
}

TEST_CASE("analogRead gives 12 bits of the voltage", "[mcu]") {
  Sketch s("void setup() { Serial.begin(115200); }\nvoid loop() { Serial.println(analogRead(34)); Serial.println(analogReadMilliVolts(34)); analogReadResolution(10); Serial.println(analogRead(34)); while (true) delay(1); }");
  s.volts = 1.65;
  s.until(10 * kMs);
  CHECK(s.machine.takeOutput() == "2048\r\n1650\r\n512\r\n");
}

TEST_CASE("PWM has the right frequency and share", "[mcu]") {
  const auto after = [](const std::string &body, int pin) {
    Sketch s("void setup() { " + body + " }\nvoid loop() { delay(1000); }");
    s.until(5 * kMs);
    REQUIRE_FALSE(s.machine.error());
    for (const mcu::Message &m : s.machine.notes()) UNSCOPED_INFO(m.text);
    CHECK(s.machine.notes().empty());
    return s.machine.pin(pin);
  };
  PinState p = after("analogWrite(4, 64);", 4);
  CHECK(p.mode == PinState::Mode::Pulses);
  CHECK_THAT(p.duty, WithinAbs(0.25, 1e-9));
  CHECK_THAT(p.frequency, WithinAbs(1000, 1e-9));
  CHECK(after("analogWrite(4, 255);", 4) == PinState{PinState::Mode::Output, 3.3, 0, 0});
  CHECK(after("analogWrite(4, 0);", 4) == PinState{PinState::Mode::Output, 0, 0, 0});
  p = after("ledcSetup(0, 5000, 10); ledcAttachPin(18, 0); ledcWrite(0, 512);", 18);
  CHECK_THAT(p.duty, WithinAbs(0.5, 1e-9));
  CHECK_THAT(p.frequency, WithinAbs(5000, 1e-9));
  p = after("ledcAttach(18, 50, 16); ledcWrite(18, 4915);", 18);
  CHECK_THAT(p.duty, WithinAbs(0.075, 1e-4));
  CHECK_THAT(p.frequency, WithinAbs(50, 1e-9));
  p = after("dacWrite(25, 128);", 25);
  CHECK(p.mode == PinState::Mode::Output);
  CHECK_THAT(p.volts, WithinAbs(3.3 * 128 / 255, 1e-9));
}

TEST_CASE("a tone ends by itself", "[mcu]") {
  Sketch s("void setup() { tone(4, 440, 100); }\nvoid loop() { }");
  const Nanoseconds start = s.change();
  CHECK_THAT(s.machine.pin(4).frequency, WithinAbs(440, 1e-9));
  CHECK_THAT(s.machine.pin(4).duty, WithinAbs(0.5, 1e-9));
  CHECK(near(s.change() - start, 100 * kMs));
  CHECK(s.machine.pin(4) == PinState{PinState::Mode::Output, 0, 0, 0});
}

TEST_CASE("an interrupt comes in the middle of a delay", "[mcu]") {
  Sketch s("volatile int n = 0;\nvoid IRAM_ATTR pressed() { n++; digitalWrite(2, HIGH); }\nvoid setup() { Serial.begin(115200); pinMode(2, OUTPUT); pinMode(4, INPUT); attachInterrupt(digitalPinToInterrupt(4), pressed, RISING); delay(100); Serial.println(n); Serial.println(millis()); }\nvoid loop() { }");
  s.until(30 * kMs);
  CHECK_FALSE(s.high(2));
  s.machine.setLevel(4, true);
  s.until(30 * kMs + 10 * kUs);
  CHECK(s.high(2));
  s.machine.setLevel(4, false);
  s.until(50 * kMs);
  s.machine.setLevel(4, true);
  s.until(120 * kMs);
  CHECK(s.machine.takeOutput() == "2\r\n100\r\n");
}

TEST_CASE("pulseIn measures a pulse", "[mcu]") {
  Sketch s("void setup() { Serial.begin(115200); pinMode(4, INPUT); Serial.println(pulseIn(4, HIGH)); Serial.println(pulseIn(4, HIGH, 5000)); Serial.println(millis()); }\nvoid loop() { }");
  s.until(10 * kMs);
  s.machine.setLevel(4, true);
  s.until(10 * kMs + 580 * kUs);
  s.machine.setLevel(4, false);
  s.until(100 * kMs);
  CHECK(s.machine.takeOutput() == "580\r\n0\r\n15\r\n");
}

TEST_CASE("Serial sends as fast as its speed allows, and receives", "[mcu]") {
  Sketch s("void setup() { Serial.begin(9600); }\nvoid loop() { Serial.print(\"0123456789\"); }");
  s.until(Sketch::kSecond);
  const std::size_t count = s.machine.takeOutput().size();
  CHECK(count > 960);
  CHECK(count < 960 + 150);

  Sketch r("void setup() { Serial.begin(115200); }\nvoid loop() { if (Serial.available()) { String s = Serial.readStringUntil('\\n'); s.trim(); if (s == \"on\") Serial.print(\"ON!\"); else { Serial.print(Serial.parseInt()); Serial.print((char)Serial.read()); } } }");
  r.until(10 * kMs);
  CHECK(r.machine.takeOutput().empty());
  r.machine.receive("on\r\n");
  r.until(20 * kMs);
  CHECK(r.machine.takeOutput() == "ON!");
  r.machine.receive("number\n x-15;");
  r.until(30 * kMs);
  CHECK(r.machine.takeOutput() == "-15;");
  r.machine.receive("abc"); // without the end: after a second
  r.until(500 * kMs);
  CHECK(r.machine.takeOutput().empty());
  r.until(3 * Sketch::kSecond);
  CHECK(r.machine.takeOutput().starts_with("0"));
}

TEST_CASE("ESP.restart begins again", "[mcu]") {
  Sketch s("int n = 0;\nvoid setup() { Serial.begin(115200); Serial.print(n); Serial.print(millis()); pinMode(2, OUTPUT); }\nvoid loop() { n++; delay(100); ESP.restart(); }");
  s.until(250 * kMs);
  CHECK(s.machine.takeOutput() == "000000");
}

TEST_CASE("a program that never waits does not block", "[mcu]") {
  Sketch s("void setup() { while (true); }\nvoid loop() { }");
  CHECK(s.machine.run(Sketch::kSecond, 1000) == mcu::Machine::Stop::Budget);
  CHECK(s.machine.time() < 100 * kUs);
  CHECK(s.machine.run(1 * kMs) == mcu::Machine::Stop::Time);
}

TEST_CASE("typical mistakes with pins are explained", "[mcu]") {
  const auto note = [](const std::string &body) {
    Sketch s("void setup() { " + body + " }\nvoid loop() { delay(1); }");
    s.until(10 * kMs);
    return s.machine.notes().empty() ? std::string() : s.machine.notes()[0].text;
  };
  CHECK(note("digitalWrite(4, HIGH);") == "pinMode(4, OUTPUT) is missing, so digitalWrite() does nothing at this pin.");
  CHECK(note("pinMode(34, OUTPUT);") == "GPIO 34 can only be an input. Use another pin.");
  CHECK(note("pinMode(35, INPUT_PULLUP);") == "GPIO 35 has no resistor inside for INPUT_PULLUP. Use one in the circuit.");
  CHECK(note("pinMode(99, OUTPUT);") == "The board has no GPIO 99.");
  CHECK(note("pinMode(7, OUTPUT);") == "GPIO 7 cannot be used: it belongs to the flash memory of the board.");
  CHECK(note("analogRead(5);") == "GPIO 5 cannot measure voltages. analogRead() works at GPIO 0, 2, 4, 12 to 15, 25 to 27, 32 to 36 and 39.");
  CHECK(note("Serial.println(1);") == "Serial.begin(115200) is missing in setup(), so nothing is sent.");
  CHECK(note("digitalRead(4);") == "pinMode(4, INPUT) is missing for digitalRead().");
  CHECK(note("pinMode(4, OUTPUT); analogWrite(4, 10); digitalWrite(4, LOW);").starts_with("GPIO 4 is used by analogWrite(), ledc or tone()."));
}

TEST_CASE("the RGB LED of a board, and what differs between the boards", "[mcu]") {
  const auto after = [](const std::string &body, const mcu::Board &board) {
    Sketch s("void setup() { " + body + " }\nvoid loop() { delay(1); }", board);
    s.until(10 * kMs);
    const auto c = s.machine.color();
    return std::to_string(c.red) + " " + std::to_string(c.green) + " " + std::to_string(c.blue) + (s.machine.notes().empty() ? "" : " " + s.machine.notes()[0].text);
  };
  for (const mcu::Board *board : {&mcu::esp32s3(), &mcu::esp32s2(), &mcu::esp32c3(), &mcu::esp32c6()}) {
    CAPTURE(board->name);
    CHECK(after("pinMode(LED_BUILTIN, OUTPUT); digitalWrite(LED_BUILTIN, HIGH);", *board) == "64 64 64");
    CHECK(after("digitalWrite(LED_BUILTIN, HIGH); digitalWrite(LED_BUILTIN, LOW);", *board) == "0 0 0");
    CHECK(after("rgbLedWrite(RGB_BUILTIN, 255, 20, 0);", *board) == "255 20 0");
    CHECK(after("neopixelWrite(PIN_RGB_LED, 0, RGB_BRIGHTNESS, 300);", *board) == "0 64 255");
    CHECK(after("rgbLedWrite(4, 1, 2, 3);", *board).starts_with("0 0 0 There is no RGB LED at GPIO 4."));
    CHECK(after("analogWrite(LED_BUILTIN, 9);", *board).starts_with("0 0 0 LED_BUILTIN is an RGB LED on this board."));
  }
  CHECK(after("rgbLedWrite(2, 1, 2, 3);", mcu::esp32()) == "0 0 0 This board has no RGB LED for rgbLedWrite().");
  CHECK(after("analogRead(30);", mcu::esp32s3()) == "0 0 0 GPIO 30 cannot be used: it belongs to the flash memory of the board.");
  CHECK(after("analogRead(21);", mcu::esp32s3()) == "0 0 0 GPIO 21 cannot measure voltages. analogRead() works at GPIO 1 to 20.");
  CHECK(after("analogRead(7);", mcu::esp32c3()) == "0 0 0 GPIO 7 cannot measure voltages. analogRead() works at GPIO 0 to 5.");
  CHECK(after("dacWrite(17, 9);", mcu::esp32s2()) == "0 0 0");
  CHECK(after("dacWrite(4, 9);", mcu::esp32s2()) == "0 0 0 dacWrite() works only at GPIO 17 and 18.");
  CHECK(after("dacWrite(4, 9);", mcu::esp32c3()).ends_with("This board has no DAC for dacWrite(). Use analogWrite()."));
  CHECK(after("pinMode(46, OUTPUT);", mcu::esp32s2()).ends_with("GPIO 46 can only be an input. Use another pin."));
  CHECK(after("ledcSetup(6, 1000, 8);", mcu::esp32c6()).ends_with("ledc has the channels 0 to 5 on this board."));
  CHECK(after("ledcSetup(6, 1000, 8);", mcu::esp32s3()) == "0 0 0");
}
