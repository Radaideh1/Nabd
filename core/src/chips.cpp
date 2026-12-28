// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/chips.h"

#include "helpers.h"

#include <string_view>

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
  // Active-low control inputs: One means active. While they are not connected,
  // clear, load and the like are not active, but enable inputs are.
  Logic active(int number) const { return invert(control(number, Logic::One)); }
  Logic enabled(int number) const { return invert(control(number, Logic::Zero)); }
  void out(int number, Logic v) const { c.out(index(number) - static_cast<std::uint32_t>(c.inputCount()), v); }

  template <std::size_t N> Bits<N> bits(const std::array<int, N> &numbers) const {
    Bits<N> result;
    for (std::size_t i = 0; i < N; ++i) result[i] = in(numbers[i]);
    return result;
  }
  template <std::size_t N> void out(const std::array<int, N> &numbers, const Bits<N> &values) const {
    for (std::size_t i = 0; i < N; ++i) out(numbers[i], values[i]);
  }
};

// --- Gates ---

struct GatePins {
  int y;
  std::array<int, 8> in; // 0: not used
};
constexpr GatePins kQuad[] = {{3, {1, 2}}, {6, {4, 5}}, {8, {9, 10}}, {11, {12, 13}}};
constexpr GatePins kQuadNor[] = {{1, {2, 3}}, {4, {5, 6}}, {10, {8, 9}}, {13, {11, 12}}};
constexpr GatePins kQuadCmos[] = {{3, {1, 2}}, {4, {5, 6}}, {10, {8, 9}}, {11, {12, 13}}};
constexpr GatePins kTriple[] = {{12, {1, 2, 13}}, {6, {3, 4, 5}}, {8, {9, 10, 11}}};
constexpr GatePins kDual[] = {{6, {1, 2, 4, 5}}, {8, {9, 10, 12, 13}}};
constexpr GatePins kSingle[] = {{8, {1, 2, 3, 4, 5, 6, 11, 12}}};
constexpr GatePins kHex[] = {{2, {1}}, {4, {3}}, {6, {5}}, {8, {9}}, {10, {11}}, {12, {13}}};

template <const auto &Gates, Logic (*Join)(Logic, Logic), bool Inverted> void gates(const Pins &p) {
  for (const GatePins &gate : Gates) {
    Logic y = p.in(gate.in[0]);
    for (std::size_t i = 1; i < gate.in.size() && gate.in[i] != 0; ++i) y = Join(y, p.in(gate.in[i]));
    p.out(gate.y, Inverted ? invert(y) : y);
  }
}

Logic threeState(Logic enable, Logic v) { return enable == Logic::One ? v : enable == Logic::Zero ? Logic::Z : Logic::X; }

void quadBuffer(const Pins &p) { // 74125
  static constexpr int kGates[4][3] = {{1, 2, 3}, {4, 5, 6}, {10, 9, 8}, {13, 12, 11}};
  for (const auto &[enable, a, y] : kGates) p.out(y, threeState(p.enabled(enable), p.in(a)));
}

void octalBuffer(const Pins &p) { // 74244
  for (const int a : {2, 4, 6, 8}) p.out(20 - a, threeState(p.enabled(1), p.in(a)));
  for (const int a : {11, 13, 15, 17}) p.out(20 - a, threeState(p.enabled(19), p.in(a)));
}

// --- Flip-flops and registers ---

struct FlipFlop {
  int clock, set, reset, j, k, q, notQ; // k is 0 for a D flip-flop
};
constexpr FlipFlop k7474Pins[] = {{3, 4, 1, 2, 0, 5, 6}, {11, 10, 13, 12, 0, 9, 8}};
constexpr FlipFlop k7476Pins[] = {{1, 2, 3, 4, 16, 15, 14}, {6, 7, 8, 9, 12, 11, 10}};
constexpr FlipFlop k74112Pins[] = {{1, 4, 15, 3, 2, 5, 6}, {13, 10, 14, 11, 12, 9, 7}};
constexpr FlipFlop k4013Pins[] = {{3, 6, 4, 5, 0, 1, 2}, {11, 8, 10, 9, 0, 13, 12}};
constexpr FlipFlop k4027Pins[] = {{13, 9, 12, 10, 11, 15, 14}, {3, 7, 4, 6, 5, 1, 2}};

template <const auto &FlipFlops, bool FallingEdge, bool ActiveLow> void flipFlops(const Pins &p) {
  std::size_t word = 0;
  for (const FlipFlop &f : FlipFlops) {
    const auto state = p.c.state().subspan(word, 2);
    word += 2;
    const Logic clock = FallingEdge ? invert(p.in(f.clock)) : p.in(f.clock);
    const Logic set = ActiveLow ? p.active(f.set) : p.control(f.set, Logic::Zero);
    const Logic reset = ActiveLow ? p.active(f.reset) : p.control(f.reset, Logic::Zero);
    const Logic q = clocked(risingEdge(state[1], clock), clock, Bits<1>{load(state[0])}, [&](const Bits<1> &now) {
      return Bits<1>{f.k == 0 ? p.in(f.j) : nextJk(now[0], p.in(f.j), p.in(f.k))};
    })[0];
    // Set and reset together make both outputs 1. What is left when they end
    // is not known, so the stored value becomes X.
    state[0] = store(forced(q, set, reset));
    p.out(f.q, choose(set, Logic::One, forced(q, Logic::Zero, reset)));
    p.out(f.notQ, choose(reset, Logic::One, forced(invert(q), Logic::Zero, set)));
  }
}

