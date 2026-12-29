// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bench.h"

#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace test {

inline constexpr std::uint32_t kPlus = 1, kSda = 2, kScl = 3, kData = 4;

// An ESP32 with 3.3 V on net 1 and sensors.
struct Station : Bench {
  io::ItemId esp = 0;
  std::string first; // all that it sent in numbers()
  std::size_t add(const char *type, std::vector<std::uint32_t> nets, std::vector<double> values = {}) {
    const std::size_t p = part(type, std::move(nets), std::move(values));
    circuit.analogParts[p].setting = circuit.analogParts[p].type->quantity.start / 100.0;
    for (const analog::Quantity &q : circuit.analogParts[p].type->more) circuit.analogParts[p].more.push_back(q.start / 100.0);
    return p;
  }
  std::size_t onBus(const char *type, double address = 0) {
    const auto count = analog::findPartType(type)->parameters.size();
    return add(type, {kPlus, 0, kScl, kSda}, std::vector<double>(count, address));
  }
  void program(const std::string &before, const std::string &setup, const std::string &loop, std::vector<std::pair<int, std::uint32_t>> more = {}) {
    std::vector<std::pair<int, std::uint32_t>> wires{{-1, 0}, {-2, kPlus}};
    wires.insert(wires.end(), more.begin(), more.end());
    esp = board(before + "\nvoid setup() { Serial.begin(2000000); " + setup + " }\nvoid loop() { " + loop + " }", wires);
    start();
  }
  // Runs until a line arrived that was sent after now, and gives its numbers.
  std::vector<double> numbers(double seconds = 5) {
    output(esp);
    std::string text;
    for (double t = 0; t < seconds; t += 0.05) {
      run(0.05);
      if (const auto &error = boards.machine(esp)->error()) FAIL("line " << error->line << ": " << error->text);
      text += output(esp);
      first = text;
      if (const std::size_t end = text.rfind('\n'); end != std::string::npos && end > 0) {
        const std::size_t before = text.rfind('\n', end - 1);
        if (before == std::string::npos) continue; // the first line can be from before
        std::istringstream line(text.substr(before + 1, end - before - 1));
        std::vector<double> all;
        for (std::string word; line >> word;) all.push_back(word == "nan" ? std::nan("") : std::stod(word));
        return all;
      }
    }
    throw std::runtime_error("no line: " + text + notes());
  }
  std::string notes() {
    std::string text;
    for (const mcu::Message &n : boards.machine(esp)->notes()) text += "[" + n.text + "]";
    return text;
  }
};
inline const std::vector<std::pair<int, std::uint32_t>> kBus{{21, kSda}, {22, kScl}};

} // namespace test
