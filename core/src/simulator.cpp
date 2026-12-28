// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/simulator.h"

#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <utility>

namespace core {

Simulator::Simulator(Netlist netlist)
    : netlist_(std::move(netlist)), nets_(netlist_.netCount_), netChangedAt_(netlist_.netCount_), held_(netlist_.netCount_),
      outputs_(netlist_.outputNets_.size()), pending_(netlist_.outputNets_.size()),
      state_(netlist_.stateWords_),
      queue_(netlist_.outputNets_.size() + netlist_.components_.size()),
      netMarked_(netlist_.netCount_), componentMarked_(netlist_.components_.size()),
      requested_(netlist_.maxOutputs_), watched_(netlist_.netCount_) {
  external_.reserve(netlist_.params_.size());
  for (const Params &p : netlist_.params_) external_.push_back(p.data.empty() ? static_cast<std::uint32_t>(p.initial) : p.data[0]);
  markedNets_.reserve(netlist_.netCount_);
  markedComponents_.reserve(netlist_.components_.size());
  reset();
}

void Simulator::reset() {
  now_ = 0;
  totalEvents_ = 0;
  lastSettled_ = 0;
  netsChanged_ = false;
  changes_.clear();
  queue_.clear();
  pendingOutputs_ = 0;
  std::fill(state_.begin(), state_.end(), 0);
  std::fill(netChangedAt_.begin(), netChangedAt_.end(), 0);
  std::fill(outputs_.begin(), outputs_.end(), Logic::X);
  for (std::uint32_t net = 0; net < nets_.size(); ++net)
    if (!held_[net]) nets_[net] = Logic::Z;
  for (const std::uint32_t net : netlist_.outputNets_)
    if (!held_[net]) nets_[net] = Logic::X;
  // Evaluated once, at time 0, when the simulation is next run.
  for (std::uint32_t c = 0; c < netlist_.components_.size(); ++c) markComponent(c);
}

void Simulator::setInput(ComponentId component, Logic value) { setNumber(component, static_cast<std::uint32_t>(value)); }

void Simulator::setNumber(ComponentId component, std::uint32_t value) {
  const auto c = static_cast<std::uint32_t>(component);
  if (c >= netlist_.components_.size() || !netlist_.components_[c].acceptsInput)
    throw std::invalid_argument("setInput: the component has no external input");
  if (external_[c] == value) return;
  external_[c] = value;
  markComponent(c);
}

void Simulator::hold(NetId id, Logic value) {
  const auto net = static_cast<std::uint32_t>(id);
  if (held_.at(net) && nets_[net] == value) return;
  held_[net] = 1;
  if (nets_[net] == value) return;
  nets_[net] = value;
  netChangedAt_[net] = totalEvents_;
  if (watched_[net]) changes_.push_back({now_, id, value});
  for (std::uint32_t i = netlist_.readerStart_[net]; i < netlist_.readerStart_[net + 1]; ++i) markComponent(netlist_.readers_[i]);
}

Logic Simulator::driven(ComponentId component, std::uint32_t output) const {
  const Netlist::Component &c = netlist_.components_.at(static_cast<std::uint32_t>(component));
  if (output >= c.outputs) throw std::out_of_range("driven: no such output");
  return outputs_[c.firstOutput + output];
}

std::optional<Tick> Simulator::nextEvent() const noexcept {
  if (!markedComponents_.empty()) return now_;
  return queue_.empty() ? std::nullopt : std::optional(queue_.nextTime());
}

void Simulator::watch(const std::vector<NetId> &nets) {
  std::vector<std::uint8_t> watched(nets_.size());
  for (const NetId net : nets) watched.at(static_cast<std::uint32_t>(net)) = 1;
  watched_ = std::move(watched);
}

Logic Simulator::pin(ComponentId component, std::uint32_t pin) const {
  const Netlist::Component &c = netlist_.components_.at(static_cast<std::uint32_t>(component));
  if (pin >= c.inputs + c.outputs) throw std::out_of_range("pin: no such pin");
  return nets_[netlist_.pinNets_[c.firstPin + pin]];
}

void Simulator::markComponent(std::uint32_t c) noexcept {
  if (componentMarked_[c]) return;
  componentMarked_[c] = 1;
  markedComponents_.push_back(c);
}

void Simulator::evaluateMarked() noexcept {
  for (const std::uint32_t c : markedComponents_) {
    componentMarked_[c] = 0;
    evaluate(c);
  }
  markedComponents_.clear();
  if (pendingOutputs_ == 0) lastSettled_ = now_;
}

void Simulator::evaluate(std::uint32_t id) noexcept {
  const Netlist::Component &c = netlist_.components_[id];

  // Start from where each output is heading, so an output the component does
  // not set is left alone.
  for (std::uint32_t i = 0; i < c.outputs; ++i) {
    const std::uint32_t o = c.firstOutput + i;
    requested_[i] = queue_.contains(o) ? pending_[o] : outputs_[o];
  }

  EvalContext ctx;
  ctx.nets_ = nets_.data();
  ctx.inputNets_ = netlist_.pinNets_.data() + c.firstPin;
  ctx.inputCount_ = c.inputs;
  ctx.outputs_ = requested_.data();
  ctx.state_ = {state_.data() + c.firstState, c.stateWords};
  ctx.params_ = &netlist_.params_[id];
  ctx.now_ = now_;
  ctx.external_ = external_[id];
  c.evaluate(ctx);

  // Inertial delay, see docs/decisions.md.
  for (std::uint32_t i = 0; i < c.outputs; ++i) {
    const std::uint32_t o = c.firstOutput + i;
    const Logic value = requested_[i];
    if (queue_.contains(o)) {
      if (pending_[o] == value) continue; // keeps its original time
      queue_.cancel(o);
      --pendingOutputs_;
    }
    if (value == outputs_[o]) continue;
    pending_[o] = value;
    queue_.schedule(o, now_ + c.delay);
    ++pendingOutputs_;
  }

  if (ctx.wake_ != 0) {
    assert(ctx.wake_ > now_);
    queue_.schedule(static_cast<std::uint32_t>(outputs_.size()) + id, std::max(ctx.wake_, now_ + 1));
  }
}

std::uint64_t Simulator::step() noexcept {
  now_ = queue_.nextTime();
  std::uint64_t events = 0;

  // Phase 1: apply every event of this time, then resolve the touched nets.
  while (!queue_.empty() && queue_.nextTime() == now_) {
    const std::uint32_t slot = queue_.pop();
    ++events;
    if (slot >= outputs_.size()) {
      markComponent(slot - static_cast<std::uint32_t>(outputs_.size()));
      continue;
    }
    --pendingOutputs_;
    outputs_[slot] = pending_[slot];
    const std::uint32_t net = netlist_.outputNets_[slot];
    if (!netMarked_[net]) {
      netMarked_[net] = 1;
      markedNets_.push_back(net);
    }
  }
  totalEvents_ += events;
  netsChanged_ = false;

  for (const std::uint32_t net : markedNets_) {
    netMarked_[net] = 0;
    if (held_[net]) continue;
    Logic value = Logic::Z;
    for (std::uint32_t i = netlist_.driverStart_[net]; i < netlist_.driverStart_[net + 1]; ++i)
      value = resolve(value, outputs_[netlist_.drivers_[i]]);
    if (value == Logic::Z) value = netlist_.pulls_[net];
    if (value == nets_[net]) continue;
    nets_[net] = value;
    netChangedAt_[net] = totalEvents_;
    netsChanged_ = true;
    if (watched_[net]) changes_.push_back({now_, NetId{net}, value});
    for (std::uint32_t i = netlist_.readerStart_[net]; i < netlist_.readerStart_[net + 1]; ++i)
      markComponent(netlist_.readers_[i]);
  }
  markedNets_.clear();

  // Phase 2: all nets are final for this time, so evaluation order is free.
  evaluateMarked();
  return events;
}

RunResult Simulator::runUntil(Tick time, std::uint64_t eventBudget) {
  time = std::min(time, kMaxTime);
  RunResult result;
  evaluateMarked();
  while (!queue_.empty() && queue_.nextTime() <= time) {
    if (result.events >= eventBudget) return result;
    result.events += step();
  }
  now_ = std::max(now_, time);
  if (pendingOutputs_ == 0) lastSettled_ = now_;
  result.reachedTime = true;
  return result;
}

bool Simulator::stepToChange(std::uint32_t maxSteps) {
  evaluateMarked();
  for (std::uint32_t i = 0; i < maxSteps && !queue_.empty(); ++i) {
    step();
    if (netsChanged_) return true;
  }
  return false;
}

SettleResult Simulator::settle(std::uint64_t maxEvents) {
  SettleResult result;
  evaluateMarked();
  while (pendingOutputs_ > 0 && result.events < maxEvents) result.events += step();
  if (pendingOutputs_ == 0) return result;

  result.status = SettleStatus::DidNotSettle;
  const std::uint64_t recent = totalEvents_ - result.events / 2;
  std::vector<std::uint8_t> changing(nets_.size());
  for (std::size_t n = 0; n < nets_.size(); ++n) changing[n] = netChangedAt_[n] > recent;
  for (std::uint32_t o = 0; o < outputs_.size(); ++o)
    if (queue_.contains(o)) changing[netlist_.outputNets_[o]] = 1;
  for (std::uint32_t n = 0; n < changing.size(); ++n)
    if (changing[n]) result.changingNets.push_back(NetId{n});
  return result;
}

} // namespace core
