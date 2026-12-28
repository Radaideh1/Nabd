// SPDX-License-Identifier: GPL-3.0-or-later
#include "io/bridge.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace io {
namespace {

using core::Logic;

// Between these two a digital input keeps its value, so that a slow voltage
// gives one clean change.
constexpr double kLow = 2, kHigh = 3; // volts
constexpr int kStepsPerCheck = 20;    // between two questions whether to go on

} // namespace

Bridge::Bridge(const Circuit &circuit, const core::Registry &registry) : nets_(circuit.sharedNets()) {
  if (nets_.empty()) return;
  for (std::uint32_t p = 0; p < circuit.parts.size(); ++p) {
    const Circuit::Part &part = circuit.parts[p];
    const core::ComponentType &type = registry.get(part.type);
    const core::PinLayout layout = type.pins(part.params);
    for (std::uint32_t pin = 0; pin < part.nets.size(); ++pin) {
      if (!std::binary_search(nets_.begin(), nets_.end(), part.nets[pin])) continue;
      // The first `both` inputs are also the last outputs.
      if (pin >= layout.both && pin < layout.inputs) continue;
      const std::uint32_t output = pin < layout.both ? layout.outputs - layout.both + pin : pin - layout.inputs;
      outputs_.push_back({part.item, core::ComponentId{p}, output, part.nets[pin], type.pull});
    }
  }
}

double Bridge::setting(const Output &output, const core::Simulator &digital) const {
  const Logic value = output.pull != Logic::Z ? output.pull : digital.driven(output.component, output.output);
  return value == Logic::One ? 1 : value == Logic::Zero ? 0 : analog::kReleased;
}

std::vector<analog::Part> Bridge::parts(const core::Simulator &digital) const {
  std::vector<analog::Part> parts;
  for (const Output &o : outputs_) parts.push_back({o.pull != Logic::Z ? &analog::logicPull() : &analog::logicOutput(), {}, setting(o, digital), {o.net}});
  return parts;
}

std::vector<ItemId> Bridge::items() const {
  std::vector<ItemId> items;
  for (const Output &o : outputs_) items.push_back(o.item);
  return items;
}

void Bridge::restart(const core::Simulator &digital, const analog::Simulator &analog) {
  target_ = time_ = analog.time();
  tick_ = digital.now();
  fraction_ = 0;
}

Logic Bridge::levelOf(std::size_t shared, const core::Simulator &digital, const analog::Solution &solution) const {
  const std::uint32_t net = nets_[shared];
  if (const auto volts = solution.voltages.at(net)) {
    if (*volts > kHigh) return Logic::One;
    if (*volts < kLow) return Logic::Zero;
    const Logic before = digital.net(core::NetId{net});
    return before == Logic::Z ? Logic::X : before;
  }
  // Something drives it, but the circuit has no solution; or nothing does.
  const bool driven = std::any_of(outputs_.begin(), outputs_.end(), [&](const Output &o) { return o.net == net && setting(o, digital) != analog::kReleased; });
  return driven ? Logic::X : Logic::Z;
}

// Between them the nets keep the levels that they have.
std::vector<analog::Limit> Bridge::limits(const core::Simulator &digital, const Boards *boards) const {
  constexpr double kFar = std::numeric_limits<double>::infinity();
  std::vector<analog::Limit> limits;
  for (const std::uint32_t net : nets_) {
    const Logic level = digital.net(core::NetId{net});
    limits.push_back({net, level == Logic::Zero ? -kFar : kLow, level == Logic::One ? kFar : kHigh});
  }
  if (boards) boards->addLimits(limits);
  return limits;
}

bool Bridge::stepWithBoards(analog::Simulator &analog, Boards &boards, double until, bool exactly, std::span<const analog::Limit> limits, const Run &how) const {
  const auto observe = [&](double length) {
    if (how.observe) how.observe(length);
  };
  const double before = analog.time();
  double now = before;
  if (boards.mustStart()) {
    observe(0);
  } else if (analog.changesWithTime()) {
    // The circuit goes first, because the programs need to know when a level
    // changes. If one of them does something before, the step is taken back.
    analog.remember();
    if (!(exactly ? analog.stepExactly(until, limits) : analog.step(until, limits))) return false;
    now = analog.time();
    const double reached = now > before ? boards.run(now, how.goOn) : now;
    if (reached < now) {
      analog.goBack();
      for (double last = before; analog.stepExactly(reached); last = analog.time()) observe(analog.time() - last);
      now = reached;
    } else {
      observe(now - before);
    }
  } else {
    if (!(until > before)) return false;
    now = boards.run(until, how.goOn);
    analog.step(now);
    observe(analog.time() - before);
  }
  boards.takeLevels(analog.solution());
  if (boards.answer(now, analog.solution())) {
    std::vector<analog::Part> parts = analog.parts();
    boards.drive(parts);
    if (parts != analog.parts()) {
      const auto nets = static_cast<std::uint32_t>(analog.solution().voltages.size());
      analog.setCircuit(std::move(parts), nets);
      observe(0);
    }
    boards.takeLevels(analog.solution());
  }
  return true;
}

