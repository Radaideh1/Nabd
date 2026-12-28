// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/chips.h"

#include "helpers.h"

namespace core {
namespace {

// Pins of a package in order. A '/' marks an active-low pin, '>' an output.
template <std::size_t N> constexpr std::array<ChipPin, N> package(const char *const (&names)[N]) {
  std::array<ChipPin, N> pins{};
  std::uint32_t next = 0;
  for (const bool output : {false, true}) // the engine wants all inputs first
    for (std::size_t i = 0; i < N; ++i) {
      const char *name = names[i];
      if ((*name == '>') != output) continue;
      if (output) ++name;
      const bool activeLow = *name == '/';
      if (activeLow) ++name;
      pins[i] = {name, activeLow, output, next++};
    }
  return pins;
}

// Access by the pin numbers of the package.
struct Pins {
  EvalContext &c;
  std::span<const ChipPin> pins;

  std::uint32_t index(int number) const { return pins[static_cast<std::size_t>(number) - 1].index; }
  Logic raw(int number) const { return c.in(index(number)); }
  Logic in(int number) const { return asInput(raw(number)); }
  Logic control(int number, Logic normal) const { return whenOpen(raw(number), normal); }
  // Active-low control input: One means active.
  Logic active(int number) const { return invert(control(number, Logic::One)); }
  void out(int number, Logic v) const { c.out(index(number) - static_cast<std::uint32_t>(c.inputCount()), v); }
};

template <Logic (*Gate)(Logic, Logic), bool Inverted> Logic gate(Logic a, Logic b) { return Inverted ? invert(Gate(a, b)) : Gate(a, b); }

template <Logic (*Gate)(Logic, Logic)> void quadGate(const Pins &p) {
  p.out(3, Gate(p.in(1), p.in(2)));
  p.out(6, Gate(p.in(4), p.in(5)));
  p.out(8, Gate(p.in(9), p.in(10)));
  p.out(11, Gate(p.in(12), p.in(13)));
}

void quadNor(const Pins &p) { // the outputs are in other places here
  p.out(1, gate<oneOf, true>(p.in(2), p.in(3)));
  p.out(4, gate<oneOf, true>(p.in(5), p.in(6)));
  p.out(10, gate<oneOf, true>(p.in(8), p.in(9)));
  p.out(13, gate<oneOf, true>(p.in(11), p.in(12)));
}

void hexInverter(const Pins &p) {
  for (const int a : {1, 3, 5}) p.out(a + 1, invert(p.in(a)));
  for (const int a : {9, 11, 13}) p.out(a - 1, invert(p.in(a)));
}

// Preset and clear together make both outputs 1. What is left when they end is
// not known, so the stored value becomes X.
void finishFlipFlop(const Pins &p, std::uint64_t &stored, Logic q, Logic preset, Logic clear, int outQ, int outNotQ) {
  stored = store(forced(q, preset, clear));
  p.out(outQ, choose(preset, Logic::One, forced(q, Logic::Zero, clear)));
  p.out(outNotQ, choose(clear, Logic::One, forced(invert(q), Logic::Zero, preset)));
}

void dualD(const Pins &p) { // 7474
  struct Half {
    int clear, d, clock, preset, q, notQ;
  };
  std::size_t word = 0;
  for (const Half &h : {Half{1, 2, 3, 4, 5, 6}, Half{13, 12, 11, 10, 9, 8}}) {
    const auto state = p.c.state().subspan(word, 2);
    word += 2;
    const Logic clock = p.in(h.clock);
    const Bits<1> q = clocked(risingEdge(state[1], clock), clock, Bits<1>{load(state[0])}, [&](const Bits<1> &) { return Bits<1>{p.in(h.d)}; });
    finishFlipFlop(p, state[0], q[0], p.active(h.preset), p.active(h.clear), h.q, h.notQ);
  }
}

void dualJk(const Pins &p) { // 7476, acts on the falling edge like the 74LS76A
  struct Half {
    int clock, preset, clear, j, k, q, notQ;
  };
  std::size_t word = 0;
  for (const Half &h : {Half{1, 2, 3, 4, 16, 15, 14}, Half{6, 7, 8, 9, 12, 11, 10}}) {
    const auto state = p.c.state().subspan(word, 2);
    word += 2;
    const Logic clock = invert(p.in(h.clock));
    const Bits<1> q = clocked(risingEdge(state[1], clock), clock, Bits<1>{load(state[0])},
                              [&](const Bits<1> &now) { return Bits<1>{nextJk(now[0], p.in(h.j), p.in(h.k))}; });
    finishFlipFlop(p, state[0], q[0], p.active(h.preset), p.active(h.clear), h.q, h.notQ);
  }
}

void segmentDriver(const Pins &p) { // 7447
  // Lit segments, bit 0 is a. Without the tails that other decoders give 6 and 9.
  static constexpr std::uint8_t kLit[16] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7C, 0x07, 0x7F, 0x67, 0x58, 0x4C, 0x62, 0x69, 0x78, 0x00};
  static constexpr int kOutputs[7] = {13, 12, 11, 10, 9, 15, 14};
  const Bits<4> digit{p.in(7), p.in(1), p.in(2), p.in(6)};
  const Logic lampTest = p.active(3), blank = p.active(4), blankZero = p.active(5);
  for (std::size_t i = 0; i < 7; ++i) {
    Merged lit;
    eachNumber(digit, [&](unsigned n) {
      const Logic segment = fromBool((kLit[n] >> i & 1) != 0);
      lit.add(n == 0 ? choose(blankZero, Logic::Zero, segment) : segment);
    });
    p.out(kOutputs[i], invert(choose(blank, Logic::Zero, choose(lampTest, Logic::One, lit.value()))));
  }
}

void decoder(const Pins &p) { // 74138
  static constexpr int kOutputs[8] = {15, 14, 13, 12, 11, 10, 9, 7};
  const Logic enable = both(p.control(6, Logic::One), both(invert(p.control(4, Logic::Zero)), invert(p.control(5, Logic::Zero))));
  for (unsigned i = 0; i < 8; ++i) {
    Merged selected;
    eachNumber(Bits<3>{p.in(1), p.in(2), p.in(3)}, [&](unsigned n) { selected.add(fromBool(n == i)); });
    p.out(kOutputs[i], invert(both(enable, selected.value())));
  }
}

void dualMux(const Pins &p) { // 74153
  struct Half {
    int strobe, data[4], y;
  };
  for (const Half &h : {Half{1, {6, 5, 4, 3}, 7}, Half{15, {10, 11, 12, 13}, 9}}) {
    Merged y;
    eachNumber(Bits<2>{p.in(14), p.in(2)}, [&](unsigned n) { y.add(p.in(h.data[n])); });
    p.out(h.y, both(invert(p.control(h.strobe, Logic::Zero)), y.value()));
  }
}

void counter(const Pins &p) { // 74161
  const Logic clock = p.in(2), load = p.active(9), clear = p.active(1);
  const Logic trickle = p.control(10, Logic::One), enable = both(p.control(7, Logic::One), trickle);
  const Bits<4> data{p.in(3), p.in(4), p.in(5), p.in(6)};
  Bits<4> q = clocked(risingEdge(p.c.state()[4], clock), clock, loadBits<4>(p.c), [&](const Bits<4> &now) {
    Bits<4> next = countUp(now, enable);
    for (std::size_t i = 0; i < 4; ++i) next[i] = choose(load, data[i], next[i]);
    return next;
  });
  for (std::size_t i = 0; i < 4; ++i) {
    q[i] = forced(q[i], Logic::Zero, clear);
    p.out(14 - static_cast<int>(i), q[i]);
  }
  storeBits(p.c, q);
  p.out(15, both(trickle, allOnes(q)));
}

void shiftRegister(const Pins &p) { // 74164
  static constexpr int kOutputs[8] = {3, 4, 5, 6, 10, 11, 12, 13};
  const Logic clock = p.in(8), clear = p.active(9), serial = both(p.in(1), p.in(2));
  Bits<8> q = clocked(risingEdge(p.c.state()[8], clock), clock, loadBits<8>(p.c), [&](const Bits<8> &now) {
    Bits<8> next{serial};
    for (std::size_t i = 1; i < 8; ++i) next[i] = now[i - 1];
    return next;
  });
  for (std::size_t i = 0; i < 8; ++i) {
    q[i] = forced(q[i], Logic::Zero, clear);
    p.out(kOutputs[i], q[i]);
  }
  storeBits(p.c, q);
}

void upDownCounter(const Pins &p) { // 74193
  static constexpr int kData[4] = {15, 1, 10, 9}, kOutputs[4] = {3, 2, 6, 7};
  const Logic up = p.control(5, Logic::One), down = p.control(4, Logic::One);
  const Logic load = p.active(11), clear = p.control(14, Logic::Zero);
  const Edge upEdge = risingEdge(p.c.state()[4], up), downEdge = risingEdge(p.c.state()[5], down);
  Bits<4> q = loadBits<4>(p.c);
  // One clock may only rise while the other one is high.
  if ((upEdge != Edge::No && (downEdge != Edge::No || down != Logic::One)) || (downEdge != Edge::No && up != Logic::One)) {
    q.fill(Logic::X);
  } else if (upEdge != Edge::No) {
    q = clocked(upEdge, up, q, [](const Bits<4> &now) { return countUp(now, Logic::One); });
  } else {
    q = clocked(downEdge, down, q, [](const Bits<4> &now) { return countDown(now, Logic::One); });
  }
  for (std::size_t i = 0; i < 4; ++i) {
    q[i] = forced(choose(load, p.in(kData[i]), q[i]), Logic::Zero, clear);
    p.out(kOutputs[i], q[i]);
  }
  storeBits(p.c, q);
  p.out(12, invert(both(invert(up), allOnes(q))));             // carry
  p.out(13, invert(both(invert(down), allOnes(inverted(q))))); // borrow
}

constexpr auto k7400 = package({"1A", "1B", ">1Y", "2A", "2B", ">2Y", "GND", ">3Y", "3A", "3B", ">4Y", "4A", "4B", "VCC"});
constexpr auto k7402 = package({">1Y", "1A", "1B", ">2Y", "2A", "2B", "GND", "3A", "3B", ">3Y", "4A", "4B", ">4Y", "VCC"});
constexpr auto k7404 = package({"1A", ">1Y", "2A", ">2Y", "3A", ">3Y", "GND", ">4Y", "4A", ">5Y", "5A", ">6Y", "6A", "VCC"});
constexpr auto k7474 = package({"/1CLR", "1D", "1CLK", "/1PRE", ">1Q", ">/1Q", "GND", ">/2Q", ">2Q", "/2PRE", "2CLK", "2D", "/2CLR", "VCC"});
constexpr auto k7476 = package({"1CLK", "/1PRE", "/1CLR", "1J", "VCC", "2CLK", "/2PRE", "/2CLR", "2J", ">/2Q", ">2Q", "2K", "GND", ">/1Q", ">1Q", "1K"});
constexpr auto k7447 = package({"B", "C", "/LT", "/BI", "/RBI", "D", "A", "GND", ">/e", ">/d", ">/c", ">/b", ">/a", ">/g", ">/f", "VCC"});
constexpr auto k74138 = package({"A", "B", "C", "/G2A", "/G2B", "G1", ">/Y7", "GND", ">/Y6", ">/Y5", ">/Y4", ">/Y3", ">/Y2", ">/Y1", ">/Y0", "VCC"});
constexpr auto k74153 = package({"/1G", "B", "1C3", "1C2", "1C1", "1C0", ">1Y", "GND", ">2Y", "2C0", "2C1", "2C2", "2C3", "A", "/2G", "VCC"});
constexpr auto k74161 = package({"/CLR", "CLK", "A", "B", "C", "D", "ENP", "GND", "/LOAD", "ENT", ">QD", ">QC", ">QB", ">QA", ">RCO", "VCC"});
constexpr auto k74164 = package({"A", "B", ">QA", ">QB", ">QC", ">QD", "GND", "CLK", "/CLR", ">QE", ">QF", ">QG", ">QH", "VCC"});
constexpr auto k74193 = package({"B", ">QB", ">QA", "DOWN", "UP", ">QC", ">QD", "GND", "D", "C", "/LOAD", ">/CO", ">/BO", "CLR", "A", "VCC"});

template <const auto &Package> PinLayout layout(const Params &) {
  std::uint32_t outputs = 0;
  for (const ChipPin &pin : Package) outputs += pin.output;
  return {static_cast<std::uint32_t>(Package.size()) - outputs, outputs};
}

// Place of a supply pin.
constexpr int find(std::span<const ChipPin> pins, char first) { // V or G, with a second letter C or N
  for (std::size_t i = 0; i < pins.size(); ++i)
    if (pins[i].name[0] == first && pins[i].name[1] == (first == 'V' ? 'C' : 'N')) return static_cast<int>(i) + 1;
  return 0;
}

template <const auto &Package, void (*Logic_)(const Pins &)> void evaluate(EvalContext &c) {
  static constexpr int kVcc = find(Package, 'V'), kGnd = find(Package, 'G');
  static_assert(kVcc > 0 && kGnd > 0);
  const Pins p{c, Package};
  if (p.control(kVcc, Logic::One) == Logic::One && p.control(kGnd, Logic::Zero) == Logic::Zero) return Logic_(p);
  for (std::uint64_t &word : c.state()) word = 0;
  for (std::size_t i = 0; i < Package.size() - c.inputCount(); ++i) c.out(i, Logic::X);
}

} // namespace