// D flip-flops with one clock.
template <std::size_t N, class F> Bits<N> clockedState(const Pins &p, Logic clock, F next) {
  return clocked(risingEdge(p.c.state()[N], clock), clock, loadBits<N>(p.c), next);
}
template <std::size_t N> Bits<N> cleared(Bits<N> q, Logic clear) {
  for (Logic &bit : q) bit = forced(bit, Logic::Zero, clear);
  return q;
}
template <std::size_t N> Bits<N> choose(Logic condition, const Bits<N> &yes, const Bits<N> &no) {
  Bits<N> result;
  for (std::size_t i = 0; i < N; ++i) result[i] = choose(condition, yes[i], no[i]);
  return result;
}

template <std::size_t N>
Bits<N> dRegister(const Pins &p, int clockPin, int clearPin, const std::array<int, N> &d, const std::array<int, N> &outputs) {
  const Bits<N> q = cleared(clockedState<N>(p, p.in(clockPin), [&](const Bits<N> &) { return p.bits(d); }), p.active(clearPin));
  storeBits(p.c, q);
  p.out(outputs, q);
  return q;
}

void hexRegister(const Pins &p) { // 74174
  dRegister<6>(p, 9, 1, {3, 4, 6, 11, 13, 14}, {2, 5, 7, 10, 12, 15});
}
void quadRegister(const Pins &p) { // 74175
  p.out<4>({3, 6, 11, 14}, inverted(dRegister<4>(p, 9, 1, {4, 5, 12, 13}, {2, 7, 10, 15})));
}

constexpr std::array<int, 8> kOctalD{3, 4, 7, 8, 13, 14, 17, 18}, kOctalQ{2, 5, 6, 9, 12, 15, 16, 19};
void octalRegister(const Pins &p) { // 74273
  dRegister<8>(p, 11, 1, kOctalD, kOctalQ);
}
template <bool Latch> void busRegister(const Pins &p) { // 74373 is a latch, 74374 has flip-flops
  const Logic clock = p.in(11);
  Bits<8> q = Latch ? choose(clock, p.bits(kOctalD), loadBits<8>(p.c))
                    : clockedState<8>(p, clock, [&](const Bits<8> &) { return p.bits(kOctalD); });
  storeBits(p.c, q);
  for (Logic &bit : q) bit = threeState(p.enabled(1), bit);
  p.out(kOctalQ, q);
}

// Every bit moves one place up, `serial` comes in at the bottom.
template <std::size_t N> Bits<N> shifted(const Bits<N> &q, Logic serial) {
  Bits<N> next{serial};
  for (std::size_t i = 1; i < N; ++i) next[i] = q[i - 1];
  return next;
}

void serialIn(const Pins &p) { // 74164
  const Logic serial = both(p.in(1), p.in(2));
  const Bits<8> q = cleared(clockedState<8>(p, p.in(8), [&](const Bits<8> &now) { return shifted(now, serial); }), p.active(9));
  storeBits(p.c, q);
  p.out<8>({3, 4, 5, 6, 10, 11, 12, 13}, q);
}

void parallelIn(const Pins &p) { // 74165
  const Logic clock = oneOf(p.in(2), p.control(15, Logic::Zero));
  Bits<8> q = clockedState<8>(p, clock, [&](const Bits<8> &now) { return shifted(now, p.in(10)); });
  q = choose(p.active(1), p.bits<8>({11, 12, 13, 14, 3, 4, 5, 6}), q);
  storeBits(p.c, q);
  p.out(9, q[7]);
  p.out(7, invert(q[7]));
}

void universalShift(const Pins &p) { // 74194
  const Bits<4> data = p.bits<4>({3, 4, 5, 6});
  const Logic s0 = p.in(9), s1 = p.in(10), fromLeft = p.in(2), fromRight = p.in(7);
  const Bits<4> q = clockedState<4>(p, p.in(11), [&](const Bits<4> &now) {
    const Bits<4> back{now[1], now[2], now[3], fromRight};
    return choose(s1, choose(s0, data, back), choose(s0, shifted(now, fromLeft), now));
  });
  const Bits<4> result = cleared(q, p.active(1));
  storeBits(p.c, result);
  p.out<4>({15, 14, 13, 12}, result);
}

void shiftAndStore(const Pins &p) { // 74595
  // State: 8 bits and the clock of the shift register, then the same for the storage.
  const auto state = p.c.state();
  const Logic shiftClock = p.in(11), storeClock = p.in(12);
  const Bits<8> before = loadBits<8>(p.c);
  const Bits<8> shift =
      cleared(clockedState<8>(p, shiftClock, [&](const Bits<8> &now) { return shifted(now, p.in(14)); }), p.active(10));
  Bits<8> stored;
  for (std::size_t i = 0; i < 8; ++i) stored[i] = load(state[9 + i]);
  stored = clocked(risingEdge(state[17], storeClock), storeClock, stored, [&](const Bits<8> &) {
    // Both clocks together: the storage gets the bits from before the shift.
    // An unknown clock can also rise later.
    return storeClock == Logic::X ? choose(Logic::X, before, shift) : before;
  });
  storeBits(p.c, shift);
  for (std::size_t i = 0; i < 8; ++i) state[9 + i] = store(stored[i]);
  p.out(9, shift[7]);
  for (Logic &bit : stored) bit = threeState(p.enabled(13), bit);
  p.out<8>({15, 1, 2, 3, 4, 5, 6, 7}, stored);
}

