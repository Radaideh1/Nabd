// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/basic_components.h"

namespace core {
namespace {

template <std::uint32_t In, std::uint32_t Out> PinLayout fixedPins(const Params &) {
  return {In, Out};
}

PinLayout gatePins(const Params &p) { return {p.inputs, 1}; }

std::string_view checkGate(const Params &p) {
  if (p.inputs < kMinGateInputs || p.inputs > kMaxGateInputs)
    return "a gate needs 2 to 8 inputs";
  return {};
}

// A pulse shorter than the delay would be filtered and the clock would be dead.
std::string_view checkClock(const Params &p) {
  if (p.halfPeriod < 1 || p.halfPeriod > kMaxDelay) return "clock period out of range";
  if (p.halfPeriod < p.delay) return "clock half period is shorter than its delay";
  return {};
}

// AND and OR: one dominant level decides; otherwise any unknown gives X.
Logic dominated(const EvalContext &c, Logic dominant) {
  bool unknown = false;
  for (std::size_t i = 0; i < c.inputCount(); ++i) {
    const Logic v = asInput(c.in(i));
    if (v == dominant) return dominant;
    unknown |= v == Logic::X;
  }
  return unknown ? Logic::X : invert(dominant);
}

Logic parity(const EvalContext &c) {
  bool odd = false;
  for (std::size_t i = 0; i < c.inputCount(); ++i) {
    const Logic v = asInput(c.in(i));
    if (v == Logic::X) return Logic::X;
    odd ^= v == Logic::One;
  }
  return odd ? Logic::One : Logic::Zero;
}

void evalAnd(EvalContext &c) { c.out(0, dominated(c, Logic::Zero)); }
void evalNand(EvalContext &c) { c.out(0, invert(dominated(c, Logic::Zero))); }
void evalOr(EvalContext &c) { c.out(0, dominated(c, Logic::One)); }
void evalNor(EvalContext &c) { c.out(0, invert(dominated(c, Logic::One))); }
void evalXor(EvalContext &c) { c.out(0, parity(c)); }
void evalXnor(EvalContext &c) { c.out(0, invert(parity(c))); }
void evalNot(EvalContext &c) { c.out(0, invert(c.in(0))); }
void evalBuffer(EvalContext &c) { c.out(0, asInput(c.in(0))); }

template <bool ActiveLow> void evalTristate(EvalContext &c) {
  const Logic enable = ActiveLow ? invert(c.in(1)) : asInput(c.in(1));
  if (enable == Logic::One) c.out(0, asInput(c.in(0)));
  else if (enable == Logic::Zero) c.out(0, Logic::Z);
  else c.out(0, Logic::X);
}

// Open collector: pulls down or lets go.
template <Logic (*Function)(const EvalContext &), bool Inverted> void evalOpen(EvalContext &c) {
  const Logic y = Inverted ? invert(Function(c)) : Function(c);
  c.out(0, y == Logic::One ? Logic::Z : y);
}
Logic allOf(const EvalContext &c) { return dominated(c, Logic::Zero); }

template <Logic V> void evalConst(EvalContext &c) { c.out(0, V); }
void evalExternal(EvalContext &c) { c.out(0, c.external()); }
void evalNothing(EvalContext &) {}
bool sharesAlways(std::uint32_t) { return true; }

// Without inputs, a clock is evaluated only on reset and by its own timer.
void evalClock(EvalContext &c) {
  std::uint64_t &level = c.state()[0];
  c.out(0, level ? Logic::One : Logic::Zero);
  level ^= 1;
  c.wakeAt(c.now() + c.params().halfPeriod);
}

} // namespace

void registerBasicComponents(Registry &r) {
  r.add({.id = "switch", .pins = fixedPins<0, 1>, .evaluate = evalExternal, .acceptsInput = true});
  r.add({.id = "button", .pins = fixedPins<0, 1>, .evaluate = evalExternal, .acceptsInput = true});
  r.add({.id = "clock", .pins = fixedPins<0, 1>, .evaluate = evalClock, .check = checkClock, .stateWords = 1});
  r.add({.id = "const0", .pins = fixedPins<0, 1>, .evaluate = evalConst<Logic::Zero>});
  r.add({.id = "const1", .pins = fixedPins<0, 1>, .evaluate = evalConst<Logic::One>});
  r.add({.id = "led", .pins = fixedPins<1, 0>, .evaluate = evalNothing});
  r.add({.id = "and", .pins = gatePins, .evaluate = evalAnd, .check = checkGate});
  r.add({.id = "or", .pins = gatePins, .evaluate = evalOr, .check = checkGate});
  r.add({.id = "nand", .pins = gatePins, .evaluate = evalNand, .check = checkGate});
  r.add({.id = "nor", .pins = gatePins, .evaluate = evalNor, .check = checkGate});
  r.add({.id = "xor", .pins = gatePins, .evaluate = evalXor, .check = checkGate});
  r.add({.id = "xnor", .pins = gatePins, .evaluate = evalXnor, .check = checkGate});
  r.add({.id = "not", .pins = fixedPins<1, 1>, .evaluate = evalNot});
  r.add({.id = "buffer", .pins = fixedPins<1, 1>, .evaluate = evalBuffer});
  r.add({.id = "tristate", .pins = fixedPins<2, 1>, .evaluate = evalTristate<false>, .sharesNet = sharesAlways});
  r.add({.id = "tristaten", .pins = fixedPins<2, 1>, .evaluate = evalTristate<true>, .sharesNet = sharesAlways});
  r.add({.id = "andoc", .pins = gatePins, .evaluate = evalOpen<allOf, false>, .check = checkGate, .sharesNet = sharesAlways});
  r.add({.id = "nandoc", .pins = gatePins, .evaluate = evalOpen<allOf, true>, .check = checkGate, .sharesNet = sharesAlways});
  r.add({.id = "xoroc", .pins = gatePins, .evaluate = evalOpen<parity, false>, .check = checkGate, .sharesNet = sharesAlways});
  r.add({.id = "xnoroc", .pins = gatePins, .evaluate = evalOpen<parity, true>, .check = checkGate, .sharesNet = sharesAlways});
  r.add({.id = "notoc", .pins = fixedPins<1, 1>, .evaluate = evalOpen<allOf, true>, .sharesNet = sharesAlways});
  // The same gates drawn the other way round, after De Morgan's laws.
  r.add({.id = "anddm", .pins = gatePins, .evaluate = evalAnd, .check = checkGate});
  r.add({.id = "ordm", .pins = gatePins, .evaluate = evalOr, .check = checkGate});
  r.add({.id = "nanddm", .pins = gatePins, .evaluate = evalNand, .check = checkGate});
  r.add({.id = "nordm", .pins = gatePins, .evaluate = evalNor, .check = checkGate});
  r.add({.id = "notdm", .pins = fixedPins<1, 1>, .evaluate = evalNot});
  r.add({.id = "pullup", .pins = fixedPins<0, 1>, .evaluate = evalConst<Logic::Z>, .sharesNet = sharesAlways, .pull = Logic::One});
  r.add({.id = "pulldown", .pins = fixedPins<0, 1>, .evaluate = evalConst<Logic::Z>, .sharesNet = sharesAlways, .pull = Logic::Zero});
}

} // namespace core
