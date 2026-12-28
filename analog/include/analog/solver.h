// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "analog/part_type.h"

#include <cstddef>
#include <memory>

namespace analog {

// Why a part of the circuit has no solution.
struct Fault {
  enum class Kind : std::uint8_t {
    MissingGround, // a closed circuit with a source, but no reference for 0 V
    ShortCircuit,  // sources or ammeters in a loop without any resistance
    NoCurrentPath, // a current source whose current cannot flow back
    Unsolvable,    // the numbers are too far apart for a result that can be trusted
  };
  Kind kind;
  std::vector<std::size_t> parts; // the cause, in rising order
  bool operator==(const Fault &) const = default;
};

struct Solution {
  std::vector<std::optional<double>> voltages; // for each net; empty if not determined
  std::vector<PartResult> parts;
  std::vector<Fault> faults;
};

// Follows a circuit through time, by modified nodal analysis. It starts at
// time 0 with empty capacitors and no current in the inductors.
//
// Areas that only meet at ground are solved one by one, so a fault in one of
// them leaves the results of the others. There is never a guessed number: what
// is not determined stays empty.
class Simulator {
public:
  Simulator();
  ~Simulator();
  Simulator(Simulator &&) noexcept;
  Simulator &operator=(Simulator &&) noexcept;

  // With the same types on the same nets, time and charges go on: a switch was
  // used or a value changed. Any other circuit starts again; returns true then.
  // Throws std::invalid_argument for parts that do not fit their type.
  bool setCircuit(std::vector<Part> parts, std::uint32_t netCount);
  const std::vector<Part> &parts() const;
  void restart();

  // Steps get shorter by themselves where something happens fast.
  void setLongestStep(double seconds);

  double time() const;
  // False if all values stay the same until the circuit is changed.
  bool changesWithTime() const;
  // Does one step, unless it would go beyond `until`; returns false then. The
  // steps do not depend on `until`. Where a voltage jumps, there are two steps
  // at one time: the values before and after.
  bool step(double until);
  const Solution &solution() const; // at time()

private:
  struct State;
  std::unique_ptr<State> state_;
};

// The values at time 0.
Solution solve(std::span<const Part> parts, std::uint32_t netCount);

} // namespace analog
