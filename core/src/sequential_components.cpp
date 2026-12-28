// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/sequential_components.h"

#include "helpers.h"

namespace core {
namespace {

template <std::uint32_t In> PinLayout pins(const Params &) { return {In, 2}; }
template <std::uint32_t In, std::uint32_t Out> PinLayout blockPins(const Params &) { return {In, Out}; }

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

// What a flip-flop holds after an edge.
Logic nextOfD(const EvalContext &c, Logic) { return asInput(c.in(0)); }
Logic nextOfT(const EvalContext &c, Logic q) { return differ(q, asInput(c.in(0))); }
Logic nextOfJk(const EvalContext &c, Logic q) { return nextJk(q, asInput(c.in(0)), asInput(c.in(2))); }

template <Logic (*Next)(const EvalContext &, Logic), std::size_t FirstForce> void evalFlipFlop(EvalContext &c) {
  const Logic clock = asInput(c.in(1));
  const Bits<1> q = clocked(risingEdge(c.state()[1], clock), clock, loadBits<1>(c), [&c](const Bits<1> &now) { return Bits<1>{Next(c, now[0])}; });
  finish(c, forced(q[0], whenOpen(c.in(FirstForce), Logic::Zero), whenOpen(c.in(FirstForce + 1), Logic::Zero)));
}

constexpr std::size_t kBits = 4; // of the register and the counter; the state holds them and then the clock

// Ends the evaluation of either one; the outputs start with the bits.
Bits<kBits> finishBits(EvalContext &c, Bits<kBits> q, Logic reset) {
  for (std::size_t i = 0; i < kBits; ++i) {
    q[i] = forced(q[i], Logic::Zero, reset);
    c.out(i, q[i]);
  }
  storeBits(c, q);
  return q;
}

void evalRegister(EvalContext &c) {
  const Logic clock = asInput(c.in(kBits)), enable = whenOpen(c.in(kBits + 1), Logic::One);
  const Bits<kBits> q = clocked(risingEdge(c.state()[kBits], clock), clock, loadBits<kBits>(c), [&](Bits<kBits> now) {
    for (std::size_t i = 0; i < kBits; ++i) now[i] = choose(enable, asInput(c.in(i)), now[i]);
    return now;
  });
  finishBits(c, q, whenOpen(c.in(kBits + 2), Logic::Zero));
}

void evalCounter(EvalContext &c) {
  const Logic clock = asInput(c.in(1)), enable = whenOpen(c.in(0), Logic::One);
  const Bits<kBits> q =
      clocked(risingEdge(c.state()[kBits], clock), clock, loadBits<kBits>(c), [&](const Bits<kBits> &now) { return countUp(now, enable); });
  c.out(kBits, both(enable, allOnes(finishBits(c, q, whenOpen(c.in(2), Logic::Zero)))));
}

} // namespace

void registerSequentialComponents(Registry &r) {
  r.add({.id = "srlatch", .pins = pins<2>, .evaluate = evalSrLatch, .stateWords = 1});
  r.add({.id = "dlatch", .pins = pins<2>, .evaluate = evalDLatch, .stateWords = 1});
  r.add({.id = "dff", .pins = pins<4>, .evaluate = evalFlipFlop<nextOfD, 2>, .stateWords = 2});
  r.add({.id = "jkff", .pins = pins<5>, .evaluate = evalFlipFlop<nextOfJk, 3>, .stateWords = 2});
  r.add({.id = "tff", .pins = pins<4>, .evaluate = evalFlipFlop<nextOfT, 2>, .stateWords = 2});
  r.add({.id = "register4", .pins = blockPins<7, 4>, .evaluate = evalRegister, .stateWords = kBits + 1});
  r.add({.id = "counter4", .pins = blockPins<3, 5>, .evaluate = evalCounter, .stateWords = kBits + 1});
}

} // namespace core
