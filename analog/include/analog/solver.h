// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "analog/part_type.h"

#include <complex>
#include <cstddef>
#include <memory>
#include <span>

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
  std::vector<std::size_t> parts = {}; // the cause, in rising order
  bool operator==(const Fault &) const = default;
};

struct Solution {
  std::vector<std::optional<double>> voltages = {}; // for each net; empty if not determined
  std::vector<PartResult> parts = {};
  std::vector<Fault> faults = {};
};

// A net and the voltages between which nothing special happens on it.
struct Limit {
  std::uint32_t net;
  double lowest, highest;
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
  // A step on which a net leaves its limits is made as short as possible, so
  // that it ends right after that moment.
  bool step(double until, std::span<const Limit> limits = {});
  // The same, but ends exactly at `until`, with shorter steps if necessary:
  // for the moment at which setCircuit() changes something.
  bool stepExactly(double until, std::span<const Limit> limits = {});
  // For a look at what comes next: goBack() undoes the steps after remember(), as
  // long as setCircuit() was not called and no contact moved. The time has not
  // gone on when a contact moved, so a step that takes time can always be undone.
  void remember();
  void goBack();
  const Solution &solution() const; // at time()

  // The frequency response of the circuit as it stands: what the voltage from
  // `plus` to `minus` is for 1 V of the voltage source in part `source`, at each
  // of these frequencies, while all other sources stand still. Curved parts are
  // replaced by their slopes at the operating point, which is where the circuit
  // rests with the sources at their middle. So this is the answer to a small
  // signal. Empty if there is no such answer. The circuit is not moved.
  std::vector<std::complex<double>> response(std::size_t source, std::uint32_t plus, std::uint32_t minus, std::span<const double> hertz) const;

private:
  struct State;
  bool step(double until, bool exactly, std::span<const Limit> limits);
  std::unique_ptr<State> state_;
};

// The values at time 0.
Solution solve(std::span<const Part> parts, std::uint32_t netCount);

} // namespace analog
