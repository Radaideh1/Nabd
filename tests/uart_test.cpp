// SPDX-License-Identifier: GPL-3.0-or-later
// Serial1, Serial2 and SoftwareSerial: the levels at the pins of a program.
#include "sketch.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>
#include <vector>

namespace {

constexpr auto us = Sketch::kMicrosecond, ms = Sketch::kMillisecond;

// Two programs on the same wires: TX of each at RX of the other.
struct Pair {
  Pair(const std::string &a, const std::string &b, const mcu::Board &board = mcu::esp32()) : first(a, board), second(b, board) {
    first.machine.setLevel(16, true), second.machine.setLevel(16, true);
  }
  // Always the one that is behind goes on, at most 5 us ahead of the other, as in
  // Boards. A change waits until the other program is there, too.
  void until(mcu::Nanoseconds end) {
    while (first.machine.time() < end || second.machine.time() < end) {
      const bool one = first.machine.time() <= second.machine.time();
      Sketch &now = one ? first : second, &other = one ? second : first;
      auto &come = one ? toFirst : toSecond, &go = one ? toSecond : toFirst;
      while (!come.empty() && come.front().first <= now.machine.time()) {
        now.machine.setLevel(16, come.front().second, come.front().first);
        come.erase(come.begin());
      }
      mcu::Nanoseconds to = std::min(end, other.machine.time() + 5 * us);
      if (!come.empty()) to = std::min(to, come.front().first);
      const auto stop = now.machine.run(to);
      if (now.machine.error()) FAIL("line " << now.machine.error()->line << ": " << now.machine.error()->text);
      if (stop == mcu::Machine::Stop::Pin) go.emplace_back(now.machine.time(), now.high(17));
    }
  }
  Sketch first, second;
  std::vector<std::pair<mcu::Nanoseconds, bool>> toFirst, toSecond;
  std::string notes() const {
    std::string text;
    for (const mcu::Machine *m : {&first.machine, &second.machine})
      for (const mcu::Message &note : m->notes()) text += note.text + "\n";
    return text;
  }
};

std::string program(const std::string &setup, const std::string &loop = "") {
  return "void setup() { Serial.begin(2000000); " + setup + " }\nvoid loop() { " + loop + " }";
}
const std::string kOpen = "Serial2.begin(9600, SERIAL_8N1, 16, 17); ";

} // namespace

