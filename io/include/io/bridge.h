// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "analog/solver.h"
#include "core/simulator.h"
#include "io/boards.h"
#include "io/circuit.h"

#include <functional>
#include <vector>

namespace io {

// Runs both engines on one circuit. A digital output on a net with analog parts
// is a voltage behind a resistance there, and the net gives its digital
// inputs a level that depends on its voltage.
class Bridge {
public:
  Bridge() = default;
  Bridge(const Circuit &circuit, const core::Registry &registry);

  // Nets on which both meet. Without one, the engines do not need a bridge.
  const std::vector<std::uint32_t> &nets() const { return nets_; }

  // Analog parts that stand for the digital outputs, as they are now, and the
  // component of each. They come after the parts of the circuit.
  std::vector<analog::Part> parts(const core::Simulator &digital) const;
  std::vector<ItemId> items() const;

  // Begins at the time that both have now, after one of them started again.
  void restart(const core::Simulator &digital, const analog::Simulator &analog);
  // Gives the voltages to the digital inputs, after the analog circuit changed.
  void takeVoltages(core::Simulator &digital, const analog::Simulator &analog) const;

  struct Run {
    double ticksPerSecond = 1000;
    // Called after each analog step, with its length.
    std::function<void(double)> observe;
    // Asked now and then; false ends the run early.
    std::function<bool()> goOn;
    // The programs in the circuit. Their pins must be in the analog parts, see
    // Boards::drive(), and they must have the levels.
    Boards *boards = nullptr;
  };
  // Lets `seconds` pass in both. The analog parts must be those of the circuit
  // followed by parts(). The result does not depend on how a time is divided.
  void run(core::Simulator &digital, analog::Simulator &analog, double seconds, const Run &how);

private:
  struct Output {
    ItemId item;
    core::ComponentId component;
    std::uint32_t output;
    std::uint32_t net;
    core::Logic pull; // of a pull resistor, else Z
  };
  double setting(const Output &output, const core::Simulator &digital) const;
  core::Logic levelOf(std::size_t shared, const core::Simulator &digital, const analog::Solution &solution) const;
  std::vector<analog::Limit> limits(const core::Simulator &digital, const Boards *boards) const;
  // One step of the analog circuit, and the boards with it. False if it would go
  // beyond `until`.
  bool stepWithBoards(analog::Simulator &analog, Boards &boards, double until, bool exactly, std::span<const analog::Limit> limits, const Run &how) const;
  bool updateOutputs(const core::Simulator &digital, analog::Simulator &analog, const Run &how) const;

  std::vector<std::uint32_t> nets_;
  std::vector<Output> outputs_;
  double target_ = 0;   // time that was asked for, in seconds of the analog engine
  double time_ = 0;     // up to which both are done; a little less
  core::Tick tick_ = 0; // the same in ticks,
  double fraction_ = 0; // and a part of one
};

} // namespace io
