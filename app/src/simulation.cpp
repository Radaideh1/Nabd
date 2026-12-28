// SPDX-License-Identifier: GPL-3.0-or-later
#include "simulation.h"

#include "analog/value_text.h"
#include "core/components.h"

#include <algorithm>
#include <cmath>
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
constexpr unsigned kLastKey = 15, kSliderEnd = 100, kSliderStep = 10;

Simulation::Problem problemOf(analog::Fault::Kind kind) {
  switch (kind) {
  case analog::Fault::Kind::MissingGround: return Simulation::Problem::MissingGround;
  case analog::Fault::Kind::ShortCircuit: return Simulation::Problem::ShortCircuit;
  case analog::Fault::Kind::NoCurrentPath: return Simulation::Problem::NoCurrentPath;
  case analog::Fault::Kind::Unsolvable: break;
  }
  return Simulation::Problem::Unsolvable;
}

bool isPosition(const std::string &type) {
  const analog::PartType *part = analog::findPartType(type);
  return type == "switch" || type == "button" || type == "pulser" || (part && part->setting == analog::Setting::Switch);
}
bool isNumber(const std::string &type) {
  const analog::PartType *part = analog::findPartType(type);
  return type == "hexkey" || (part && part->setting == analog::Setting::Slider);
}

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
    return it == doc.components.end() || !isPosition(it->second.type);
  };
  std::erase_if(positions_, [&](const auto &p) { return gone(p.first); });
  std::erase_if(released_, gone);
  std::erase_if(numbers_, [&](const auto &n) {
    const auto it = doc.components.find(n.first);
    return it == doc.components.end() || !isNumber(it->second.type);
  });
  try {
    io::Circuit next = io::findCircuit(doc, registry_);
    const bool sameParts = simulator_ && next.parts == circuit_.parts && next.digitalNets == circuit_.digitalNets;
    if (!sameParts) simulator_.emplace(io::buildNetlist(next, registry_));
    circuit_ = std::move(next);
    if (!sameParts) {
      log_.clear();
      fraction_ = 0;
      for (const auto &[id, value] : positions_)
        if (const auto part = circuit_.partOf(id)) simulator_->setInput(core::ComponentId{*part}, value);
      for (const auto &[id, value] : numbers_)
        if (const auto part = circuit_.partOf(id)) simulator_->setNumber(core::ComponentId{*part}, value);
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
  solveAnalog();
  emit valuesChanged();
}

const analog::Part *Simulation::analogPart(io::ItemId component) const {
  const auto part = circuit_.analogPartOf(component);
  return part && *part < analogParts_.size() ? &analogParts_[*part] : nullptr;
}

bool Simulation::hasSetting(io::ItemId component, analog::Setting setting) const {
  const auto part = circuit_.analogPartOf(component);
  return part && circuit_.analogParts[*part].type->setting == setting;
}

void Simulation::solveAnalog() {
  std::vector<analog::Part> parts = circuit_.analogParts;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    if (const auto it = positions_.find(circuit_.analogItems[i]); it != positions_.end()) parts[i].setting = it->second == Logic::One ? 1 : 0;
    if (const auto it = numbers_.find(circuit_.analogItems[i]); it != numbers_.end()) parts[i].setting = it->second / 100.0;
  }
  // The nets of an unchanged circuit can still have other numbers.
  if (parts != analogParts_ || solution_.voltages.size() != circuit_.netCount) {
    analogParts_ = std::move(parts);
    solution_ = analog::solve(analogParts_, circuit_.netCount);
  }

  const std::vector<io::ItemId> mixed = circuit_.mixedItems();
  causes_ = {mixed.begin(), mixed.end()};
  Problem problem = mixed.empty() ? Problem::None : Problem::Mixed;
  if (mixed.empty() && !solution_.faults.empty()) {
    const analog::Fault::Kind kind = solution_.faults.front().kind; // one message at a time
    problem = problemOf(kind);
    for (const analog::Fault &fault : solution_.faults)
      if (fault.kind == kind)
        for (const std::size_t part : fault.parts) causes_.insert(circuit_.analogItems[part]);
  }
  if (problem == problem_) return;
  problem_ = problem;
  emit problemChanged(problem);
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
  solveAnalog();
}

io::Document Simulation::withSwitchPositions(io::Document doc) const {
  for (auto &[id, component] : doc.components) {
    if (component.type == "switch" || hasSetting(id, analog::Setting::Switch))
      if (const auto position = inputPosition(id)) component.params.initial = *position;
    if (const auto it = numbers_.find(id); it != numbers_.end()) component.params.data = {static_cast<std::uint8_t>(it->second)};
  }
  return doc;
}