TEST_CASE("a byte becomes ten levels at the TX pin", "[uart]") {
  Sketch s(program(kOpen + "Serial2.write(0x53);"));
  REQUIRE(s.change() >= 0); // begin()
  while (!s.high(17)) REQUIRE(s.change() >= 0);
  const mcu::Nanoseconds start = s.change();
  CHECK(!s.high(17));
  // 0x53 is 1100 1010 with the lowest bit first, between a 0 and a 1.
  const std::vector<std::pair<int, bool>> expected{{1, true}, {3, false}, {5, true}, {6, false}, {7, true}, {8, false}, {9, true}};
  for (const auto &[bit, level] : expected) {
    const mcu::Nanoseconds at = s.change();
    CHECK(s.high(17) == level);
    CHECK(std::abs(at - start - bit * 1'000'000'000LL / 9600) < us);
  }
  CHECK(s.change() == -1);
}

TEST_CASE("two programs talk to each other", "[uart]") {
  for (const int baud : {9600, 115200, 921600}) {
    const std::string open = "Serial2.begin(" + std::to_string(baud) + ", SERIAL_8N1, 16, 17); ";
    Pair p(program(open + "delay(1); Serial2.println(\"Hello 42\"); Serial.print(Serial2.readStringUntil('\\n'));"), program(open, "if (Serial2.available()) { String s = Serial2.readStringUntil('\\n'); s.trim(); Serial2.println(s + \"!\"); }"));
    p.until(60 * ms);
    CHECK(p.first.machine.takeOutput() == "Hello 42!\r");
    CHECK(p.notes() == "");
  }
}

TEST_CASE("both directions can be used at once", "[uart]") {
  const std::string all = "for (int i = 0; i < 200; i++) Serial2.write(i); Serial2.flush(); delay(5); int sum = 0; Serial.print(Serial2.available()); while (Serial2.available()) sum += Serial2.read(); Serial.print(' '); Serial.print(sum);";
  Pair p(program("Serial2.begin(115200, SERIAL_8N1, 16, 17); delay(1); " + all), program("Serial2.begin(115200, SERIAL_8N1, 16, 17); delay(1); " + all));
  p.until(100 * ms);
  CHECK(p.first.machine.takeOutput() == "200 19900");
  CHECK(p.second.machine.takeOutput() == "200 19900");
}

TEST_CASE("other forms of a byte", "[uart]") {
  for (const char *form : {"SERIAL_7E1", "SERIAL_8E1", "SERIAL_8O2", "SERIAL_5N1", "SERIAL_8N2"}) {
    const std::string open = std::string("Serial2.begin(9600, ") + form + ", 16, 17); ";
    Pair p(program(open + "delay(1); for (int i = 0; i < 32; i++) Serial2.write(i * 7 % 32);"), program(open + "delay(60); bool good = Serial2.available() == 32; for (int i = 0; i < 32; i++) good = good && Serial2.read() == i * 7 % 32; Serial.print(good);"));
    p.until(80 * ms);
    INFO(form);
    CHECK(p.second.machine.takeOutput() == "1");
    CHECK(p.second.machine.notes().empty());
  }
}

TEST_CASE("two different speeds give other letters and a message", "[uart]") {
  for (const auto &[one, two] : {std::pair(9600, 115200), std::pair(115200, 9600), std::pair(9600, 19200), std::pair(9600, 4800)}) {
    Pair p(program("Serial2.begin(" + std::to_string(one) + ", SERIAL_8N1, 16, 17); delay(1); Serial2.print(\"Hello, how are you?\");"),
           program("Serial2.begin(" + std::to_string(two) + ", SERIAL_8N1, 16, 17); delay(50); Serial.print(Serial2.readString());"));
    p.until(1500 * ms);
    CHECK(p.second.machine.takeOutput().find("Hello") == std::string::npos);
    REQUIRE(p.second.machine.notes().size() == 1);
    CHECK(p.second.machine.notes()[0].text == "Serial2 receives something that does not fit " + std::to_string(two) + " baud. Both sides need the same speed.");
  }
}

TEST_CASE("bytes that nobody reads are lost, and there is a message", "[uart]") {
  Pair p(program("Serial2.begin(115200, SERIAL_8N1, 16, 17); delay(1); for (int i = 0; i < 300; i++) Serial2.write(i);"), program("Serial2.begin(115200, SERIAL_8N1, 16, 17); delay(100); Serial.print(Serial2.available());"));
  p.until(120 * ms);
  CHECK(p.second.machine.takeOutput() == "256");
  REQUIRE(p.second.machine.notes().size() == 1);
  CHECK(p.second.machine.notes()[0].text.starts_with("Serial2 has room for 256 bytes"));

  Pair more(program("Serial2.begin(115200, SERIAL_8N1, 16, 17); delay(1); for (int i = 0; i < 300; i++) Serial2.write(i);"), program("Serial2.setRxBufferSize(1024); Serial2.begin(115200, SERIAL_8N1, 16, 17); delay(100); Serial.print(Serial2.available());"));
  more.until(120 * ms);
  CHECK(more.second.machine.takeOutput() == "300");
}

TEST_CASE("sending waits only when many bytes wait already", "[uart]") {
  // 10 bits for a byte: 128 wait and one is on its way.
  CHECK(outputOf("Serial2.begin(9600); unsigned long t = micros(); for (int i = 0; i < 100; i++) Serial2.write('a'); Serial.print(micros() - t < 1000); t = millis(); Serial2.flush(); Serial.print(' '); Serial.print(millis() - t);") == "1 104");
  CHECK(outputOf("Serial2.begin(9600); unsigned long t = millis(); for (int i = 0; i < 229; i++) Serial2.write('a'); Serial.print(millis() - t);") == "104");
}

TEST_CASE("the functions that read wait for more", "[uart]") {
  const std::string sends = program(kOpen + "delay(10); Serial2.print(\"x=-12.5;\"); delay(50); Serial2.print(\"77 rest\");");
  Pair p(sends, program(kOpen + "Serial2.setTimeout(200); Serial.print(Serial2.find(\"x=\")); Serial.print(Serial2.parseFloat()); Serial.print(' '); Serial.print(Serial2.parseInt()); uint8_t b[10]; Serial.print(' '); Serial.print(Serial2.readBytes(b, 10)); Serial.print((char)b[1]);"));
  p.until(1000 * ms);
  CHECK(p.second.machine.takeOutput() == "1-12.50 77 5r");
}

TEST_CASE("Serial and Serial2 fit where a Stream is needed", "[uart]") {
  CHECK(outputOf("greet(Serial, 3); greet(Serial2, 4); talk = &Serial; talk->print(\"!\");", "Stream *talk;\nvoid greet(Stream &to, int n) { to.print(\"n=\"); to.println(n); to.printf(\"%03d\\n\", n); }") == "n=3\n003\n![Serial2.begin(9600) is missing in setup(), so nothing is sent.]");
}

TEST_CASE("mistakes with serial ports", "[uart]") {
  const auto note = [](const std::string &body, const mcu::Board &board = mcu::esp32()) {
    Sketch s("void setup() { " + body + " }\nvoid loop() { delay(1000); }", board);
    s.until(ms);
    return s.machine.notes().empty() ? std::string() : s.machine.notes()[0].text;
  };
  CHECK(note("Serial1.begin(9600, SERIAL_8N1, 16, 34);") == "GPIO 34 can only be an input. Use another pin.");
  CHECK(note("Serial1.begin(9600, SERIAL_8N1, 16, 16);") == "Serial1 needs two different pins for RX and TX.");
  CHECK(note("Serial1.begin(9600, SERIAL_8N1, 34, 17);").empty());
  CHECK(note("Serial1.begin(0);") == "Serial1.begin() needs a speed, for example 9600.");
  CHECK(note("Serial1.begin(9600, SERIAL_8N1, 16, 17); pinMode(17, OUTPUT);").starts_with("pinMode(17) takes this pin away from Serial1."));
  CHECK(note("Serial1.begin(9600, SERIAL_8N1, 16, 17); digitalWrite(17, LOW);").starts_with("GPIO 17 is used by a serial port."));

  const mcu::Compiled c3 = mcu::compile("void setup() { Serial2.begin(9600); }\nvoid loop() { }", mcu::esp32c3());
  REQUIRE(c3.errors.size() == 1);
  CHECK(c3.errors[0].text.starts_with("The ESP32-C3 has no Serial2. Use Serial1 with any two pins"));
  CHECK(note("Serial1.begin(9600);", mcu::esp32c3()).empty());
}

TEST_CASE("each board has its usual pins for the ports", "[uart]") {
  const auto pins = [](const char *name, const mcu::Board &board) {
    Sketch s(std::string("void setup() { ") + name + ".begin(9600); }\nvoid loop() { delay(1000); }", board);
    s.until(ms);
    REQUIRE(s.machine.ports().size() == 1);
    return std::pair(s.machine.ports()[0].rx, s.machine.ports()[0].tx);
  };
  CHECK(pins("Serial1", mcu::esp32()) == std::pair(26, 27));
  CHECK(pins("Serial2", mcu::esp32()) == std::pair(4, 25));
  CHECK(pins("Serial2", mcu::esp32s3()) == std::pair(19, 20));
  CHECK(pins("Serial1", mcu::esp32s2()) == std::pair(4, 5));
  CHECK(pins("Serial1", mcu::esp32c3()) == std::pair(18, 19));
  CHECK(pins("Serial1", mcu::esp32c6()) == std::pair(4, 5));
}

TEST_CASE("SoftwareSerial is one more port", "[uart]") {
  Pair p("#include <SoftwareSerial.h>\nSoftwareSerial port(16, 17);\n" + program("port.begin(9600); delay(1); port.println(\"one\");"), program(kOpen + "Serial.print(Serial2.readStringUntil('\\r'));"));
  p.until(50 * ms);
  CHECK(p.second.machine.takeOutput() == "one");
}

TEST_CASE("the machine tells what went over its ports", "[uart]") {
  Pair p(program(kOpen + "delay(1); Serial2.print(\"abc\"); Serial2.flush(); delay(10); Serial2.print(\"d\");"), program(kOpen));
  p.until(40 * ms);
  const std::vector<mcu::Talk> sent = p.first.machine.takeTalks(), got = p.second.machine.takeTalks();
  REQUIRE(sent.size() == 2);
  CHECK(sent[0].bus == mcu::Talk::Bus::Uart);
  CHECK(sent[0].port == 2);
  CHECK(sent[0].out == std::vector<std::uint8_t>{'a', 'b', 'c'});
  CHECK(std::abs(sent[0].end - sent[0].start - 30 * 1'000'000'000LL / 9600) < 2 * us);
  REQUIRE(got.size() == 2);
  CHECK(got[0].in == sent[0].out);
  CHECK(got[1].in == std::vector<std::uint8_t>{'d'});
  CHECK(p.first.machine.takeTalks().empty());
}

TEST_CASE("shiftOut and shiftIn move bits over two pins", "[uart]") {
  Sketch s("void setup() { pinMode(4, OUTPUT); pinMode(5, OUTPUT); shiftOut(4, 5, MSBFIRST, 0b10110001); shiftOut(4, 5, LSBFIRST, 0b10110001); }\nvoid loop() { delay(1000); }");
  std::string bits;
  for (bool before = false; s.change() >= 0; before = s.high(5))
    if (s.high(5) && !before) bits += s.high(4) ? '1' : '0';
  CHECK(bits == "1011000110001101");
}

TEST_CASE("a struct inside of a class has the name of both", "[uart]") {
  CHECK(outputOf("Meter::Data d; Meter m; m.read(d); Serial.print(d.value);", "class Meter { public: struct Data { int value; float other; }; void read(Data &data) { data.value = 7; last = data; } private: Data last; };") == "7");
}
