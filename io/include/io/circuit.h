// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "analog/part_type.h"
#include "core/netlist.h"
#include "io/document.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace io {

// The electrical content of a document, without positions. Nets are numbered
// by the first pin on them, so two drawings with the same connections give
// equal parts, however their wires run.
struct Circuit {
  static constexpr std::uint32_t kOpen = 0xFFFFFFFFu;

  struct Part {
    ItemId item = 0;
    std::string type;
    core::Params params;
    std::vector<std::uint32_t> nets; // for each pin; kOpen if not connected
    bool operator==(const Part &) const = default;
  };

  std::vector<Part> parts = {}; // digital ones, in order of item id
  std::vector<analog::Part> analogParts = {};
  std::vector<ItemId> analogItems = {}; // the same order
  struct Words { // what the user called it, and Component::texts
    std::string label = {};
    std::map<std::string, std::string> texts = {};
  };
  std::vector<Words> analogWords = {}; // the same order; can be left out at the end

  // Nets from digitalNets on belong to analog parts only. On a net below that
  // with an analog part both engines meet, see bridge.h.
  std::uint32_t digitalNets = 0;
  std::uint32_t netCount = 0;
  std::map<ItemId, std::uint32_t> wireNets = {};
  std::map<ItemId, std::uint32_t> junctionNets = {};

  // Number of the digital part, which is also its core::ComponentId.
  std::optional<std::uint32_t> partOf(ItemId item) const;
  std::optional<std::size_t> analogPartOf(ItemId item) const;
  // Nets with analog and digital parts, in rising order.
  std::vector<std::uint32_t> sharedNets() const;
};

// Throws std::invalid_argument for an unknown type.
std::uint32_t pinCount(const Component &component, const core::Registry &registry);

// Both throw std::invalid_argument for a document that makes no sense, such as
// an unknown component type or a wire that ends on a missing pin.
Circuit findCircuit(const Document &doc, const core::Registry &registry);
// The digital part of the circuit. Net n becomes core::NetId{n}.
core::Netlist buildNetlist(const Circuit &circuit, const core::Registry &registry);

// True when an output that always drives shares a net with another output. The
// net then gets X as soon as they differ. Only outputs that can be Z may share.
bool hasJoinedOutputs(const Circuit &circuit, const core::Registry &registry);

} // namespace io
