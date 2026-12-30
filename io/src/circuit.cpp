// SPDX-License-Identifier: GPL-3.0-or-later
#include "io/boards.h"
#include "io/circuit.h"

#include <algorithm>
#include <set>
#include <stdexcept>

namespace io {
namespace {

// Groups wire ends that are connected.
class Groups {
public:
  std::size_t find(const WireEnd &end) {
    const auto [it, isNew] = index_.try_emplace(end, parent_.size());
    if (isNew) parent_.push_back(it->second);
    return root(it->second);
  }
  bool contains(const WireEnd &end) const { return index_.contains(end); }
  void join(const WireEnd &a, const WireEnd &b) {
    const std::size_t rootA = find(a), rootB = find(b);
    parent_[rootA] = rootB;
  }

private:
  std::size_t root(std::size_t i) {
    while (parent_[i] != i) i = parent_[i] = parent_[parent_[i]];
    return i;
  }
  std::map<WireEnd, std::size_t> index_;
  std::vector<std::size_t> parent_;
};

} // namespace

std::optional<std::uint32_t> Circuit::partOf(ItemId item) const {
  const auto it = std::lower_bound(parts.begin(), parts.end(), item, [](const Part &p, ItemId id) { return p.item < id; });
  if (it == parts.end() || it->item != item) return std::nullopt;
  return static_cast<std::uint32_t>(it - parts.begin());
}

std::optional<std::size_t> Circuit::analogPartOf(ItemId item) const {
  const auto it = std::lower_bound(analogItems.begin(), analogItems.end(), item);
  if (it == analogItems.end() || *it != item) return std::nullopt;
  return static_cast<std::size_t>(it - analogItems.begin());
}

std::vector<std::uint32_t> Circuit::sharedNets() const {
  std::set<std::uint32_t> nets;
  for (const analog::Part &part : analogParts)
    for (const std::uint32_t net : part.nets)
      if (net < digitalNets) nets.insert(net);
  return {nets.begin(), nets.end()};
}

std::uint32_t pinCount(const Component &component, const core::Registry &registry) {
  if (const analog::PartType *type = analog::findPartType(component.type)) return type->pins;
  return registry.get(component.type).pins(component.params).pins();
}

Circuit findCircuit(const Document &doc, const core::Registry &registry) {
  std::map<ItemId, std::uint32_t> pinCounts;
  for (const auto &[id, component] : doc.components) {
    pinCounts[id] = pinCount(component, registry);
  }

  Groups groups;
  for (const auto &[id, wire] : doc.wires) {
    for (const WireEnd &end : {wire.a, wire.b}) {
      const auto pins = pinCounts.find(end.item);
      const bool valid = end.kind == WireEnd::Kind::Pin ? pins != pinCounts.end() && end.pin < pins->second
                                                        : doc.junctions.contains(end.item);
      if (!valid) throw std::invalid_argument("wire " + std::to_string(id) + " ends nowhere");
    }
    groups.join(wire.a, wire.b);
  }

  Circuit circuit;
  std::map<std::size_t, std::uint32_t> numbers;
  const auto netOf = [&](const WireEnd &end) {
    const auto [it, isNew] = numbers.try_emplace(groups.find(end), circuit.netCount);
    if (isNew) ++circuit.netCount;
    return it->second;
  };
  const auto netsOf = [&](ItemId id) {
    std::vector<std::uint32_t> nets;
    for (std::uint32_t p = 0; p < pinCounts[id]; ++p) {
      const WireEnd end = WireEnd::ofPin(id, p);
      nets.push_back(groups.contains(end) ? netOf(end) : Circuit::kOpen);
    }
    return nets;
  };
  // Digital nets come first, so that analog parts do not change their numbers.
  std::set<std::size_t> analogGroups;
  for (const auto &[id, component] : doc.components) {
    if (!analog::findPartType(component.type)) {
      circuit.parts.push_back({id, component.type, component.params, netsOf(id)});
      continue;
    }
    for (std::uint32_t p = 0; p < pinCounts[id]; ++p)
      if (const WireEnd end = WireEnd::ofPin(id, p); groups.contains(end)) analogGroups.insert(groups.find(end));
  }
  for (const auto &[id, wire] : doc.wires)
    if (!analogGroups.contains(groups.find(wire.a))) netOf(wire.a);
  circuit.digitalNets = circuit.netCount;
  for (const auto &[id, component] : doc.components) {
    const analog::PartType *type = analog::findPartType(component.type);
    if (!type) continue;
    // A board without values is on the USB cable, as in earlier files.
    std::vector<double> values = component.values;
    if (values.empty() && findBoard(component.type))
      for (const analog::Parameter &p : type->parameters) values.push_back(p.standard);
    if (values.size() != type->parameters.size()) throw std::invalid_argument("component " + std::to_string(id) + " has the wrong number of values");
    double setting = 0;
    if (type->setting == analog::Setting::Switch) setting = component.params.initial == core::Logic::One ? 1 : 0;
    if (type->setting == analog::Setting::Slider && !component.params.data.empty()) setting = component.params.data[0] / 100.0;
    circuit.analogParts.push_back({type, std::move(values), setting, netsOf(id)});
    for (std::size_t i = 1; i < type->sliders(); ++i) circuit.analogParts.back().more.push_back(i < component.params.data.size() ? component.params.data[i] / 100.0 : type->quantityOf(i).start / 100.0);
    circuit.analogItems.push_back(id);
    circuit.analogWords.push_back({component.label, component.texts});
  }
  for (const auto &[id, wire] : doc.wires) circuit.wireNets[id] = netOf(wire.a);
  for (const auto &[id, junction] : doc.junctions) circuit.junctionNets[id] = netOf(WireEnd::ofJunction(id));
  return circuit;
}

core::Netlist buildNetlist(const Circuit &circuit, const core::Registry &registry) {
  core::NetlistBuilder builder;
  for (std::uint32_t n = 0; n < circuit.digitalNets; ++n) builder.addNet();
  std::vector<core::NetId> pins;
  for (const Circuit::Part &part : circuit.parts) {
    pins.clear();
    for (const std::uint32_t net : part.nets) pins.push_back(net == Circuit::kOpen ? core::kNoNet : core::NetId{net});
    builder.addComponent(registry.get(part.type), part.params, pins);
  }
  return builder.build();
}

// Kept this simple on purpose, see docs/decisions.md, entry 32.
bool hasJoinedOutputs(const Circuit &circuit, const core::Registry &registry) {
  enum class Driver : std::uint8_t { None, Tristate, Always };
  std::vector<Driver> driverOf(circuit.digitalNets, Driver::None);
  for (const Circuit::Part &part : circuit.parts) {
    // Pins for both directions are left out: they can always be Z.
    const core::ComponentType &type = registry.get(part.type);
    if (type.pull != core::Logic::Z) continue; // a resistor gives way to every output
    const std::size_t inputs = type.pins(part.params).inputs;
    for (std::size_t pin = inputs; pin < part.nets.size(); ++pin) {
      const bool shares = type.sharesNet && type.sharesNet(static_cast<std::uint32_t>(pin - inputs));
      const Driver driver = shares ? Driver::Tristate : Driver::Always;
      if (part.nets[pin] == Circuit::kOpen) continue;
      Driver &other = driverOf.at(part.nets[pin]);
      if (other != Driver::None && (other == Driver::Always || driver == Driver::Always)) return true;
      other = driver;
    }
  }
  return false;
}

} // namespace io
