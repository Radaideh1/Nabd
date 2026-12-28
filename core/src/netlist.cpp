// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/netlist.h"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace core {

NetId NetlistBuilder::addNet() {
  list_.pulls_.push_back(Logic::Z);
  return NetId{list_.netCount_++};
}

ComponentId NetlistBuilder::addComponent(const ComponentType &type, const Params &params,
                                         std::span<const NetId> pins) {
  const auto fail = [&type](std::string_view why) {
    throw std::invalid_argument(type.id + ": " + std::string(why));
  };

  Params p = params;
  if (p.delay == 0) p.delay = type.defaultDelay;
  if (p.delay > kMaxDelay) fail("delay out of range");
  if (type.check)
    if (const std::string_view error = type.check(p); !error.empty()) fail(error);

  const PinLayout layout = type.pins(p);
  if (pins.size() != layout.pins()) fail("wrong number of pins");
  for (const NetId net : pins)
    if (net != kNoNet && static_cast<std::uint32_t>(net) >= list_.netCount_) fail("unknown net");

  const auto id = static_cast<std::uint32_t>(list_.components_.size());
  list_.components_.push_back({.evaluate = type.evaluate,
                               .delay = p.delay,
                               .firstPin = static_cast<std::uint32_t>(list_.pinNets_.size()),
                               .inputs = layout.inputs,
                               .firstOutput = static_cast<std::uint32_t>(list_.outputNets_.size()),
                               .outputs = layout.outputs,
                               .firstState = list_.stateWords_,
                               .stateWords = type.stateWords,
                               .acceptsInput = type.acceptsInput});
  list_.params_.push_back(p);
  list_.stateWords_ += type.stateWords;
  list_.maxOutputs_ = std::max(list_.maxOutputs_, layout.outputs);

  for (std::size_t i = 0; i < pins.size(); ++i) {
    // An open pin gets a net of its own, so the hot path has no special case.
    const auto net = static_cast<std::uint32_t>(pins[i] == kNoNet ? addNet() : pins[i]);
    list_.pinNets_.push_back(net);
    if (i >= layout.inputs) list_.outputNets_.push_back(net);
    if (i >= layout.inputs && type.pull != Logic::Z) list_.pulls_[net] = resolve(list_.pulls_[net], type.pull);
  }
  for (std::uint32_t i = 0; i < layout.both; ++i) {
    const std::uint32_t net = list_.pinNets_[list_.components_.back().firstPin + i];
    list_.pinNets_.push_back(net);
    list_.outputNets_.push_back(net);
  }
  return ComponentId{id};
}

namespace {

struct Link {
  std::uint32_t net, item;
  auto operator<=>(const Link &) const = default;
};

// Groups the items by net. Duplicates disappear: a component that reads one
// net with two pins is listed once.
void group(std::vector<Link> links, std::uint32_t nets, std::vector<std::uint32_t> &start,
           std::vector<std::uint32_t> &items) {
  std::sort(links.begin(), links.end());
  links.erase(std::unique(links.begin(), links.end()), links.end());
  start.assign(std::size_t{nets} + 1, 0);
  items.clear();
  items.reserve(links.size());
  for (const Link &link : links) {
    ++start[link.net + 1];
    items.push_back(link.item);
  }
  for (std::size_t n = 0; n < nets; ++n) start[n + 1] += start[n];
}

} // namespace

Netlist NetlistBuilder::build() const {
  Netlist n = list_;
  std::vector<Link> drivers, readers;
  for (std::uint32_t o = 0; o < n.outputNets_.size(); ++o) drivers.push_back({n.outputNets_[o], o});
  for (std::uint32_t c = 0; c < n.components_.size(); ++c)
    for (std::uint32_t i = 0; i < n.components_[c].inputs; ++i)
      readers.push_back({n.pinNets_[n.components_[c].firstPin + i], c});
  group(std::move(drivers), n.netCount_, n.driverStart_, n.drivers_);
  group(std::move(readers), n.netCount_, n.readerStart_, n.readers_);
  return n;
}

} // namespace core