// --- Counters ---

// The bits after f was applied to the number; f gives -1 for "not known".
template <std::size_t N, class F> Bits<N> mapped(const Bits<N> &q, F f) {
  std::array<Merged, N> merged;
  eachNumber(q, [&](unsigned n) {
    const int result = f(static_cast<int>(n));
    for (std::size_t i = 0; i < N; ++i) merged[i].add(result < 0 ? Logic::X : fromBool((result >> i & 1) != 0));
  });
  Bits<N> bits;
  for (std::size_t i = 0; i < N; ++i) bits[i] = merged[i].value();
  return bits;
}

// Decade counters: what follows a number above 9 differs between makers, so it is X.
template <bool Decade> Bits<4> oneUp(const Bits<4> &q) {
  if constexpr (Decade) return mapped(q, [](int n) { return n > 9 ? -1 : (n + 1) % 10; });
  else return countUp(q, Logic::One);
}
template <bool Decade> Bits<4> oneDown(const Bits<4> &q) {
  if constexpr (Decade) return mapped(q, [](int n) { return n > 9 ? -1 : (n + 9) % 10; });
  else return countDown(q, Logic::One);
}
template <bool Decade> Logic atTop(const Bits<4> &q) { return Decade ? both(q[0], q[3]) : allOnes(q); }

template <bool Decade, bool ClearWithClock> void counter(const Pins &p) { // 74160 to 74163
  const Logic load = p.active(9), clear = p.active(1);
  const Logic trickle = p.control(10, Logic::One), enable = both(p.control(7, Logic::One), trickle);
  const Bits<4> data = p.bits<4>({3, 4, 5, 6});
  Bits<4> q = clockedState<4>(p, p.in(2), [&](const Bits<4> &now) {
    const Bits<4> next = choose(load, data, choose(enable, oneUp<Decade>(now), now));
    return ClearWithClock ? cleared(next, clear) : next;
  });
  if (!ClearWithClock) q = cleared(q, clear);
  storeBits(p.c, q);
  p.out<4>({14, 13, 12, 11}, q);
  p.out(15, both(trickle, atTop<Decade>(q)));
}

constexpr std::array<int, 4> kUpDownData{15, 1, 10, 9}, kUpDownOutputs{3, 2, 6, 7};

template <bool Decade> void upDownCounter(const Pins &p) { // 74190 and 74191
  const Logic clock = p.in(14), enable = p.enabled(4), down = p.control(5, Logic::Zero);
  Bits<4> q = clockedState<4>(p, clock, [&](const Bits<4> &now) {
    return choose(enable, choose(down, oneDown<Decade>(now), oneUp<Decade>(now)), now);
  });
  q = choose(p.active(11), p.bits(kUpDownData), q);
  storeBits(p.c, q);
  p.out(kUpDownOutputs, q);
  const Logic end = choose(down, allOnes(inverted(q)), atTop<Decade>(q));
  p.out(12, end);
  p.out(13, invert(both(end, both(enable, invert(clock)))));
}

template <bool Decade> void twoClockCounter(const Pins &p) { // 74192 and 74193
  const Logic up = p.control(5, Logic::One), down = p.control(4, Logic::One);
  const Edge upEdge = risingEdge(p.c.state()[4], up), downEdge = risingEdge(p.c.state()[5], down);
  Bits<4> q = loadBits<4>(p.c);
  // One clock may only rise while the other one is high.
  if ((upEdge != Edge::No && (downEdge != Edge::No || down != Logic::One)) || (downEdge != Edge::No && up != Logic::One)) {
    q.fill(Logic::X);
  } else if (upEdge != Edge::No) {
    q = clocked(upEdge, up, q, oneUp<Decade>);
  } else {
    q = clocked(downEdge, down, q, oneDown<Decade>);
  }
  q = cleared(choose(p.active(11), p.bits(kUpDownData), q), p.control(14, Logic::Zero));
  storeBits(p.c, q);
  p.out(kUpDownOutputs, q);
  p.out(12, invert(both(invert(up), atTop<Decade>(q))));       // carry
  p.out(13, invert(both(invert(down), allOnes(inverted(q))))); // borrow
}