void Bridge::takeVoltages(core::Simulator &digital, const analog::Simulator &analog) const {
  for (std::size_t i = 0; i < nets_.size(); ++i) digital.hold(core::NetId{nets_[i]}, levelOf(i, digital, analog.solution()));
}

// True if an output changed, and the analog circuit with it.
bool Bridge::updateOutputs(const core::Simulator &digital, analog::Simulator &analog, const Run &how) const {
  const std::size_t first = analog.parts().size() - outputs_.size();
  const auto isOld = [&](std::size_t i) { return analog.parts()[first + i].setting != setting(outputs_[i], digital); };
  bool changed = false;
  for (std::size_t i = 0; i < outputs_.size(); ++i) changed = changed || isOld(i);
  if (!changed) return false;
  for (double before = analog.time(); analog.stepExactly(time_); before = analog.time())
    if (how.observe) how.observe(analog.time() - before);
  std::vector<analog::Part> parts = analog.parts();
  for (std::size_t i = 0; i < outputs_.size(); ++i) parts[first + i].setting = setting(outputs_[i], digital);
  const std::uint32_t nets = static_cast<std::uint32_t>(analog.solution().voltages.size());
  analog.setCircuit(std::move(parts), nets);
  if (how.observe) how.observe(0);
  return true;
}

void Bridge::run(core::Simulator &digital, analog::Simulator &analog, double seconds, const Run &asked) {
  Run how = asked;
  bool enough = false; // goOn() was asked and said no
  if (asked.goOn)
    how.goOn = [&] {
      enough = enough || !asked.goOn();
      return !enough;
    };
  Boards *const boards = how.boards && !how.boards->empty() ? how.boards : nullptr;
  const double end = target_ += seconds;
  const auto moveTo = [&](double time) {
    const double ticks = fraction_ + std::max(0.0, time - time_) * how.ticksPerSecond, whole = std::floor(ticks);
    tick_ += static_cast<core::Tick>(whole);
    fraction_ = ticks - whole;
    time_ = std::max(time_, time);
  };
  std::vector<analog::Limit> levels = limits(digital, boards);
  const auto take = [&] {
    takeVoltages(digital, analog);
    if (boards) boards->takeLevels(analog.solution());
    levels = limits(digital, boards);
  };
  for (int work = 1;; ++work) {
    if (enough || (work % kStepsPerCheck == 0 && how.goOn && !how.goOn())) {
      target_ = std::max(time_, analog.time());
      return;
    }
    const std::optional<core::Tick> next = digital.nextEvent();
    double event = std::numeric_limits<double>::infinity();
    if (next) event = *next <= tick_ ? time_ : time_ + (static_cast<double>(*next - tick_) - fraction_) / how.ticksPerSecond;

    // The analog circuit goes first. When a voltage passes a level, the digital
    // circuit follows to that moment.
    const double before = analog.time();
    if (boards ? stepWithBoards(analog, *boards, std::min(event, end), event <= end, levels, how) : analog.step(std::min(event, end), levels)) {
      if (boards) levels = limits(digital, boards);
      else if (how.observe) how.observe(analog.time() - before);
      bool passed = false;
      for (std::size_t i = 0; i < nets_.size(); ++i) passed = passed || levelOf(i, digital, analog.solution()) != digital.net(core::NetId{nets_[i]});
      if (!passed) continue;
      moveTo(analog.time());
      digital.runUntil(next ? std::min(tick_, std::max(digital.now(), *next - 1)) : tick_, std::numeric_limits<std::uint64_t>::max());
      take();
      continue;
    }
    if (event > end) {
      // Not further than the analog circuit, whose next step can end early.
      moveTo(std::min(end, analog.time()));
      digital.runUntil(std::min(tick_, next.value_or(tick_ + 1) - 1), std::numeric_limits<std::uint64_t>::max());
      return;
    }
    if (*next > tick_) {
      time_ = event;
      tick_ = *next;
      fraction_ = 0;
    }
    digital.runUntil(*next, std::numeric_limits<std::uint64_t>::max());
    if (updateOutputs(digital, analog, how)) take();
  }
}

} // namespace io
