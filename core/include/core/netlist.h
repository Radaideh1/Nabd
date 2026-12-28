// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/component_type.h"

#include <initializer_list>
#include <span>
#include <vector>

namespace core {

enum class NetId : std::uint32_t {};
enum class ComponentId : std::uint32_t {};

// Given for a pin that is not connected: an input then reads Z.
inline constexpr NetId kNoNet{0xFFFFFFFFu};

// A finished circuit in flat arrays, made by NetlistBuilder and run by
// Simulator. It keeps no reference to the registry.
class Netlist {
public:
  std::size_t netCount() const noexcept { return netCount_; }
  std::size_t componentCount() const noexcept { return components_.size(); }

private:
  friend class NetlistBuilder;
  friend class Simulator;

  struct Component {
    void (*evaluate)(EvalContext &);
    Tick delay;
    std::uint32_t firstPin; // into pinNets_: inputs, then outputs
    std::uint32_t inputs;
    std::uint32_t firstOutput; // number of its first output in the circuit
    std::uint32_t outputs;
    std::uint32_t firstState;
    std::uint32_t stateWords;
    bool acceptsInput;
  };

  std::uint32_t netCount_ = 0;
  std::uint32_t stateWords_ = 0;
  std::uint32_t maxOutputs_ = 0;
  std::vector<Component> components_;
  std::vector<Params> params_;
  std::vector<std::uint32_t> pinNets_;
  std::vector<std::uint32_t> outputNets_; // net of each output

  // For net n: entries [start[n], start[n + 1]) of the matching list.
  std::vector<std::uint32_t> driverStart_, drivers_; // outputs driving the net
  std::vector<std::uint32_t> readerStart_, readers_; // components reading it
  std::vector<Logic> pulls_; // value of each net while nothing drives it
};

class NetlistBuilder {
public:
  NetId addNet();

  // `pins` holds one net per pin, see PinLayout. Throws std::invalid_argument
  // for unusable params, a wrong number of pins or an unknown net.
  ComponentId addComponent(const ComponentType &type, const Params &params,
                           std::span<const NetId> pins);
  ComponentId addComponent(const ComponentType &type, const Params &params,
                           std::initializer_list<NetId> pins) {
    return addComponent(type, params, std::span<const NetId>(pins.begin(), pins.size()));
  }

  Netlist build() const;

private:
  Netlist list_;
};

} // namespace core
