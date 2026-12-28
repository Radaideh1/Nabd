// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "circuit.h"

#include <map>
#include <set>

namespace test {

inline const Chip &chipOf(std::string_view id) {
  for (const Chip &chip : chips())
    if (chip.id == id) return chip;
  throw std::invalid_argument("no such chip");
}

inline bool isPlus(std::string_view name) { return name == "VCC" || name == "VDD"; }
inline bool isGround(std::string_view name) { return name == "GND" || name == "VSS"; }

// A chip on a test board: a switch on every input that is not left open or tied
// to an output. A pin for both directions gets a switch that starts at Z.
struct Board {
  const Chip &chip;
  Circuit c;
  std::map<int, Circuit::Input> in;
  std::map<int, NetId> out;
  Simulator sim;

  explicit Board(std::string_view id, const std::set<int> &open = {}, const std::map<int, int> &ties = {}) : chip(chipOf(id)), sim(build(open, ties)) {
    for (const auto &[number, input] : in)
      if (isPlus(chip.pins[static_cast<std::size_t>(number) - 1].name)) sim.setInput(input.id, L1);
    settle(sim);
  }

  Simulator build(const std::set<int> &open, const std::map<int, int> &ties) {
    std::vector<NetId> nets(chip.pins.size(), kNoNet);
    const auto at = [&](int number) -> const ChipPin & { return chip.pins[static_cast<std::size_t>(number) - 1]; };
    for (int number = 1; number <= static_cast<int>(chip.pins.size()); ++number)
      if (at(number).output) nets[at(number).index] = out[number] = c.net();
    for (int number = 1; number <= static_cast<int>(chip.pins.size()); ++number) {
      if (at(number).output || open.contains(number)) continue;
      if (const auto tie = ties.find(number); tie != ties.end()) {
        nets[at(number).index] = out.at(tie->second);
        continue;
      }
      nets[at(number).index] = in.emplace(number, c.input(at(number).both ? LZ : L0)).first->second.net;
      if (at(number).both) out[number] = nets[at(number).index];
    }
    c.add(chip.id, nets);
    return c.simulator();
  }
  // Changes the pins at the same time.
  void set(const std::map<int, Logic> &values) {
    for (const auto &[number, v] : values) sim.setInput(in.at(number).id, v);
    settle(sim);
  }
  // Pins as a number, the first one is the lowest bit.
  void number(const std::vector<int> &pins, unsigned value) {
    std::map<int, Logic> values;
    for (std::size_t i = 0; i < pins.size(); ++i) values[pins[i]] = fromBool((value >> i & 1) != 0);
    set(values);
  }
  std::string read(const std::vector<int> &pins) {
    std::string text;
    for (const int p : pins) text += "01ZX"[static_cast<int>(sim.net(out.at(p)))];
    return text;
  }
  void pulse(int clock, Logic active = L1) {
    set({{clock, active}});
    set({{clock, invert(active)}});
  }
};

inline std::string bits(unsigned number, int count) {
  std::string text;
  for (int i = 0; i < count; ++i) text += (number >> i & 1) != 0 ? '1' : '0';
  return text;
}

} // namespace test
