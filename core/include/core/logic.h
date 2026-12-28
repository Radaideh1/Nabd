// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace core {

// Zero and One are driven levels, Z is "not driven", X is "unknown or conflict".
enum class Logic : std::uint8_t { Zero = 0, One = 1, Z = 2, X = 3 };

// Combines two drivers of one net. Commutative and associative, with Z as the
// neutral value, so any number of drivers can be folded in any order.
constexpr Logic resolve(Logic a, Logic b) noexcept {
  if (a == Logic::Z) return b;
  if (b == Logic::Z) return a;
  return a == b ? a : Logic::X;
}

// How a gate input reads a net: an undriven input is unknown.
constexpr Logic asInput(Logic v) noexcept { return v == Logic::Z ? Logic::X : v; }

constexpr Logic invert(Logic v) noexcept {
  if (v == Logic::Zero) return Logic::One;
  if (v == Logic::One) return Logic::Zero;
  return Logic::X;
}

constexpr Logic fromBool(bool b) noexcept { return b ? Logic::One : Logic::Zero; }

// The result when either of two things may have happened.
constexpr Logic either(Logic a, Logic b) noexcept { return a == b ? a : Logic::X; }

} // namespace core
