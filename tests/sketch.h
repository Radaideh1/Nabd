// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "mcu/machine.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

// An Arduino program without a circuit, for tests.
struct Sketch {
  static constexpr mcu::Nanoseconds kMicrosecond = 1000, kMillisecond = 1'000'000, kSecond = 1'000'000'000;

  explicit Sketch(const std::string &source, const mcu::Board &board = mcu::esp32()) : machine(translated(source, board), board) {}

  static std::shared_ptr<const mcu::Program> translated(const std::string &source, const mcu::Board &board) {
    mcu::Compiled result = mcu::compile(source, board);
    if (!result.errors.empty()) FAIL("line " << result.errors[0].line << ": " << result.errors[0].text);
    REQUIRE(result.program);
    return result.program;
  }

  // Runs, answers every question with `volts` and counts the changes of pins.
  void until(mcu::Nanoseconds time) {
    for (;;) {
      switch (machine.run(time)) {
      case mcu::Machine::Stop::Pin: ++changes; break;
      case mcu::Machine::Stop::Voltage: machine.answer(volts); break;
      case mcu::Machine::Stop::Bus: machine.answer(mcu::Reply{mcu::Reply::Kind::NoAnswer}); break;
      case mcu::Machine::Stop::Budget: break;
      case mcu::Machine::Stop::Time:
      case mcu::Machine::Stop::Ended: return;
      }
    }
  }
  // Until a pin changes; the time of it, or -1 if nothing happens for a minute.
  mcu::Nanoseconds change() {
    const mcu::Nanoseconds end = machine.time() + 60 * kSecond;
    for (;;) {
      const auto stop = machine.run(end);
      if (stop == mcu::Machine::Stop::Voltage) machine.answer(volts);
      else return stop == mcu::Machine::Stop::Pin ? machine.time() : -1;
    }
  }
  bool high(int pin) const { return machine.pin(pin).mode == mcu::PinState::Mode::Output && machine.pin(pin).volts > 3; }

  mcu::Machine machine;
  double volts = 0;
  int changes = 0;
};

// What a program writes that does everything in setup(). Lines end with \n here.
inline std::string outputOf(const std::string &body, const std::string &before = "") {
  Sketch s(before + "\nvoid setup() {\nSerial.begin(2000000);\n" + body + "\n}\nvoid loop() { delay(1000); }");
  s.until(20 * Sketch::kSecond);
  if (s.machine.error()) return "line " + std::to_string(s.machine.error()->line) + ": " + s.machine.error()->text;
  std::string text = s.machine.takeOutput(), result;
  for (const char c : text)
    if (c != '\r') result += c;
  for (const mcu::Message &note : s.machine.notes()) result += "[" + note.text + "]";
  return result;
}
