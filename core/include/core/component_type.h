// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/logic.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace core {

using Tick = std::uint64_t;

// Bounds that keep time arithmetic far away from overflow.
inline constexpr Tick kMaxTime = Tick{1} << 62;
inline constexpr Tick kMaxDelay = Tick{1} << 32;

// Settings of one component instance. Each type uses the fields it needs.
struct Params {
  std::uint32_t inputs = 2;      // gates with a variable number of inputs
  Tick delay = 0;                // 0 means the default delay of the type
  Tick halfPeriod = 500;         // clock: ticks between two edges
  Logic initial = Logic::Zero;   // switch and button: value until setInput()
  // Contents of a memory or data source; the number of a key pad until setNumber().
  std::vector<std::uint8_t> data = {};

  bool operator==(const Params &) const = default;
};

// Pins are numbered with all inputs first, then all outputs. A bidirectional
// pin is one input and one output on the same net: the first `both` inputs
// belong to the last `both` outputs, and only the inputs count as pins.
struct PinLayout {
  std::uint32_t inputs = 0;
  std::uint32_t outputs = 0;
  std::uint32_t both = 0;

  std::uint32_t pins() const noexcept { return inputs + outputs - both; }
};

// Everything an evaluate function may see and do.
class EvalContext {
public:
  std::size_t inputCount() const noexcept { return inputCount_; }
  // Raw value of the net at input i. Gates usually want asInput(in(i)).
  Logic in(std::size_t i) const noexcept { return nets_[inputNets_[i]]; }
  // Requests an output value; it appears after the propagation delay.
  // An output that is not set keeps its current course.
  void out(std::size_t i, Logic v) noexcept { outputs_[i] = v; }
  // Private memory of the instance, zero after a reset.
  std::span<std::uint64_t> state() const noexcept { return state_; }
  // Value given through Simulator::setInput().
  Logic external() const noexcept { return static_cast<Logic>(external_); }
  // The same after Simulator::setNumber().
  std::uint32_t externalNumber() const noexcept { return external_; }
  const Params &params() const noexcept { return *params_; }
  Tick now() const noexcept { return now_; }
  // Asks for one more evaluation at time t, which must be later than now().
  // Each instance has a single timer: a new call replaces the previous one.
  void wakeAt(Tick t) noexcept { wake_ = t; }

private:
  friend class Simulator;
  const Logic *nets_ = nullptr;
  const std::uint32_t *inputNets_ = nullptr;
  std::size_t inputCount_ = 0;
  Logic *outputs_ = nullptr;
  std::span<std::uint64_t> state_;
  const Params *params_ = nullptr;
  Tick now_ = 0;
  Tick wake_ = 0; // 0: no request
  std::uint32_t external_ = 0;
};

struct ComponentType {
  std::string id = {};
  PinLayout (*pins)(const Params &) = nullptr;
  // Must depend only on the context, so that evaluation order cannot matter.
  void (*evaluate)(EvalContext &) = nullptr;
  // Optional. Returns an error message for unusable params, or an empty text.
  std::string_view (*check)(const Params &) = nullptr;
  Tick defaultDelay = 1;
  std::uint32_t stateWords = 0;
  bool acceptsInput = false; // can be driven with Simulator::setInput()
  // Optional: true for an output that can be Z and may share its net with others.
  bool (*sharesNet)(std::uint32_t output) = nullptr;
  // Value that the nets of its outputs get while nothing drives them: a
  // resistor to plus or ground. Z for all other components.
  Logic pull = Logic::Z;
};

class Registry {
public:
  // Throws std::invalid_argument for a duplicate id or an incomplete type.
  void add(ComponentType type);
  // The pointer stays valid as long as the registry. Null when not found.
  const ComponentType *find(std::string_view id) const;
  // As find(), but throws std::invalid_argument when not found.
  const ComponentType &get(std::string_view id) const;

private:
  std::map<std::string, ComponentType, std::less<>> types_;
};

} // namespace core
