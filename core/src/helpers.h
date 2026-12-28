// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Shared by the components of the engine. Everything here keeps to one rule:
// X stands for "0 or 1", and a result is known only if it is the same for all
// values the unknown inputs may have.
#include "core/component_type.h"

#include <array>
#include <optional>

namespace core {

template <std::size_t N> using Bits = std::array<Logic, N>;

// A control input that has a normal value while it is not connected.
inline Logic whenOpen(Logic v, Logic normal) { return v == Logic::Z ? normal : v; }

inline Logic both(Logic a, Logic b) {
  return a == Logic::Zero || b == Logic::Zero ? Logic::Zero : a == Logic::One && b == Logic::One ? Logic::One : Logic::X;
}
inline Logic oneOf(Logic a, Logic b) { return invert(both(invert(a), invert(b))); }
inline Logic differ(Logic a, Logic b) { return a == Logic::X || b == Logic::X ? Logic::X : fromBool(a != b); }

// `yes` or `no`, depending on a condition that can be unknown.
inline Logic choose(Logic condition, Logic yes, Logic no) {
  return condition == Logic::One ? yes : condition == Logic::Zero ? no : either(yes, no);
}

// Collects possible results: known only if all agree.
class Merged {
public:
  void add(Logic v) { value_ = value_ ? either(*value_, v) : v; }
  Logic value() const { return value_.value_or(Logic::X); }

private:
  std::optional<Logic> value_;
};

// Calls f with every number the bits may stand for, lowest bit first.
template <std::size_t N, class F> void eachNumber(const Bits<N> &bits, F f) {
  for (unsigned n = 0; n < 1u << N; ++n) {
    bool possible = true;
    for (std::size_t i = 0; i < N; ++i) possible = possible && (bits[i] == Logic::X || (bits[i] == Logic::One) == ((n >> i & 1) != 0));
    if (possible) f(n);
  }
}

// --- Memory. The state is zero after a reset, which must mean "unknown". ---

inline Logic load(std::uint64_t word) { return word == 1 ? Logic::Zero : word == 2 ? Logic::One : Logic::X; }
inline std::uint64_t store(Logic v) { return v == Logic::Zero ? 1 : v == Logic::One ? 2 : 0; }

template <std::size_t N> Bits<N> loadBits(const EvalContext &c) {
  Bits<N> q;
  for (std::size_t i = 0; i < N; ++i) q[i] = load(c.state()[i]);
  return q;
}
template <std::size_t N> void storeBits(const EvalContext &c, const Bits<N> &q) {
  for (std::size_t i = 0; i < N; ++i) c.state()[i] = store(q[i]);
}

// Set and reset, which win over everything else. Both together give X.
inline Logic forced(Logic q, Logic set, Logic reset) {
  if (set == Logic::Zero && reset == Logic::Zero) return q;
  if (set == Logic::Zero) return reset == Logic::One ? Logic::Zero : either(q, Logic::Zero);
  if (reset == Logic::Zero) return set == Logic::One ? Logic::One : either(q, Logic::One);
  return Logic::X;
}

enum class Edge { No, Yes, Maybe };

// Stores the clock and tells whether it rose. An unknown clock can rise at any
// moment, also while it stays unknown.
inline Edge risingEdge(std::uint64_t &stored, Logic clock) {
  const Logic before = load(stored);
  stored = store(clock);
  if (before == Logic::Zero && clock == Logic::One) return Edge::Yes;
  return clock == Logic::X || (before == Logic::X && clock == Logic::One) ? Edge::Maybe : Edge::No;
}

// What the bits hold after the clock. next() gives the bits after one edge.
template <std::size_t N, class F> Bits<N> clocked(Edge edge, Logic clock, Bits<N> q, F next) {
  if (edge == Edge::No) return q;
  if (edge == Edge::Yes) return next(q);
  Bits<N> before;
  do { // while the clock is unknown, any number of edges is possible
    before = q;
    const Bits<N> after = next(q);
    for (std::size_t i = 0; i < N; ++i) q[i] = either(q[i], after[i]);
  } while (clock == Logic::X && q != before);
  return q;
}

inline Logic nextJk(Logic q, Logic j, Logic k) { return choose(q, invert(k), j); }

// One more, if enabled: a bit changes when all lower ones are 1.
template <std::size_t N> Bits<N> countUp(Bits<N> q, Logic enable) {
  for (Logic &bit : q) {
    const Logic before = bit;
    bit = differ(before, enable);
    enable = both(before, enable);
  }
  return q;
}
template <std::size_t N> Bits<N> inverted(Bits<N> q) {
  for (Logic &bit : q) bit = invert(bit);
  return q;
}
template <std::size_t N> Bits<N> countDown(const Bits<N> &q, Logic enable) { return inverted(countUp(inverted(q), enable)); }

template <std::size_t N> Logic allOnes(const Bits<N> &q) {
  Logic result = Logic::One;
  for (const Logic bit : q) result = both(result, bit);
  return result;
}

} // namespace core
