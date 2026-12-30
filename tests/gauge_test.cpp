// SPDX-License-Identifier: GPL-3.0-or-later
// Programs in the style of tutorials, see docs/superpowers/plans/2026-12-29-program-gauge.md.
#include "sketch.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>

namespace {

std::string content(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file);
  return {std::istreambuf_iterator<char>(file), {}};
}

// Empty if it is translated and runs for a second without a mistake.
std::string mistakeIn(const std::string &source, const mcu::Files &files) {
  const mcu::Compiled compiled = mcu::compile(source, mcu::esp32(), files);
  if (!compiled.errors.empty()) return compiled.errors[0].text;
  mcu::Machine machine(compiled.program, mcu::esp32());
  for (;;) {
    switch (machine.run(Sketch::kSecond)) {
    case mcu::Machine::Stop::Voltage: machine.answer(1.0); break;
    case mcu::Machine::Stop::Bus: machine.answer(mcu::Reply{mcu::Reply::Kind::NoAnswer}); break;
    case mcu::Machine::Stop::Time: return "";
    case mcu::Machine::Stop::Ended: return machine.error() ? machine.error()->text : "ended";
    default: break;
    }
  }
}

} // namespace

TEST_CASE("the programs of the gauge that were accepted stay accepted", "[mcu][gauge]") {
  const std::set<int> accepted{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44};
  for (int number = 1; number <= 44; ++number) {
    const std::string name = (number < 10 ? "0" : "") + std::to_string(number) + ".ino";
    const std::filesystem::path folder(SKETCHES);
    const std::string mistake = mistakeIn(content(folder / name), number == 42 ? mcu::Files{{"pins.h", content(folder / "pins.h")}} : mcu::Files{});
    INFO(name << ": " << mistake);
    CHECK(mistake.empty() == accepted.contains(number)); // one more is a reason to add it here
  }
}
