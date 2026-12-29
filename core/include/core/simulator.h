// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/event_queue.h"
#include "core/netlist.h"

#include <optional>
#include <utility>
#include <vector>

namespace core {

struct RunResult {
  bool reachedTime = false; // false: the event budget was used up first
  std::uint64_t events = 0;
};

enum class SettleStatus { Settled, DidNotSettle };

struct SettleResult {
  SettleStatus status = SettleStatus::Settled;
  std::uint64_t events = 0;
  // Only for DidNotSettle, in increasing order: the nets that changed in the
  // second half of the run or still have a change pending.
  std::vector<NetId> changingNets = {};
};

struct NetChange {
  Tick time;
  NetId net;
  Logic value;
  bool operator==(const NetChange &) const = default;
};

// Runs a netlist. One time step first applies all events due at that time and
// resolves the nets, then evaluates each affected component once.
//
// An event is one output change or one component timer. Budgets are checked
// between time steps, never inside one, so a call can exceed its budget by the
// events of a single step but always leaves a consistent circuit.
class Simulator {
public:
  explicit Simulator(Netlist netlist); // starts in the reset state

  // Time 0, outputs X, component state cleared. External inputs keep their
  // value: a switch does not move when the simulation restarts.
  void reset();

  // Drives a component whose type has acceptsInput. The change starts now and
  // appears on the net after the component's delay. Throws
  // std::invalid_argument for other components.
  void setInput(ComponentId component, Logic value);
  // The same for a component that takes a number, such as a key pad.
  void setNumber(ComponentId component, std::uint32_t number);

  // From now on the net has this value and not that of its outputs. For a net
  // that is part of a circuit outside of this engine. A reset keeps the value.
  void hold(NetId net, Logic value);
  // What an output drives, also on a net that is held.
  Logic driven(ComponentId component, std::uint32_t output) const;
  // When there is something to do next: now() after an input was changed.
  std::optional<Tick> nextEvent() const noexcept;

  // Processes everything up to and including `time` (at most kMaxTime).
  RunResult runUntil(Tick time, std::uint64_t eventBudget);

  // Runs until no output change is pending. Timers on the way do run, but a
  // waiting timer alone (an idle clock) does not count as unsettled.
  SettleResult settle(std::uint64_t maxEvents);

  // Runs whole time steps until one of them changes a net. False if nothing
  // is left to do, or if no net changed in `maxSteps` steps.
  bool stepToChange(std::uint32_t maxSteps = 10'000);

  // Records every change of these nets, in order of time, instead of those
  // given before. Throws std::out_of_range for an unknown net.
  void watch(const std::vector<NetId> &nets);
  // What was recorded since the last call.
  std::vector<NetChange> takeChanges() { return std::exchange(changes_, {}); }

  Tick now() const noexcept { return now_; }
  // The last time at which no output change was pending. It stays far behind
  // now() in a circuit that oscillates.
  Tick lastSettled() const noexcept { return lastSettled_; }
  Logic net(NetId net) const { return nets_.at(static_cast<std::uint32_t>(net)); }
  // Value of the net at a pin, also for pins that are not connected.
  Logic pin(ComponentId component, std::uint32_t pin) const;

private:
  void markComponent(std::uint32_t component) noexcept;
  void evaluateMarked() noexcept;
  void evaluate(std::uint32_t component) noexcept;
  std::uint64_t step() noexcept;

  Netlist netlist_;
  Tick now_ = 0;
  std::uint64_t totalEvents_ = 0;
  Tick lastSettled_ = 0;
  bool netsChanged_ = false; // by the last time step

  std::vector<Logic> nets_;
  std::vector<std::uint64_t> netChangedAt_; // totalEvents_ at the last change
  std::vector<std::uint8_t> held_;          // flag for each net
  std::vector<Logic> outputs_;              // value each output drives now
  std::vector<Logic> pending_;              // valid while the slot is queued
  std::vector<std::uint32_t> external_;
  std::vector<std::uint64_t> state_;

  EventQueue queue_; // slots: all outputs, then one timer per component
  std::uint32_t pendingOutputs_ = 0;

  // Work lists with a flag per item, so that nothing is listed twice.
  std::vector<std::uint32_t> markedNets_, markedComponents_;
  std::vector<std::uint8_t> netMarked_, componentMarked_;
  std::vector<Logic> requested_; // outputs of the component being evaluated

  std::vector<std::uint8_t> watched_; // flag for each net
  std::vector<NetChange> changes_;
};

} // namespace core
