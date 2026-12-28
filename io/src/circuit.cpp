// SPDX-License-Identifier: GPL-3.0-or-later
#include "io/circuit.h"

#include <algorithm>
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

Circuit findCircuit(const Document &doc, const core::Registry &registry) {
  std::map<ItemId, std::uint32_t> pinCounts;
  for (const auto &[id, component] : doc.components) {
    pinCounts[id] = registry.get(component.type).pins(component.params).pins();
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
  for (const auto &[id, component] : doc.components) {
    Circuit::Part part{id, component.type, component.params, {}};
    for (std::uint32_t p = 0; p < pinCounts[id]; ++p) {
      const WireEnd end = WireEnd::ofPin(id, p);
      part.nets.push_back(groups.contains(end) ? netOf(end) : Circuit::kOpen);
    }
    circuit.parts.push_back(std::move(part));
  }
  for (const auto &[id, wire] : doc.wires) circuit.wireNets[id] = netOf(wire.a);
  for (const auto &[id, junction] : doc.junctions) circuit.junctionNets[id] = netOf(WireEnd::ofJunction(id));
  return circuit;
}

core::Netlist buildNetlist(const Circuit &circuit, const core::Registry &registry) {
  core::NetlistBuilder builder;
  for (std::uint32_t n = 0; n < circuit.netCount; ++n) builder.addNet();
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
  std::vector<Driver> driverOf(circuit.netCount, Driver::None);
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