template <bool Decade> void rippleCounter(const Pins &p) { // 7490 and 7493
  // Two counters in one chip, both on the falling edge. State: A, its clock, B to D, their clock.
  const auto state = p.c.state();
  const Logic clockA = invert(p.in(14)), clockB = invert(p.in(1));
  const Bits<1> a = clocked(risingEdge(state[1], clockA), clockA, Bits<1>{load(state[0])}, inverted<1>);
  const Bits<3> rest = clocked(risingEdge(state[5], clockB), clockB, Bits<3>{load(state[2]), load(state[3]), load(state[4])}, [](const Bits<3> &q) {
    return Decade ? mapped(q, [](int n) { return n > 4 ? -1 : (n + 1) % 5; }) : countUp(q, Logic::One);
  });
  const Logic toZero = both(p.control(2, Logic::Zero), p.control(3, Logic::Zero));
  Bits<4> q = cleared(Bits<4>{a[0], rest[0], rest[1], rest[2]}, toZero);
  if (Decade) q = choose(both(p.control(6, Logic::Zero), p.control(7, Logic::Zero)), Bits<4>{Logic::One, Logic::Zero, Logic::Zero, Logic::One}, q);
  state[0] = store(q[0]);
  for (std::size_t i = 1; i < 4; ++i) state[1 + i] = store(q[i]);
  p.out<4>({12, 9, 8, 11}, q);
}

void ringCounter(const Pins &p) { // 4017
  static constexpr int kOutputs[10] = {3, 2, 4, 7, 10, 1, 5, 6, 9, 11};
  const Logic clock = both(p.in(14), invert(p.control(13, Logic::Zero)));
  const Bits<4> q = cleared(clockedState<4>(p, clock, oneUp<true>), p.control(15, Logic::Zero));
  storeBits(p.c, q);
  std::array<Merged, 10> lit;
  Merged carry;
  eachNumber(q, [&](unsigned n) {
    if (n > 9) return; // cannot happen, only the bits do not say so
    for (unsigned i = 0; i < 10; ++i) lit[i].add(fromBool(i == n));
    carry.add(fromBool(n < 5));
  });
  for (std::size_t i = 0; i < 10; ++i) p.out(kOutputs[i], lit[i].value());
  p.out(12, carry.value());
}

void longCounter(const Pins &p) { // 4040
  const Bits<12> q = cleared(clockedState<12>(p, invert(p.in(10)), [](const Bits<12> &now) { return countUp(now, Logic::One); }), p.control(11, Logic::Zero));
  storeBits(p.c, q);
  p.out<12>({9, 7, 6, 5, 3, 2, 4, 13, 12, 14, 15, 1}, q);
}

// --- Multiplexers, decoders, encoders ---

// One of the data pins, the lowest select bit first.
template <std::size_t N> Logic selected(const Pins &p, const std::array<int, N> &select, const std::array<int, std::size_t{1} << N> &data) {
  Merged y;
  eachNumber(p.bits(select), [&](unsigned n) { y.add(p.in(data[n])); });
  return y.value();
}

void mux8(const Pins &p) { // 74151
  const Logic y = both(p.enabled(7), selected<3>(p, {11, 10, 9}, {4, 3, 2, 1, 15, 14, 13, 12}));
  p.out(5, y);
  p.out(6, invert(y));
}
void dualMux(const Pins &p) { // 74153
  p.out(7, both(p.enabled(1), selected<2>(p, {14, 2}, {6, 5, 4, 3})));
  p.out(9, both(p.enabled(15), selected<2>(p, {14, 2}, {10, 11, 12, 13})));
}
void quadMux(const Pins &p) { // 74157
  static constexpr int kParts[4][3] = {{2, 3, 4}, {5, 6, 7}, {11, 10, 9}, {14, 13, 12}};
  for (const auto &[a, b, y] : kParts) p.out(y, both(p.enabled(15), selected<1>(p, {1}, {a, b})));
}

// Active-low outputs, one for each number.
template <std::size_t N, std::size_t Count>
void decode(const Pins &p, Logic enable, const std::array<int, N> &address, const std::array<int, Count> &outputs) {
  const Bits<N> bits = p.bits(address);
  for (std::size_t i = 0; i < Count; ++i) {
    Merged chosen;
    eachNumber(bits, [&](unsigned n) { chosen.add(fromBool(n == i)); });
    p.out(outputs[i], invert(both(enable, chosen.value())));
  }
}

void decoder(const Pins &p) { // 74138
  const Logic enable = both(p.control(6, Logic::One), both(p.enabled(4), p.enabled(5)));
  decode<3, 8>(p, enable, {1, 2, 3}, {15, 14, 13, 12, 11, 10, 9, 7});
}
void dualDecoder(const Pins &p) { // 74139
  decode<2, 4>(p, p.enabled(1), {2, 3}, {4, 5, 6, 7});
  decode<2, 4>(p, p.enabled(15), {14, 13}, {12, 11, 10, 9});
}
void decimalDecoder(const Pins &p) { // 7442
  decode<4, 10>(p, Logic::One, {15, 14, 13, 12}, {1, 2, 3, 4, 5, 6, 7, 9, 10, 11});
}

// Number of the highest active-low input, 0 if there is none.
template <std::size_t N, std::size_t Count> Bits<N> highest(const Pins &p, unsigned first, const std::array<int, Count> &inputs) {
  Bits<N> code;
  code.fill(Logic::Zero);
  for (std::size_t k = 0; k < Count; ++k)
    for (std::size_t i = 0; i < N; ++i) code[i] = choose(p.active(inputs[k]), fromBool((first + k) >> i & 1), code[i]);
  return code;
}