// --- Values ---

std::optional<Logic> Simulation::wireValue(io::ItemId wire) const {
  const auto it = circuit_.wireNets.find(wire);
  if (!simulator_ || it == circuit_.wireNets.end() || it->second >= circuit_.digitalNets) return std::nullopt;
  return simulator_->net(core::NetId{it->second});
}

std::optional<Logic> Simulation::junctionValue(io::ItemId junction) const {
  const auto it = circuit_.junctionNets.find(junction);
  if (!simulator_ || it == circuit_.junctionNets.end() || it->second >= circuit_.digitalNets) return std::nullopt;
  return simulator_->net(core::NetId{it->second});
}

std::optional<Logic> Simulation::pinValue(io::ItemId component, std::uint32_t pin) const {
  const auto part = circuit_.partOf(component);
  if (!simulator_ || !part || pin >= circuit_.parts[*part].nets.size()) return std::nullopt;
  return simulator_->pin(core::ComponentId{*part}, pin);
}

// With digital parts in it, an analog circuit has no result that means anything.
std::optional<double> Simulation::wireVoltage(io::ItemId wire) const {
  const auto it = circuit_.wireNets.find(wire);
  if (problem_ == Problem::Mixed || it == circuit_.wireNets.end() || it->second < circuit_.digitalNets) return std::nullopt;
  return solution_.voltages.at(it->second);
}

std::string Simulation::reading(io::ItemId component) const {
  const analog::Part *part = analogPart(component);
  if (!part || !part->type->reading || problem_ == Problem::Mixed) return {};
  const auto value = part->type->reading(solution_.parts.at(*circuit_.analogPartOf(component)));
  return value ? analog::formatReading(*value, part->type->readingUnit) : std::string();
}

QString Simulation::details(io::ItemId component) const {
  const analog::Part *part = analogPart(component);
  if (!part || part->type->pins < 2 || problem_ == Problem::Mixed) return {};
  const analog::PartResult &result = solution_.parts.at(*circuit_.analogPartOf(component));
  QStringList list;
  const auto add = [&list](double value, const char *unit) { list << QString::fromStdString(analog::formatReading(std::abs(value), unit)); };
  if (const auto voltage = result.voltage()) add(*voltage, "V");
  if (part->type->pins == 2 && !result.currents.empty()) add(result.currents[0], "A");
  if (const auto power = result.power()) add(*power, "W");
  if (part->type->setting == analog::Setting::Slider) list << QString("%1 %").arg(std::lround(part->setting * 100));
  return list.join(", ");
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
  const auto it = positions_.find(component);
  if (hasSetting(component, analog::Setting::Switch))
    return it != positions_.end() ? it->second : core::fromBool(circuit_.analogParts[*circuit_.analogPartOf(component)].setting != 0);
  if (!hasType(component, "switch") && !isButton(component)) return std::nullopt;
  return it != positions_.end() ? it->second : circuit_.parts[*circuit_.partOf(component)].params.initial;
}

std::optional<unsigned> Simulation::number(io::ItemId component) const {
  const bool slider = hasSetting(component, analog::Setting::Slider);
  if (!slider && !hasType(component, "hexkey")) return std::nullopt;
  if (const auto it = numbers_.find(component); it != numbers_.end()) return it->second;
  if (slider) return static_cast<unsigned>(std::lround(circuit_.analogParts[*circuit_.analogPartOf(component)].setting * 100));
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
  if (const auto part = circuit_.partOf(component); part && simulator_) simulator_->setInput(core::ComponentId{*part}, value);
  else solveAnalog();
  emit valuesChanged();
}

void Simulation::toggle(io::ItemId component) {
  if (hasType(component, "switch") || hasSetting(component, analog::Setting::Switch))
    setInput(component, *inputPosition(component) == Logic::One ? Logic::Zero : Logic::One);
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
  const bool slider = hasSetting(component, analog::Setting::Slider);
  if ((!slider && !hasType(component, "hexkey")) || number > (slider ? kSliderEnd : kLastKey)) return;
  numbers_[component] = number;
  if (const auto part = circuit_.partOf(component); part && simulator_) simulator_->setNumber(core::ComponentId{*part}, number);
  else solveAnalog();
  emit valuesChanged();
}

// From the last one back to 0.
void Simulation::nextNumber(io::ItemId component) {
  const auto now = this->number(component);
  if (!now) return;
  if (hasSetting(component, analog::Setting::Slider)) chooseNumber(component, *now >= kSliderEnd ? 0 : std::min(kSliderEnd, *now + kSliderStep));
  else chooseNumber(component, *now >= kLastKey ? 0 : *now + 1);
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
