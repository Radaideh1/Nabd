// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/basic_components.h"
#include "core/sequential_components.h"
#include "core/simulator.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_tostring.hpp>

#include <string>
#include <string_view>
#include <vector>

template <> struct Catch::StringMaker<core::Logic> {
  static std::string convert(core::Logic v) { return std::string(1, "01ZX"[static_cast<int>(v)]); }
};

namespace test {

using namespace core;

inline constexpr Logic L0 = Logic::Zero, L1 = Logic::One, LZ = Logic::Z, LX = Logic::X;
inline constexpr Logic kAll[] = {L0, L1, LZ, LX};

inline const Registry &registry() {
  static const Registry r = [] {
    Registry reg;
    registerBasicComponents(reg);
    registerSequentialComponents(reg);
    return reg;
  }();
  return r;
}

// Short way to write circuits: every part returns the net it drives.
struct Circuit {
  NetlistBuilder builder;

  NetId net() { return builder.addNet(); }

  ComponentId add(std::string_view type, const std::vector<NetId> &pins, Params p = {}) {
    return builder.addComponent(registry().get(type), p, pins);
  }

  struct Input {
    ComponentId id;
    NetId net;
  };
  Input input(Logic initial = L0) {
    const NetId n = net();
    return {add("switch", {n}, {.initial = initial}), n};
  }

  // Drives an existing net.
  void gateTo(NetId out, std::string_view type, std::vector<NetId> in, Tick delay = 1) {
    const auto count = static_cast<std::uint32_t>(in.size());
    in.push_back(out);
    add(type, in, {.inputs = count, .delay = delay});
  }
  NetId gate(std::string_view type, const std::vector<NetId> &in, Tick delay = 1) {
    const NetId out = net();
    gateTo(out, type, in, delay);
    return out;
  }

  Simulator simulator() const { return Simulator(builder.build()); }
};

inline void settle(Simulator &sim) {
  REQUIRE(sim.settle(1'000'000).status == SettleStatus::Settled);
}

inline Logic fromBool(bool b) { return b ? L1 : L0; }

} // namespace test