void decimalEncoder(const Pins &p) { // 74147
  p.out<4>({9, 7, 6, 14}, inverted(highest<4, 9>(p, 1, {11, 12, 13, 1, 2, 3, 4, 5, 10})));
}
void octalEncoder(const Pins &p) { // 74148
  static constexpr std::array<int, 8> kInputs{10, 11, 12, 13, 1, 2, 3, 4};
  const Logic enable = p.enabled(5);
  Logic any = Logic::Zero;
  for (const int input : kInputs) any = oneOf(any, p.active(input));
  const Bits<3> code = highest<3>(p, 0, kInputs);
  static constexpr int kOutputs[3] = {9, 7, 6};
  for (std::size_t i = 0; i < 3; ++i) p.out(kOutputs[i], invert(both(enable, code[i])));
  p.out(14, invert(both(enable, any)));
  p.out(15, invert(both(enable, invert(any))));
}

// Lit segments a to g of a digit, without the tails that other decoders give
// 6 and 9. `blankZero` hides a zero.
Bits<7> segments(const Bits<4> &digit, bool lettersToo, Logic blankZero) {
  static constexpr std::uint8_t kLit[16] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7C, 0x07, 0x7F, 0x67, 0x58, 0x4C, 0x62, 0x69, 0x78, 0x00};
  std::array<Merged, 7> lit;
  eachNumber(digit, [&](unsigned n) {
    for (std::size_t i = 0; i < 7; ++i) {
      const Logic on = fromBool((n < 10 || lettersToo) && (kLit[n] >> i & 1) != 0);
      lit[i].add(n == 0 ? choose(blankZero, Logic::Zero, on) : on);
    }
  });
  Bits<7> result;
  for (std::size_t i = 0; i < 7; ++i) result[i] = lit[i].value();
  return result;
}
constexpr std::array<int, 7> kSegmentPins{13, 12, 11, 10, 9, 15, 14};
constexpr Bits<7> filled(Logic v) { return {v, v, v, v, v, v, v}; }

template <bool ActiveLow> void segmentDriver(const Pins &p) { // 7447 and 7448
  Bits<7> lit = segments(p.bits<4>({7, 1, 2, 6}), true, p.active(5));
  lit = choose(p.active(4), filled(Logic::Zero), choose(p.active(3), filled(Logic::One), lit));
  p.out(kSegmentPins, ActiveLow ? inverted(lit) : lit);
}

void latchedSegmentDriver(const Pins &p) { // 4511
  const Bits<4> digit = choose(p.control(5, Logic::Zero), loadBits<4>(p.c), p.bits<4>({7, 1, 2, 6}));
  storeBits(p.c, digit);
  const Bits<7> lit = segments(digit, false, Logic::Zero);
  p.out(kSegmentPins, choose(p.active(3), filled(Logic::One), choose(p.active(4), filled(Logic::Zero), lit)));
}

// --- Arithmetic ---

struct AdderPins {
  std::array<int, 4> a, b, sum;
  int carryIn, carryOut;
};
constexpr AdderPins k7483Pins{{10, 8, 3, 1}, {11, 7, 4, 16}, {9, 6, 2, 15}, 13, 14};
constexpr AdderPins k74283Pins{{5, 3, 14, 12}, {6, 2, 15, 11}, {4, 1, 13, 10}, 7, 9};

template <const AdderPins &Adder> void adder(const Pins &p) {
  Logic carry = p.in(Adder.carryIn);
  for (std::size_t i = 0; i < 4; ++i) {
    const Logic a = p.in(Adder.a[i]), b = p.in(Adder.b[i]);
    p.out(Adder.sum[i], differ(differ(a, b), carry));
    carry = oneOf(both(a, b), both(carry, oneOf(a, b)));
  }
  p.out(Adder.carryOut, carry);
}

void comparator(const Pins &p) { // 7485
  // If the numbers are equal, the inputs from the lower digits decide.
  const Logic lessIn = p.control(2, Logic::Zero), equalIn = p.control(3, Logic::One), greaterIn = p.control(4, Logic::Zero);
  Logic equal = equalIn, greater = both(invert(equalIn), invert(lessIn)), less = both(invert(equalIn), invert(greaterIn));
  static constexpr int kBits[4][2] = {{10, 9}, {12, 11}, {13, 14}, {15, 1}};
  for (const auto &[pinA, pinB] : kBits) {
    const Logic a = p.in(pinA), b = p.in(pinB);
    greater = choose(a, choose(b, greater, Logic::One), choose(b, Logic::Zero, greater));
    less = choose(a, choose(b, less, Logic::Zero), choose(b, Logic::One, less));
    equal = choose(a, choose(b, equal, Logic::Zero), choose(b, Logic::Zero, equal));
  }
  p.out(5, greater);
  p.out(6, equal);
  p.out(7, less);
}

// --- Packages ---

