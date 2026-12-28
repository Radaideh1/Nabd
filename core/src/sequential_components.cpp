// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/sequential_components.h"

namespace core {
namespace {

template <std::uint32_t In> PinLayout pins(const Params &) { return {In, 2}; }
template <std::uint32_t In, std::uint32_t Out> PinLayout blockPins(const Params &) { return {In, Out}; }

// The state is zero after a reset, which must mean "unknown".
Logic load(std::uint64_t word) { return word == 1 ? Logic::Zero : word == 2 ? Logic::One : Logic::X; }
std::uint64_t store(Logic v) { return v == Logic::Zero ? 1 : v == Logic::One ? 2 : 0; }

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

enum class Edge { No, Yes, Maybe };

// Stores the clock and tells whether it rose. An unknown clock can rise at any
// moment, also while it stays unknown.
Edge risingEdge(std::uint64_t &stored, Logic clock) {
  const Logic before = load(stored);
  stored = store(clock);
  if (before == Logic::Zero && clock == Logic::One) return Edge::Yes;
  return clock == Logic::X || (before == Logic::X && clock == Logic::One) ? Edge::Maybe : Edge::No;
}

Logic afterEdge(Edge edge, Logic q, Logic next) { return edge == Edge::Yes ? next : edge == Edge::No ? q : either(q, next); }

// A control input that has a normal value while it is not connected.
Logic control(const EvalContext &c, std::size_t input, Logic open) { return c.in(input) == Logic::Z ? open : c.in(input); }

template <Logic (*Next)(const EvalContext &, Logic), std::size_t FirstForce> void evalFlipFlop(EvalContext &c) {
  const Logic q = load(c.state()[0]);
  const Edge edge = risingEdge(c.state()[1], asInput(c.in(1)));
  finish(c, forced(afterEdge(edge, q, Next(c, q)), control(c, FirstForce, Logic::Zero), control(c, FirstForce + 1, Logic::Zero)));
}

constexpr std::size_t kBits = 4; // of the register and the counter; the state holds them and then the clock

void evalRegister(EvalContext &c) {
  const Edge edge = risingEdge(c.state()[kBits], asInput(c.in(kBits)));
  const Logic enable = control(c, kBits + 1, Logic::One), reset = control(c, kBits + 2, Logic::Zero);
  for (std::size_t i = 0; i < kBits; ++i) {
    const Logic q = load(c.state()[i]), d = asInput(c.in(i));
    const Logic next = enable == Logic::One ? d : enable == Logic::Zero ? q : either(q, d);
    const Logic result = forced(afterEdge(edge, q, next), Logic::Zero, reset);
    c.state()[i] = store(result);
    c.out(i, result);
  }
}

void evalCounter(EvalContext &c) {
  const Logic enable = control(c, 0, Logic::One), reset = control(c, 2, Logic::Zero);
  const Edge edge = risingEdge(c.state()[kBits], asInput(c.in(1)));
  // A bit changes when all lower ones and the enable input are 1.
  Logic carry = enable;
  bool allOne = true, anyZero = false;
  const auto note = [&](Logic v) {
    allOne = allOne && v == Logic::One;
    anyZero = anyZero || v == Logic::Zero;
  };
  note(enable);
  for (std::size_t i = 0; i < kBits; ++i) {
    const Logic q = load(c.state()[i]);
    const Logic next = carry == Logic::Zero ? q : carry == Logic::One ? invert(q) : Logic::X;
    if (q == Logic::Zero || carry == Logic::Zero) carry = Logic::Zero;
    else if (q == Logic::X) carry = Logic::X;
    const Logic result = forced(afterEdge(edge, q, next), Logic::Zero, reset);
    c.state()[i] = store(result);
    c.out(i, result);
    note(result);
  }
  c.out(kBits, anyZero ? Logic::Zero : allOne ? Logic::One : Logic::X);
}

} // namespace

void registerSequentialComponents(Registry &r) {
  r.add({.id = "srlatch", .pins = pins<2>, .evaluate = evalSrLatch, .stateWords = 1});
  r.add({.id = "dlatch", .pins = pins<2>, .evaluate = evalDLatch, .stateWords = 1});
  r.add({.id = "dff", .pins = pins<4>, .evaluate = evalFlipFlop<nextD, 2>, .stateWords = 2});
  r.add({.id = "jkff", .pins = pins<5>, .evaluate = evalFlipFlop<nextJk, 3>, .stateWords = 2});
  r.add({.id = "tff", .pins = pins<4>, .evaluate = evalFlipFlop<nextT, 2>, .stateWords = 2});
  r.add({.id = "register4", .pins = blockPins<7, 4>, .evaluate = evalRegister, .stateWords = kBits + 1});
  r.add({.id = "counter4", .pins = blockPins<3, 5>, .evaluate = evalCounter, .stateWords = kBits + 1});
}

} // namespace core
