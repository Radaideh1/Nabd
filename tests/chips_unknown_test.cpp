// SPDX-License-Identifier: GPL-3.0-or-later
#include "board.h"

#include <catch2/catch_template_test_macros.hpp>

#include <random>

using namespace test;

namespace {

// Inputs that would keep a chip cleared, loading or switched off most of the
// time are seldom at the active level, which is given here.
std::map<int, bool> rareInputs(const Chip &chip) {
  std::map<int, bool> rare;
  for (std::size_t i = 0; i < chip.pins.size(); ++i) {
    const ChipPin &pin = chip.pins[i];
    const std::string_view name = pin.name;
    const int number = static_cast<int>(i) + 1;
    if (pin.output || pin.both) continue;
    if (pin.activeLow || name == "SH/LD") rare[number] = false;
    for (const std::string_view end : {"CLR", "RST", "SET", "INH", "PE", "LE", "STR", "WE", "BI"})
      if (!pin.activeLow && name.ends_with(end)) rare[number] = true;
  }
  return rare;
}

struct Count {
  int wrong = 0, known = 0, unknown = 0;
};

// Replaces unknown inputs by all values they may have.
Count check(const Chip &chip, std::uint32_t seeds) {
  std::vector<int> inputs, outputs;
  for (std::size_t i = 0; i < chip.pins.size(); ++i) {
    const std::string_view name = chip.pins[i].name;
    if (isPlus(name) || isGround(name) || name == "NC") continue;
    if (!chip.pins[i].output) inputs.push_back(static_cast<int>(i) + 1);
    if (chip.pins[i].output || chip.pins[i].both) outputs.push_back(static_cast<int>(i) + 1);
  }
  const std::map<int, bool> rare = rareInputs(chip);
  // These two can drive both sides at once. That is a loop, which may never
  // settle when the sides differ, so only one direction is on here.
  const std::string_view id = chip.id;
  const bool oneDirection = id == "74242" || id == "74243";
  Count count;
  for (std::uint32_t seed = 0; seed < seeds; ++seed) {
    std::mt19937 rng(seed);
    std::vector<std::map<int, Logic>> plan(8);
    std::vector<Logic *> open;
    for (std::size_t s = 0; s < plan.size(); ++s)
      for (const int number : inputs) {
        bool value = rng() % 2 == 0;
        if (rare.contains(number)) value = (s == 0 || rng() % 5 == 0) == rare.at(number);
        plan[s][number] = fromBool(value);
        if (chip.pins[static_cast<std::size_t>(number) - 1].both && rng() % 2 == 0) plan[s][number] = LZ;
        else if (oneDirection && (number == 1 || number == 13)) plan[s][13] = plan[s][1];
        else if (s > 1 && open.size() < 4 && rng() % 12 == 0) open.push_back(&plan[s][number]);
      }
    const auto run = [&] {
      Board b(chip.id);
      std::string all;
      for (const auto &step : plan) {
        b.set(step);
        all += b.read(outputs);
      }
      return all;
    };
    for (Logic *v : open) *v = LX;
    const std::string result = run();
    for (std::uint32_t choice = 0; choice < 1u << open.size(); ++choice) {
      for (std::size_t k = 0; k < open.size(); ++k) *open[k] = fromBool((choice >> k & 1) != 0);
      const std::string exact = run();
      for (std::size_t i = 0; i < exact.size(); ++i) count.wrong += result[i] != 'X' && result[i] != exact[i];
    }
    for (const char v : result) ++(v == 'X' ? count.unknown : count.known);
  }
  return count;
}

} // namespace

// X must stand for every possible value, as for the other components. Several
// test cases, so that they can run at the same time.
TEMPLATE_TEST_CASE_SIG("unknown inputs of chips never give a wrong known value", "", ((std::size_t Part), Part), 0, 1, 2, 3) {
  Count all;
  for (std::size_t i = Part; i < chips().size(); i += 4) {
    const Chip &chip = chips()[i];
    CAPTURE(chip.id);
    const Count count = check(chip, 60);
    CHECK(count.wrong == 0);
    CHECK(count.known > 0);
    all.known += count.known;
    all.unknown += count.unknown;
  }
  CHECK(all.known > 30'000);
  CHECK(all.unknown > 3000);
}