constexpr auto k7400 = package({"1A", "1B", ">1Y", "2A", "2B", ">2Y", "GND", ">3Y", "3A", "3B", ">4Y", "4A", "4B", "VCC"});
constexpr auto k7402 = package({">1Y", "1A", "1B", ">2Y", "2A", "2B", "GND", "3A", "3B", ">3Y", "4A", "4B", ">4Y", "VCC"});
constexpr auto k7404 = package({"1A", ">1Y", "2A", ">2Y", "3A", ">3Y", "GND", ">4Y", "4A", ">5Y", "5A", ">6Y", "6A", "VCC"});
constexpr auto k7410 = package({"1A", "1B", "2A", "2B", "2C", ">2Y", "GND", ">3Y", "3A", "3B", "3C", ">1Y", "1C", "VCC"});
constexpr auto k7420 = package({"1A", "1B", "NC", "1C", "1D", ">1Y", "GND", ">2Y", "2A", "2B", "NC", "2C", "2D", "VCC"});
constexpr auto k7430 = package({"A", "B", "C", "D", "E", "F", "GND", ">Y", "NC", "NC", "G", "H", "NC", "VCC"});
constexpr auto k74125 = package({"/1G", "1A", ">1Y", "/2G", "2A", ">2Y", "GND", ">3Y", "3A", "/3G", ">4Y", "4A", "/4G", "VCC"});
constexpr auto k74244 = package({"/1G", "1A1", ">2Y4", "1A2", ">2Y3", "1A3", ">2Y2", "1A4", ">2Y1", "GND", "2A1", ">1Y4", "2A2", ">1Y3", "2A3", ">1Y2", "2A4", ">1Y1", "/2G", "VCC"});
constexpr auto k7474 = package({"/1CLR", "1D", "1CLK", "/1PRE", ">1Q", ">/1Q", "GND", ">/2Q", ">2Q", "/2PRE", "2CLK", "2D", "/2CLR", "VCC"});
constexpr auto k7476 = package({"1CLK", "/1PRE", "/1CLR", "1J", "VCC", "2CLK", "/2PRE", "/2CLR", "2J", ">/2Q", ">2Q", "2K", "GND", ">/1Q", ">1Q", "1K"});
constexpr auto k74112 = package({"1CLK", "1K", "1J", "/1PRE", ">1Q", ">/1Q", ">/2Q", "GND", ">2Q", "/2PRE", "2J", "2K", "2CLK", "/2CLR", "/1CLR", "VCC"});
constexpr auto k74174 = package({"/CLR", ">1Q", "1D", "2D", ">2Q", "3D", ">3Q", "GND", "CLK", ">4Q", "4D", ">5Q", "5D", "6D", ">6Q", "VCC"});
constexpr auto k74175 = package({"/CLR", ">1Q", ">/1Q", "1D", "2D", ">/2Q", ">2Q", "GND", "CLK", ">3Q", ">/3Q", "3D", "4D", ">/4Q", ">4Q", "VCC"});
constexpr auto k74273 = package({"/CLR", ">1Q", "1D", "2D", ">2Q", ">3Q", "3D", "4D", ">4Q", "GND", "CLK", ">5Q", "5D", "6D", ">6Q", ">7Q", "7D", "8D", ">8Q", "VCC"});
constexpr auto k74373 = package({"/OC", ">1Q", "1D", "2D", ">2Q", ">3Q", "3D", "4D", ">4Q", "GND", "C", ">5Q", "5D", "6D", ">6Q", ">7Q", "7D", "8D", ">8Q", "VCC"});
constexpr auto k74374 = package({"/OC", ">1Q", "1D", "2D", ">2Q", ">3Q", "3D", "4D", ">4Q", "GND", "CLK", ">5Q", "5D", "6D", ">6Q", ">7Q", "7D", "8D", ">8Q", "VCC"});
constexpr auto k74164 = package({"A", "B", ">QA", ">QB", ">QC", ">QD", "GND", "CLK", "/CLR", ">QE", ">QF", ">QG", ">QH", "VCC"});
constexpr auto k74165 = package({"SH/LD", "CLK", "E", "F", "G", "H", ">/QH", "GND", ">QH", "SER", "A", "B", "C", "D", "INH", "VCC"});
constexpr auto k74194 = package({"/CLR", "SR", "A", "B", "C", "D", "SL", "GND", "S0", "S1", "CLK", ">QD", ">QC", ">QB", ">QA", "VCC"});
constexpr auto k74595 = package({">QB", ">QC", ">QD", ">QE", ">QF", ">QG", ">QH", "GND", ">QH'", "/SRCLR", "SRCLK", "RCLK", "/OE", "SER", ">QA", "VCC"});
constexpr auto k7490 = package({"CKB", "R01", "R02", "NC", "VCC", "R91", "R92", ">QC", ">QB", "GND", ">QD", ">QA", "NC", "CKA"});
constexpr auto k7493 = package({"CKB", "R01", "R02", "NC", "VCC", "NC", "NC", ">QC", ">QB", "GND", ">QD", ">QA", "NC", "CKA"});
constexpr auto k74161 = package({"/CLR", "CLK", "A", "B", "C", "D", "ENP", "GND", "/LOAD", "ENT", ">QD", ">QC", ">QB", ">QA", ">RCO", "VCC"});
constexpr auto k74190 = package({"B", ">QB", ">QA", "/CTEN", "D/U", ">QC", ">QD", "GND", "D", "C", "/LOAD", ">MAX/MIN", ">/RCO", "CLK", "A", "VCC"});
constexpr auto k74193 = package({"B", ">QB", ">QA", "DOWN", "UP", ">QC", ">QD", "GND", "D", "C", "/LOAD", ">/CO", ">/BO", "CLR", "A", "VCC"});
constexpr auto k74138 = package({"A", "B", "C", "/G2A", "/G2B", "G1", ">/Y7", "GND", ">/Y6", ">/Y5", ">/Y4", ">/Y3", ">/Y2", ">/Y1", ">/Y0", "VCC"});
constexpr auto k74139 = package({"/1G", "1A", "1B", ">/1Y0", ">/1Y1", ">/1Y2", ">/1Y3", "GND", ">/2Y3", ">/2Y2", ">/2Y1", ">/2Y0", "2B", "2A", "/2G", "VCC"});
constexpr auto k74151 = package({"I3", "I2", "I1", "I0", ">Z", ">/Z", "/E", "GND", "S2", "S1", "S0", "I7", "I6", "I5", "I4", "VCC"});
constexpr auto k74153 = package({"/1G", "B", "1C3", "1C2", "1C1", "1C0", ">1Y", "GND", ">2Y", "2C0", "2C1", "2C2", "2C3", "A", "/2G", "VCC"});
constexpr auto k74157 = package({"S", "A1", "B1", ">Y1", "A2", "B2", ">Y2", "GND", ">Y3", "B3", "A3", ">Y4", "B4", "A4", "/G", "VCC"});
constexpr auto k74147 = package({"/4", "/5", "/6", "/7", "/8", ">/C", ">/B", "GND", ">/A", "/9", "/1", "/2", "/3", ">/D", "NC", "VCC"});
constexpr auto k74148 = package({"/4", "/5", "/6", "/7", "/EI", ">/A2", ">/A1", "GND", ">/A0", "/0", "/1", "/2", "/3", ">/GS", ">/EO", "VCC"});
constexpr auto k7442 = package({">/0", ">/1", ">/2", ">/3", ">/4", ">/5", ">/6", "GND", ">/7", ">/8", ">/9", "D", "C", "B", "A", "VCC"});
constexpr auto k7447 = package({"B", "C", "/LT", "/BI", "/RBI", "D", "A", "GND", ">/e", ">/d", ">/c", ">/b", ">/a", ">/g", ">/f", "VCC"});
constexpr auto k7448 = package({"B", "C", "/LT", "/BI", "/RBI", "D", "A", "GND", ">e", ">d", ">c", ">b", ">a", ">g", ">f", "VCC"});
constexpr auto k7483 = package({"A4", ">S3", "A3", "B3", "VCC", ">S2", "B2", "A2", ">S1", "A1", "B1", "GND", "C0", ">C4", ">S4", "B4"});
constexpr auto k74283 = package({">S2", "B2", "A2", ">S1", "A1", "B1", "C0", "GND", ">C4", ">S4", "B4", "A4", ">S3", "A3", "B3", "VCC"});
constexpr auto k7485 = package({"B3", "A<Bin", "A=Bin", "A>Bin", ">A>Bout", ">A=Bout", ">A<Bout", "GND", "B0", "A0", "B1", "A1", "A2", "B2", "A3", "VCC"});