std::span<const Chip> chips() {
  static constexpr Chip all[] = {
      {"7400", k7400}, {"7402", k7402}, {"7404", k7404}, {"7408", k7400}, {"7432", k7400}, {"7486", k7400},
      {"7474", k7474}, {"7476", k7476}, {"74161", k74161}, {"74193", k74193}, {"74164", k74164},
      {"74138", k74138}, {"74153", k74153}, {"7447", k7447},
  };
  return all;
}

void registerChips(Registry &r) {
  r.add({.id = "7400", .pins = layout<k7400>, .evaluate = evaluate<k7400, quadGate<gate<both, true>>>});
  r.add({.id = "7402", .pins = layout<k7402>, .evaluate = evaluate<k7402, quadNor>});
  r.add({.id = "7404", .pins = layout<k7404>, .evaluate = evaluate<k7404, hexInverter>});
  r.add({.id = "7408", .pins = layout<k7400>, .evaluate = evaluate<k7400, quadGate<both>>});
  r.add({.id = "7432", .pins = layout<k7400>, .evaluate = evaluate<k7400, quadGate<oneOf>>});
  r.add({.id = "7486", .pins = layout<k7400>, .evaluate = evaluate<k7400, quadGate<differ>>});
  r.add({.id = "7474", .pins = layout<k7474>, .evaluate = evaluate<k7474, dualD>, .stateWords = 4});
  r.add({.id = "7476", .pins = layout<k7476>, .evaluate = evaluate<k7476, dualJk>, .stateWords = 4});
  r.add({.id = "74161", .pins = layout<k74161>, .evaluate = evaluate<k74161, counter>, .stateWords = 5});
  r.add({.id = "74193", .pins = layout<k74193>, .evaluate = evaluate<k74193, upDownCounter>, .stateWords = 6});
  r.add({.id = "74164", .pins = layout<k74164>, .evaluate = evaluate<k74164, shiftRegister>, .stateWords = 9});
  r.add({.id = "74138", .pins = layout<k74138>, .evaluate = evaluate<k74138, decoder>});
  r.add({.id = "74153", .pins = layout<k74153>, .evaluate = evaluate<k74153, dualMux>});
  r.add({.id = "7447", .pins = layout<k7447>, .evaluate = evaluate<k7447, segmentDriver>});
}

} // namespace core
