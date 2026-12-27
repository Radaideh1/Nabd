// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/sequential_components.h"

namespace core {
namespace {

template <std::uint32_t In> PinLayout pins(const Params &) { return {In, 2}; }

// The state is zero after a reset, which must mean "unknown".
Logic load(std::uint64_t word) { return word == 1 ? Logic::Zero : word == 2 ? Logic::One : Logic::X; }
std::uint64_t store(Logic v) { return v == Logic::Zero ? 1 : v == Logic::One ? 2 : 0; }

// The result when either of two things may have happened.
Logic either(Logic a, Logic b) { return a == b ? a : Logic::X; }

// Set and reset, which win over everything else.
Logic forced(Logic q, Logic set, Logic reset) {
  if (set == Logic::Zero && reset == Logic::Zero) return q;
  if (set == Logic::Zero) return reset == Logic::One ? Logic::Zero : either(q, Logic::Zero);
  if (reset == Logic::Zero) return set == Logic::One ? Logic::One : either(q, Logic::One);
  return Logic::X;
}

void finish(EvalContext &c, Logic q) {
  c.state()[0] = store(q);
  c.out(0, q);
  c.out(1, invert(q));
}

void evalSrLatch(EvalContext &c) { finish(c, forced(load(c.state()[0]), asInput(c.in(0)), asInput(c.in(1)))); }

void evalDLatch(EvalContext &c) {
  const Logic q = load(c.state()[0]), d = asInput(c.in(0)), enable = asInput(c.in(1));
  finish(c, enable == Logic::One ? d : enable == Logic::Zero ? q : either(q, d));
}

// What a flip-flop would hold after an edge.
Logic nextD(const EvalContext &c, Logic) { return asInput(c.in(0)); }

Logic nextT(const EvalContext &c, Logic q) {
  const Logic t = asInput(c.in(0));
  return t == Logic::Zero ? q : t == Logic::One ? invert(q) : Logic::X;
}

Logic nextJk(const EvalContext &c, Logic q) {
  const Logic j = asInput(c.in(0)), k = asInput(c.in(2));
  // From 0 only J matters, from 1 only K. From an unknown value both do.
  const Logic fromZero = j, fromOne = invert(k);
  return q == Logic::Zero ? fromZero : q == Logic::One ? fromOne : either(fromZero, fromOne);
}

template <Logic (*Next)(const EvalContext &, Logic), std::size_t FirstForce> void evalFlipFlop(EvalContext &c) {
  Logic q = load(c.state()[0]);
  const Logic before = load(c.state()[1]), clock = asInput(c.in(1));
  c.state()[1] = store(clock);
  if (before == Logic::Zero && clock == Logic::One) q = Next(c, q);
  // An unknown clock can rise at any moment, also while it stays unknown.
  else if (clock == Logic::X || (before == Logic::X && clock == Logic::One)) q = either(q, Next(c, q));

  const auto force = [&c](std::size_t input) { return c.in(input) == Logic::Z ? Logic::Zero : c.in(input); };
  finish(c, forced(q, force(FirstForce), force(FirstForce + 1)));
}

} // namespace

void registerSequentialComponents(Registry &r) {
  r.add({.id = "srlatch", .pins = pins<2>, .evaluate = evalSrLatch, .stateWords = 1});
  r.add({.id = "dlatch", .pins = pins<2>, .evaluate = evalDLatch, .stateWords = 1});
  r.add({.id = "dff", .pins = pins<4>, .evaluate = evalFlipFlop<nextD, 2>, .stateWords = 2});
  r.add({.id = "jkff", .pins = pins<5>, .evaluate = evalFlipFlop<nextJk, 3>, .stateWords = 2});
  r.add({.id = "tff", .pins = pins<4>, .evaluate = evalFlipFlop<nextT, 2>, .stateWords = 2});
}

} // namespace core