constexpr auto k4001 = package({"1A", "1B", ">1Y", ">2Y", "2A", "2B", "VSS", "3A", "3B", ">3Y", ">4Y", "4A", "4B", "VDD"});
constexpr auto k4069 = package({"1A", ">1Y", "2A", ">2Y", "3A", ">3Y", "VSS", ">4Y", "4A", ">5Y", "5A", ">6Y", "6A", "VDD"});
constexpr auto k4013 = package({">1Q", ">/1Q", "1CLK", "1RST", "1D", "1SET", "VSS", "2SET", "2D", "2RST", "2CLK", ">/2Q", ">2Q", "VDD"});
constexpr auto k4027 = package({">2Q", ">/2Q", "2CLK", "2RST", "2K", "2J", "2SET", "VSS", "1SET", "1J", "1K", "1RST", "1CLK", ">/1Q", ">1Q", "VDD"});
constexpr auto k4017 = package({">Q5", ">Q1", ">Q0", ">Q2", ">Q6", ">Q7", ">Q3", "VSS", ">Q8", ">Q4", ">Q9", ">CO", "INH", "CLK", "RST", "VDD"});
constexpr auto k4040 = package({">Q12", ">Q6", ">Q5", ">Q7", ">Q4", ">Q3", ">Q2", "VSS", ">Q1", "CLK", "RST", ">Q9", ">Q8", ">Q10", ">Q11", "VDD"});
constexpr auto k4511 = package({"B", "C", "/LT", "/BL", "LE", "D", "A", "VSS", ">e", ">d", ">c", ">b", ">a", ">g", ">f", "VDD"});

// --- Registration ---

template <const auto &Package> PinLayout layout(const Params &) {
  std::uint32_t outputs = 0;
  for (const ChipPin &pin : Package) outputs += pin.output;
  return {static_cast<std::uint32_t>(Package.size()) - outputs, outputs};
}

constexpr int find(std::span<const ChipPin> pins, std::string_view name, std::string_view otherName) {
  for (std::size_t i = 0; i < pins.size(); ++i)
    if (pins[i].name == name || pins[i].name == otherName) return static_cast<int>(i) + 1;
  return 0;
}

