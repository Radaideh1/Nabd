// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "analog/part_type.h"

#include <cstddef>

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

// Steady state of a circuit with constant sources, by modified nodal analysis.
// Areas that only meet at ground are solved one by one, so a fault in one of
// them leaves the results of the others. There is never a guessed number: what
// is not determined stays empty. Throws std::invalid_argument for parts that
// do not fit their type.
Solution solve(std::span<const Part> parts, std::uint32_t netCount);

} // namespace analog
