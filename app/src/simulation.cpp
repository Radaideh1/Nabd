// SPDX-License-Identifier: GPL-3.0-or-later
#include "simulation.h"

#include "core/components.h"

#include <algorithm>
#include <exception>
#include <utility>

namespace app {
namespace {

using core::Logic;

constexpr int kFrameMs = 16;
constexpr int kMaxSliceMs = 12;                 // work per frame
constexpr double kMaxCatchUp = 0.1;             // seconds, after the window was blocked
constexpr std::uint64_t kEventsPerCheck = 5000; // events between two looks at the time
constexpr core::Tick kFirstCheck = 200;         // ticks

} // namespace

Simulation::Simulation(QObject *parent) : QObject(parent), nextCheck_(kFirstCheck) {
  core::registerComponents(registry_);
  timer_.setInterval(kFrameMs);
  timer_.setTimerType(Qt::PreciseTimer);
  connect(&timer_, &QTimer::timeout, this, [this] { advance(static_cast<double>(sinceTick_.restart()) / 1000); });
}

void Simulation::setDocument(const io::Document &doc) {
  // An id can come back as another component after an undo.
  const auto gone = [&](io::ItemId id) {
    const auto it = doc.components.find(id);
    return it == doc.components.end() || (it->second.type != "switch" && it->second.type != "button" && it->second.type != "pulser");
  };
  std::erase_if(positions_, [&](const auto &p) { return gone(p.first); });
  std::erase_if(released_, gone);
  std::erase_if(numbers_, [&](const auto &n) {
    const auto it = doc.components.find(n.first);
    return it == doc.components.end() || it->second.type != "hexkey";
  });
  try {
    io::Circuit next = io::findCircuit(doc, registry_);
    const bool sameParts = simulator_ && next.parts == circuit_.parts;
    if (!sameParts) simulator_.emplace(io::buildNetlist(next, registry_));
    circuit_ = std::move(next);
    if (!sameParts) {
      log_.clear();
      fraction_ = 0;
      for (const auto &[id, value] : positions_)
        simulator_->setInput(core::ComponentId{*circuit_.partOf(id)}, value);
      for (const auto &[id, value] : numbers_) simulator_->setNumber(core::ComponentId{*circuit_.partOf(id)}, value);
      setUnstable({});
    }
  } catch (const std::exception &error) {
    // The editor cannot make such a document; a damaged one just stays dark.
    qWarning("The circuit cannot be simulated: %s", error.what());
    simulator_.reset();
    log_.clear();
    circuit_ = {};
    setUnstable({});
  }
  checkOutputs();
  emit valuesChanged();
}

void Simulation::checkOutputs() {
  const bool joined = io::hasJoinedOutputs(circuit_, registry_);
  if (joined == outputsJoined_) return;
  outputsJoined_ = joined;
  emit outputsJoinedChanged(joined);
}

void Simulation::clear() {
  simulator_.reset();
  log_.clear();
  circuit_ = {};
  positions_.clear();
  numbers_.clear();
  released_.clear();
  fraction_ = 0;
  setUnstable({});
  checkOutputs();
}

io::Document Simulation::withSwitchPositions(io::Document doc) const {
  for (auto &[id, component] : doc.components) {
    if (component.type == "switch")
      if (const auto position = inputPosition(id)) component.params.initial = *position;
    if (const auto it = numbers_.find(id); it != numbers_.end()) component.params.data = {static_cast<std::uint8_t>(it->second)};
  }
  return doc;
}

// --- Values ---

std::optional<Logic> Simulation::wireValue(io::ItemId wire) const {
  const auto it = circuit_.wireNets.find(wire);
  if (!simulator_ || it == circuit_.wireNets.end()) return std::nullopt;
  return simulator_->net(core::NetId{it->second});
}

std::optional<Logic> Simulation::junctionValue(io::ItemId junction) const {
  const auto it = circuit_.junctionNets.find(junction);
  if (!simulator_ || it == circuit_.junctionNets.end()) return std::nullopt;
  return simulator_->net(core::NetId{it->second});
}

std::optional<Logic> Simulation::pinValue(io::ItemId component, std::uint32_t pin) const {
  const auto part = circuit_.partOf(component);
  if (!simulator_ || !part || pin >= circuit_.parts[*part].nets.size()) return std::nullopt;
  return simulator_->pin(core::ComponentId{*part}, pin);
}

std::optional<std::uint32_t> Simulation::wireNet(io::ItemId wire) const {
  const auto it = circuit_.wireNets.find(wire);
  return it == circuit_.wireNets.end() ? std::nullopt : std::optional(it->second);
}

std::optional<std::uint32_t> Simulation::pinNet(io::ItemId component, std::uint32_t pin) const {
  const auto part = circuit_.partOf(component);
  if (!part || pin >= circuit_.parts[*part].nets.size() || circuit_.parts[*part].nets[pin] == io::Circuit::kOpen) return std::nullopt;
  return circuit_.parts[*part].nets[pin];
}

void Simulation::record(const std::set<std::uint32_t> &nets) {
  if (!simulator_) return;
  std::vector<core::NetId> watched;
  for (const std::uint32_t net : nets) watched.push_back(core::NetId{net});
  simulator_->watch(watched);
  log_.setNets(nets, *simulator_);
}

bool Simulation::hasType(io::ItemId component, const char *type) const {
  const auto part = circuit_.partOf(component);
  return part && circuit_.parts[*part].type == type;
}

std::optional<Logic> Simulation::inputPosition(io::ItemId component) const {
  if (!hasType(component, "switch") && !isButton(component)) return std::nullopt;
  const auto it = positions_.find(component);
  return it != positions_.end() ? it->second : circuit_.parts[*circuit_.partOf(component)].params.initial;
}

std::optional<unsigned> Simulation::number(io::ItemId component) const {
  if (!hasType(component, "hexkey")) return std::nullopt;
  if (const auto it = numbers_.find(component); it != numbers_.end()) return it->second;
  const auto &data = circuit_.parts[*circuit_.partOf(component)].params.data;
  return data.empty() ? 0 : data[0];
}

bool Simulation::wireUnstable(io::ItemId wire) const {
  const auto it = circuit_.wireNets.find(wire);
  return it != circuit_.wireNets.end() && unstableNets_.contains(it->second);
}

// --- Inputs ---

void Simulation::setInput(io::ItemId component, Logic value) {
  positions_[component] = value;
  if (simulator_) simulator_->setInput(core::ComponentId{*circuit_.partOf(component)}, value);
  emit valuesChanged();
}

void Simulation::toggle(io::ItemId component) {
  if (hasType(component, "switch")) setInput(component, *inputPosition(component) == Logic::One ? Logic::Zero : Logic::One);
}

void Simulation::pressButton(io::ItemId component) {
  if (!isButton(component)) return;
  released_.erase(component);
  setInput(component, Logic::One);
}

// A quick click can be over before the simulation has run at all. The button
// therefore goes up only after the next slice or step has seen it down.
void Simulation::releaseButton(io::ItemId component) {
  if (isButton(component)) released_.insert(component);
}

void Simulation::chooseNumber(io::ItemId component, unsigned number) {
  if (!hasType(component, "hexkey") || number > 15) return;
  numbers_[component] = number;
  if (simulator_) simulator_->setNumber(core::ComponentId{*circuit_.partOf(component)}, number);
  emit valuesChanged();
}

// --- Running ---

void Simulation::setRunning(bool on) {
  if (on == running()) return;
  sinceTick_.restart();
  on ? timer_.start() : timer_.stop();
  emit runningChanged(on);
}

void Simulation::setClockFrequency(double hertz) { clockFrequency_ = hertz; }

void Simulation::reset() {
  if (simulator_) {
    simulator_->reset();
    log_.restart(*simulator_);
  }
  fraction_ = 0;
  setUnstable({});
  emit valuesChanged();
}

void Simulation::step() {
  setRunning(false);
  if (!simulator_) return;
  simulator_->stepToChange();
  afterRun();
}

void Simulation::advance(double seconds) {
  if (!simulator_ || circuit_.parts.empty()) return;
  const double ticksPerSecond = clockFrequency_ * 2 * static_cast<double>(core::Params{}.halfPeriod);
  const double ticks = std::clamp(seconds, 0.0, kMaxCatchUp) * ticksPerSecond + fraction_;
  const core::Tick whole = static_cast<core::Tick>(ticks);
  fraction_ = ticks - static_cast<double>(whole);
  if (whole == 0) return;

  // A circuit too large for the chosen speed runs slower instead of blocking.
  const core::Tick target = simulator_->now() + whole;
  QElapsedTimer work;
  work.start();
  while (!simulator_->runUntil(target, kEventsPerCheck).reachedTime && work.elapsed() < kMaxSliceMs) {
  }
  afterRun();
}

void Simulation::afterRun() {
  log_.add(simulator_->takeChanges());
  for (const io::ItemId id : std::exchange(released_, {})) setInput(id, Logic::Zero);
  checkStability();
  emit valuesChanged();
}

// A long unsettled time can be an oscillation or just a long signal path. A
// copy of the simulation runs ahead to tell them apart.
void Simulation::checkStability() {
  const core::Tick busy = simulator_->now() - simulator_->lastSettled();
  if (busy < kFirstCheck) {
    nextCheck_ = kFirstCheck;
    setUnstable({});
    return;
  }
  if (busy < nextCheck_ || unstable()) return;
  nextCheck_ = busy * 2;
  core::Simulator ahead = *simulator_;
  const std::uint64_t budget = std::min<std::uint64_t>(2000 + 20 * circuit_.parts.size(), 300'000);
  std::set<std::uint32_t> nets;
  for (const core::NetId net : ahead.settle(budget).changingNets) nets.insert(static_cast<std::uint32_t>(net));
  setUnstable(std::move(nets));
}

void Simulation::setUnstable(std::set<std::uint32_t> nets) {
  const bool before = unstable();
  unstableNets_ = std::move(nets);
  if (unstable() != before) emit stabilityChanged(!before);
}

} // namespace app