template <const auto &Package, void (*Function)(const Pins &)> void evaluate(EvalContext &c) {
  static constexpr int kPlus = find(Package, "VCC", "VDD"), kGround = find(Package, "GND", "VSS");
  static_assert(kPlus > 0 && kGround > 0);
  const Pins p{c, Package};
  if (p.control(kPlus, Logic::One) == Logic::One && p.control(kGround, Logic::Zero) == Logic::Zero) return Function(p);
  for (std::uint64_t &word : c.state()) word = 0;
  for (std::size_t i = 0; i < Package.size() - c.inputCount(); ++i) c.out(i, Logic::X);
}

struct Definition {
  Chip chip;
  PinLayout (*pins)(const Params &);
  void (*evaluate)(EvalContext &);
  std::uint32_t stateWords;
};
template <const auto &Package, void (*Function)(const Pins &)> constexpr Definition define(const char *id, std::uint32_t stateWords = 0) {
  return {{id, Package}, layout<Package>, evaluate<Package, Function>, stateWords};
}

constexpr Definition kChips[] = {
    define<k7400, gates<kQuad, both, true>>("7400"),
    define<k7402, gates<kQuadNor, oneOf, true>>("7402"),
    define<k7404, gates<kHex, both, true>>("7404"),
    define<k7400, gates<kQuad, both, false>>("7408"),
    define<k7410, gates<kTriple, both, true>>("7410"),
    define<k7410, gates<kTriple, both, false>>("7411"),
    define<k7420, gates<kDual, both, true>>("7420"),
    define<k7410, gates<kTriple, oneOf, true>>("7427"),
    define<k7430, gates<kSingle, both, true>>("7430"),
    define<k7400, gates<kQuad, oneOf, false>>("7432"),
    define<k7400, gates<kQuad, differ, false>>("7486"),
    define<k74125, quadBuffer>("74125"),
    define<k74244, octalBuffer>("74244"),
    define<k7474, flipFlops<k7474Pins, false, true>>("7474", 4),
    define<k7476, flipFlops<k7476Pins, true, true>>("7476", 4),
    define<k74112, flipFlops<k74112Pins, true, true>>("74112", 4),
    define<k74174, hexRegister>("74174", 7),
    define<k74175, quadRegister>("74175", 5),
    define<k74273, octalRegister>("74273", 9),
    define<k74373, busRegister<true>>("74373", 8),
    define<k74374, busRegister<false>>("74374", 9),
    define<k74164, serialIn>("74164", 9),
    define<k74165, parallelIn>("74165", 9),
    define<k74194, universalShift>("74194", 5),
    define<k74595, shiftAndStore>("74595", 18),
    define<k7490, rippleCounter<true>>("7490", 6),
    define<k7493, rippleCounter<false>>("7493", 6),
    define<k74161, counter<true, false>>("74160", 5),
    define<k74161, counter<false, false>>("74161", 5),
    define<k74161, counter<true, true>>("74162", 5),
    define<k74161, counter<false, true>>("74163", 5),
    define<k74190, upDownCounter<true>>("74190", 5),
    define<k74190, upDownCounter<false>>("74191", 5),
    define<k74193, twoClockCounter<true>>("74192", 6),
    define<k74193, twoClockCounter<false>>("74193", 6),
    define<k74138, decoder>("74138"),
    define<k74139, dualDecoder>("74139"),
    define<k7442, decimalDecoder>("7442"),
    define<k74147, decimalEncoder>("74147"),
    define<k74148, octalEncoder>("74148"),
    define<k74151, mux8>("74151"),
    define<k74153, dualMux>("74153"),
    define<k74157, quadMux>("74157"),
    define<k7447, segmentDriver<true>>("7447"),
    define<k7448, segmentDriver<false>>("7448"),
    define<k7483, adder<k7483Pins>>("7483"),
    define<k74283, adder<k74283Pins>>("74283"),
    define<k7485, comparator>("7485"),
    define<k4001, gates<kQuadCmos, oneOf, true>>("4001"),
    define<k4001, gates<kQuadCmos, both, true>>("4011"),
    define<k4001, gates<kQuadCmos, differ, false>>("4070"),
    define<k4001, gates<kQuadCmos, oneOf, false>>("4071"),
    define<k4001, gates<kQuadCmos, differ, true>>("4077"),
    define<k4001, gates<kQuadCmos, both, false>>("4081"),
    define<k4069, gates<kHex, both, true>>("4069"),
    define<k4013, flipFlops<k4013Pins, false, false>>("4013", 4),
    define<k4027, flipFlops<k4027Pins, false, false>>("4027", 4),
    define<k4017, ringCounter>("4017", 5),
    define<k4040, longCounter>("4040", 13),
    define<k4511, latchedSegmentDriver>("4511", 4),
};

} // namespace

std::span<const Chip> chips() {
  static constexpr auto all = [] {
    std::array<Chip, std::size(kChips)> list{};
    for (std::size_t i = 0; i < list.size(); ++i) list[i] = kChips[i].chip;
    return list;
  }();
  return all;
}

void registerChips(Registry &r) {
  for (const Definition &d : kChips) r.add({.id = d.chip.id, .pins = d.pins, .evaluate = d.evaluate, .stateWords = d.stateWords});
}

} // namespace core
