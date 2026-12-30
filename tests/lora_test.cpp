// SPDX-License-Identifier: GPL-3.0-or-later
// LoRa: what goes through the air, and two programs that talk with SX1276 and SX1262.
#include "station.h"

#include "net/air.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;

namespace {

net::Waves waves(const std::string &bytes, int spreading = 7) { return {433e6, 125e3, spreading, 0x12, 17, 36'000'000, bytes}; }

// VCC GND SCK MISO MOSI NSS RST DIO0, on nets from `first` on. `metres` is its place.
struct Radios : test::Bench {
  std::size_t radio(const char *type, std::uint32_t first, double metres = 0) {
    const std::size_t p = part(type, {1, 0, first, first + 1, first + 2, first + 3, first + 4, first + 5});
    circuit.analogParts[p].setting = metres / 10000;
    return p;
  }
  io::ItemId node(std::uint32_t first, const std::string &source) {
    return board(source, {{-1, 0}, {-2, 1}, {18, first}, {19, first + 1}, {23, first + 2}, {5, first + 3}, {14, first + 4}, {2, first + 5}});
  }
  std::string said(io::ItemId item) {
    const mcu::Machine *m = boards.machine(item);
    if (const auto &error = m->error()) FAIL("line " << error->line << ": " << error->text);
    return texts[item] += output(item);
  }
  std::map<io::ItemId, std::string> texts;
};

std::string sender(const std::string &setup, const std::string &begin = "433E6") {
  return "#include <LoRa.h>\nvoid setup() { Serial.begin(2000000); LoRa.setPins(5, 14, 2); if (!LoRa.begin(" + begin + ")) { Serial.println(\"no chip\"); return; } " + setup +
         " delay(50); unsigned long t = millis(); LoRa.beginPacket(); LoRa.print(\"temp=21\"); LoRa.endPacket(); Serial.println(millis() - t); }\nvoid loop() {}";
}
std::string receiver(const std::string &setup) {
  return "#include <LoRa.h>\nvoid setup() { Serial.begin(2000000); LoRa.setPins(5, 14, 2); LoRa.begin(433E6); " + setup +
         " }\nvoid loop() { int n = LoRa.parsePacket(); if (n) { String s; while (LoRa.available()) s += (char)LoRa.read(); Serial.print(s); Serial.print(' '); Serial.println(LoRa.packetRssi()); } delay(5); }";
}

} // namespace

TEST_CASE("the air carries a packet as far as it reaches", "[lora]") {
  net::Air air;
  const std::map<std::uint64_t, double> places{{1, 0}, {2, 1000}, {3, 9000}};
  air.send(1, waves("a"), 0);
  CHECK(air.next() == 36'000'000);
  CHECK(air.take(35'000'000, places).empty());
  const std::vector<net::Heard> heard = air.take(36'000'000, places);
  REQUIRE(heard.size() == 1); // the third one is too far for spreading factor 7
  CHECK(heard[0].to == 2);
  // 17 dBm, minus 25.2 dB at one metre for 433 MHz, minus 35 log10(1000).
  CHECK(heard[0].rssi == Approx(17 - 25.18 - 105).margin(0.1));
  CHECK(air.next() == net::kNever);
}

TEST_CASE("a higher spreading factor reaches farther, and two at once are lost", "[lora]") {
  net::Air air;
  const std::map<std::uint64_t, double> places{{1, 0}, {2, 3000}, {3, 10}};
  air.send(1, waves("far", 12), 0);
  CHECK(air.take(36'000'000, places).size() == 2);
  air.send(1, waves("x"), 100'000'000);
  air.send(3, waves("y"), 110'000'000);
  CHECK(air.take(200'000'000, places).empty());
}

TEST_CASE("a packet goes from one program to another", "[lora]") {
  for (const char *type : {"sx1276"}) {
    Radios r;
    r.radio(type, 10);
    r.radio(type, 20, 100);
    const io::ItemId a = r.node(10, sender("")), b = r.node(20, receiver(""));
    r.start();
    r.run(0.2);
    INFO(r.said(a));
    CHECK(r.said(b).starts_with("temp=21 -78")); // 17 - 25 - 35 log10(100)
  }
}

TEST_CASE("the time on air is what the formula of the maker gives", "[lora]") {
  Radios r;
  r.radio("sx1276", 10);
  const io::ItemId a = r.node(10, sender(""));
  r.start();
  r.run(0.3);
  // 7 bytes, SF7, 125 kHz, 4/5, no CRC: 8+4.25 and 8 + ceil(56 / 28) * 5 = 18 symbols
  // of 1.024 ms, 30.98 ms together.
  const double sent = std::stod(r.said(a));
  CHECK(sent >= 30);
  CHECK(sent <= 36);
}

TEST_CASE("other settings or too great a distance bring nothing, and it is said why", "[lora]") {
  const auto run = [](const std::string &heard, double metres) {
    Radios r;
    r.radio("sx1276", 10);
    const std::size_t far = r.radio("sx1276", 20, metres);
    const io::ItemId a = r.node(10, sender("")), b = r.node(20, receiver(heard));
    r.start();
    r.run(0.2);
    r.said(a);
    return std::pair(r.said(b), std::string(r.boards.trouble(r.circuit.analogItems[far], r.analog.time())));
  };
  const auto [sf, whySf] = run("LoRa.setSpreadingFactor(9);", 10);
  CHECK(sf == "");
  CHECK(whySf.find("spreading factor") != std::string::npos);
  const auto [word, whyWord] = run("LoRa.setSyncWord(0x34);", 10);
  CHECK(word == "");
  CHECK(whyWord.find("sync word") != std::string::npos);
  CHECK(run("", 10000).first == "");
}

TEST_CASE("an SX1262 with RadioLib and an SX1276 with LoRa.h understand each other", "[lora]") {
  Radios r;
  r.radio("sx1276", 10);
  r.part("sx1262", {1, 0, 20, 21, 22, 23, 24, 25, 26});
  const io::ItemId a = r.node(10, "#include <LoRa.h>\nvoid setup() { Serial.begin(2000000); LoRa.setPins(5, 14, 2); LoRa.begin(433E6); delay(100);\n"
                                  "LoRa.beginPacket(); LoRa.print(\"ping\"); LoRa.endPacket(); }\n"
                                  "void loop() { if (LoRa.parsePacket()) { String s; while (LoRa.available()) s += (char)LoRa.read(); Serial.println(s); } delay(5); }");
  const io::ItemId b = r.board("#include <RadioLib.h>\nSX1262 radio = new Module(5, 2, 14, 4);\n"
                               "void setup() { Serial.begin(2000000); Serial.println(radio.begin(433.0, 125.0, 7, 5, 0x12, 14));\n"
                               "String s; int state = radio.receive(s); Serial.println(state); Serial.println(s); Serial.println(radio.getRSSI() < 0 && radio.getRSSI() > -20);\n"
                               "delay(20); radio.transmit(\"pong\"); }\nvoid loop() {}",
                               {{-1, 0}, {-2, 1}, {18, 20}, {19, 21}, {23, 22}, {5, 23}, {14, 24}, {4, 25}, {2, 26}});
  r.start();
  r.run(1.0);
  CHECK(r.said(b) == "0\r\n0\r\nping\r\n1\r\n");
  CHECK(r.said(a) == "pong\r\n");
}
