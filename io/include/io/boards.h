// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "analog/solver.h"
#include "io/circuit.h"
#include "mcu/machine.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace io {

// A board that the user can place: which pin of the drawing is which one of the
// processor.
struct BoardType {
  std::string_view part; // id of its analog::PartType
  const mcu::Board &board;
  std::span<const int> pins; // for each pin of the part: the number for the program, or kNoGpio
  std::uint32_t enable;      // the pin that holds the processor in reset, or kNoEnable
  int led;                   // number of the pin with a plain LED on the board, or kNoGpio
  bool ledOnLow = false;     // it lights while the pin is LOW
  static constexpr std::uint32_t kNoEnable = UINT32_MAX;
};
inline constexpr int kNoGpio = -1;
const BoardType *findBoard(std::string_view part); // null for all other types

// The processors in a circuit. Each has a time of its own, which Bridge keeps
// together with that of the circuit.
class Boards {
public:
  // For each board that has a program without mistakes.
  using Programs = std::map<ItemId, std::shared_ptr<const mcu::Program>>;

  // Those that stay the same go on; one with another program starts at `now`.
  void set(const Circuit &circuit, const Programs &programs, double now);
  void restart(double now); // all of them
  bool empty() const { return boards_.empty(); }

  // Puts what the pins do now into the analog parts.
  void drive(std::vector<analog::Part> &parts) const;
  // The voltages between which the inputs keep their level.
  void addLimits(std::vector<analog::Limit> &limits) const;
  void takeLevels(const analog::Solution &solution);

  // Lets all of them run, but not much beyond the first moment that needs the
  // circuit. Returns that moment, or `until`. Asks `goOn` now and then, and
  // returns early when it says no.
  double run(double until, const std::function<bool()> &goOn);
  // An enable pin changed: answer() has to be called before run().
  bool mustStart() const;
  // Does what they wait for at this moment. True if pins changed.
  bool answer(double now, const analog::Solution &solution);

  mcu::Machine *machine(ItemId item); // null without a program
  const mcu::Machine *machine(ItemId item) const { return const_cast<Boards *>(this)->machine(item); }

private:
  struct One {
    ItemId item;
    std::size_t part; // in the analog circuit
    const BoardType *type;
    std::vector<std::uint32_t> nets;
    std::shared_ptr<const mcu::Program> program;
    std::optional<mcu::Machine> machine;
    double start = 0;
    bool held = false; // by the enable pin
    bool stopped = false; // it waits for answer()
    bool ended = false;   // by a mistake
    std::vector<bool> levels; // of each pin
    bool mustStart() const { return type->enable < levels.size() && held == levels[type->enable]; }
    bool active() const { return !held && (!ended || stopped); }
    double time() const { return start + static_cast<double>(machine->time()) * 1e-9; }
  };
  void begin(One &one, double now);
  std::vector<One> boards_;
};

} // namespace io
