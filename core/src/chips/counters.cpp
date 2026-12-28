// SPDX-License-Identifier: GPL-3.0-or-later
// Counters.
#include "package.h"

namespace core::chip {
namespace {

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

struct RipplePins {
  int clockA, clockB, zero1, zero2, nine1, nine2; // the last two are 0 if there are none
  std::array<int, 4> q;
};
constexpr RipplePins k7490Pins{14, 1, 2, 3, 6, 7, {12, 9, 8, 11}}, k7493Pins{14, 1, 2, 3, 0, 0, {12, 9, 8, 11}};
constexpr RipplePins k7492Pins{14, 1, 6, 7, 0, 0, {12, 11, 9, 8}};
constexpr RipplePins k74290Pins{10, 11, 12, 13, 1, 3, {9, 5, 4, 8}}, k74293Pins{10, 11, 12, 13, 0, 0, {9, 5, 4, 8}};

// What follows a number of the second counter: 5, 6 or 8 steps. The 7492 leaves out 3.
int fiveSteps(int n) { return n > 4 ? -1 : (n + 1) % 5; }
int sixSteps(int n) { return n == 3 || n == 7 ? -1 : n == 2 ? 4 : n == 6 ? 0 : n + 1; }
int eightSteps(int n) { return (n + 1) % 8; }

template <const RipplePins &Chip, int (*Next)(int)> void rippleCounter(const Pins &p) {
  // Two counters in one chip, both on the falling edge. State: A, its clock, B to D, their clock.
  const auto state = p.c.state();
  const Logic clockA = invert(p.in(Chip.clockA)), clockB = invert(p.in(Chip.clockB));
  const Bits<1> a = clocked(risingEdge(state[1], clockA), clockA, Bits<1>{load(state[0])}, inverted<1>);
  const Bits<3> rest = clocked(risingEdge(state[5], clockB), clockB, Bits<3>{load(state[2]), load(state[3]), load(state[4])}, [](const Bits<3> &q) { return mapped(q, Next); });
  const Logic toZero = both(p.control(Chip.zero1, Logic::Zero), p.control(Chip.zero2, Logic::Zero));
  Bits<4> q = cleared(Bits<4>{a[0], rest[0], rest[1], rest[2]}, toZero);
  if (Chip.nine1 != 0)
    q = choose(both(p.control(Chip.nine1, Logic::Zero), p.control(Chip.nine2, Logic::Zero)), Bits<4>{Logic::One, Logic::Zero, Logic::Zero, Logic::One}, q);
  state[0] = store(q[0]);
  for (std::size_t i = 1; i < 4; ++i) state[1 + i] = store(q[i]);
  p.out(Chip.q, q);
}

// 4017 and 4022: one output for each number.
template <std::size_t N, const std::array<int, N> &Outputs> void ringCounter(const Pins &p) {
  const Logic clock = both(p.in(14), invert(p.control(13, Logic::Zero)));
  const auto next = [](const Bits<4> &q) { return mapped(q, [](int n) { return n >= static_cast<int>(N) ? -1 : (n + 1) % static_cast<int>(N); }); };
  const Bits<4> q = cleared(clockedState<4>(p, clock, next), p.control(15, Logic::Zero));
  storeBits(p.c, q);
  std::array<Merged, N> lit;
  Merged carry;
  eachNumber(q, [&](unsigned n) {
    if (n >= N) return; // cannot happen, only the bits do not say so
    for (unsigned i = 0; i < N; ++i) lit[i].add(fromBool(i == n));
    carry.add(fromBool(n < N / 2));
  });
  for (std::size_t i = 0; i < N; ++i) p.out(Outputs[i], lit[i].value());
  p.out(12, carry.value());
}
constexpr std::array<int, 10> k4017Outputs{3, 2, 4, 7, 10, 1, 5, 6, 9, 11};
constexpr std::array<int, 8> k4022Outputs{2, 1, 3, 7, 11, 4, 5, 10};

// 4020, 4024 and 4040. A bit without a pin has the number 0.
template <std::size_t N, const std::array<int, N> &Outputs, int Clock, int Reset> void longCounter(const Pins &p) {
  const Bits<N> q = cleared(clockedState<N>(p, invert(p.in(Clock)), [](const Bits<N> &now) { return countUp(now, Logic::One); }), p.control(Reset, Logic::Zero));
  storeBits(p.c, q);
  for (std::size_t i = 0; i < N; ++i)
    if (Outputs[i] != 0) p.out(Outputs[i], q[i]);
}
constexpr std::array<int, 14> k4020Outputs{9, 0, 0, 7, 5, 4, 6, 13, 12, 14, 15, 1, 2, 3};
constexpr std::array<int, 7> k4024Outputs{12, 11, 9, 6, 5, 4, 3};
constexpr std::array<int, 12> k4040Outputs{9, 7, 6, 5, 3, 2, 4, 13, 12, 14, 15, 1};

// 1 at the last number in the direction of counting.
template <bool Decade> Logic atEnd(Logic up, const Bits<4> &q) { return choose(up, atTop<Decade>(q), allOnes(inverted(q))); }

template <bool Decade> void clockedUpDown(const Pins &p) { // 74168 and 74169
  const Logic up = p.control(1, Logic::One), enable = both(p.enabled(7), p.enabled(10));
  const Bits<4> q = clockedState<4>(p, p.in(2), [&](const Bits<4> &now) {
    return choose(p.active(9), p.bits<4>({3, 4, 5, 6}), choose(enable, choose(up, oneUp<Decade>(now), oneDown<Decade>(now)), now));
  });
  storeBits(p.c, q);
  p.out<4>({14, 13, 12, 11}, q);
  p.out(15, invert(both(p.enabled(10), atEnd<Decade>(up, q))));
}

template <bool Decade> void busUpDown(const Pins &p) { // 74568 and 74569
  const Logic up = p.control(1, Logic::One), clock = p.in(2), enable = both(p.enabled(7), p.enabled(12));
  const Bits<4> q = cleared(clockedState<4>(p, clock, [&](const Bits<4> &now) {
    const Bits<4> next = choose(p.active(11), p.bits<4>({3, 4, 5, 6}), choose(enable, choose(up, oneUp<Decade>(now), oneDown<Decade>(now)), now));
    return cleared(next, p.active(9));
  }), p.active(8));
  storeBits(p.c, q);
  p.out<4>({16, 15, 14, 13}, threeState(p.enabled(17), q));
  const Logic end = atEnd<Decade>(up, q);
  p.out(19, invert(both(p.enabled(12), end)));
  p.out(18, invert(both(both(enable, end), invert(clock))));
}

void presetRipple(const Pins &p) { // 74197: two ripple counters, falling edge
  const auto state = p.c.state();
  const Logic clockA = invert(p.in(8)), clockB = invert(p.in(6));
  const Bits<1> a = clocked(risingEdge(state[1], clockA), clockA, Bits<1>{load(state[0])}, inverted<1>);
  const Bits<3> rest = clocked(risingEdge(state[5], clockB), clockB, Bits<3>{load(state[2]), load(state[3]), load(state[4])},
                               [](const Bits<3> &q) { return countUp(q, Logic::One); });
  const Bits<4> q = cleared(choose(p.active(1), p.bits<4>({4, 10, 3, 11}), Bits<4>{a[0], rest[0], rest[1], rest[2]}), p.active(13));
  state[0] = store(q[0]);
  for (std::size_t i = 1; i < 4; ++i) state[1 + i] = store(q[i]);
  p.out<4>({5, 9, 2, 12}, q);
}

void johnsonCounter(const Pins &p) { // 4018: connect an output to DATA to divide by 2 to 10
  Bits<5> q = clockedState<5>(p, p.in(14), [&](const Bits<5> &now) {
    return Bits<5>{p.in(1), now[0], now[1], now[2], now[3]};
  });
  q = cleared(choose(p.control(10, Logic::Zero), p.bits<5>({2, 3, 7, 9, 12}), q), p.control(15, Logic::Zero));
  storeBits(p.c, q);
  p.out<5>({5, 4, 6, 11, 13}, inverted(q));
}

constexpr std::array<int, 4> kCmosData{4, 12, 13, 3}, kCmosOutputs{6, 11, 14, 2};
// One step of a CMOS counter with a preset input.
template <bool Decade> Bits<4> upDownStep(const Pins &p, Logic up, Logic enable) {
  const Bits<4> q = clockedState<4>(p, p.in(15), [&](const Bits<4> &now) {
    return choose(enable, choose(up, oneUp<Decade>(now), oneDown<Decade>(now)), now);
  });
  return choose(p.control(1, Logic::Zero), p.bits(kCmosData), q);
}
template <bool Decade> void presetUpDown(const Pins &p) { // 4510 and 4516
  const Logic up = p.control(10, Logic::One), enable = p.enabled(5);
  const Bits<4> q = cleared(upDownStep<Decade>(p, up, enable), p.control(9, Logic::Zero));
  storeBits(p.c, q);
  p.out(kCmosOutputs, q);
  p.out(7, invert(both(enable, atEnd<Decade>(up, q))));
}
void binaryOrDecade(const Pins &p) { // 4029
  const Logic binary = p.control(9, Logic::One), up = p.control(10, Logic::One), enable = p.enabled(5);
  const Bits<4> now = clockedState<4>(p, p.in(15), [&](const Bits<4> &q) {
    const Bits<4> inBinary = choose(up, oneUp<false>(q), oneDown<false>(q)), inDecade = choose(up, oneUp<true>(q), oneDown<true>(q));
    return choose(enable, choose(binary, inBinary, inDecade), q);
  });
  const Bits<4> q = choose(p.control(1, Logic::Zero), p.bits(kCmosData), now);
  storeBits(p.c, q);
  p.out(kCmosOutputs, q);
  p.out(7, invert(both(enable, choose(binary, atEnd<false>(up, q), atEnd<true>(up, q)))));
}

template <bool Decade> void dualCounter(const Pins &p) { // 4518 and 4520
  std::size_t word = 0;
  for (const int first : {0, 8}) {
    const auto state = p.c.state().subspan(word, 5);
    word += 5;
    // Counts when the clock rises while EN is 1, or when EN falls while the clock is 0.
    const Logic clock = oneOf(p.in(first + 1), invert(p.control(first + 2, Logic::One)));
    Bits<4> q{load(state[0]), load(state[1]), load(state[2]), load(state[3])};
    q = cleared(clocked(risingEdge(state[4], clock), clock, q, oneUp<Decade>), p.control(first + 7, Logic::Zero));
    for (std::size_t i = 0; i < 4; ++i) {
      state[i] = store(q[i]);
      p.out(first + 3 + static_cast<int>(i), q[i]);
    }
  }
}

template <bool Decade> void downCounter(const Pins &p) { // 4522 and 4526
  const Logic clock = both(p.in(6), invert(p.control(4, Logic::Zero)));
  const Logic preset = p.control(3, Logic::Zero), reset = p.control(10, Logic::Zero);
  const Bits<4> q = cleared(choose(preset, p.bits<4>({5, 11, 14, 2}), clockedState<4>(p, clock, oneDown<Decade>)), reset);
  storeBits(p.c, q);
  p.out<4>({7, 9, 15, 1}, q);
  p.out(12, both(allOnes(inverted(q)), choose(preset, reset, p.control(13, Logic::One)))); // see the function table
}

// --- Packages ---

constexpr auto k7490 = package({"CKB", "R01", "R02", "NC", "VCC", "R91", "R92", ">QC", ">QB", "GND", ">QD", ">QA", "NC", "CKA"});
constexpr auto k7493 = package({"CKB", "R01", "R02", "NC", "VCC", "NC", "NC", ">QC", ">QB", "GND", ">QD", ">QA", "NC", "CKA"});
constexpr auto k74161 = package({"/CLR", "CLK", "A", "B", "C", "D", "ENP", "GND", "/LOAD", "ENT", ">QD", ">QC", ">QB", ">QA", ">RCO", "VCC"});
constexpr auto k74190 = package({"B", ">QB", ">QA", "/CTEN", "D/U", ">QC", ">QD", "GND", "D", "C", "/LOAD", ">MAX/MIN", ">/RCO", "CLK", "A", "VCC"});
constexpr auto k74193 = package({"B", ">QB", ">QA", "DOWN", "UP", ">QC", ">QD", "GND", "D", "C", "/LOAD", ">/CO", ">/BO", "CLR", "A", "VCC"});
constexpr auto k4017 = package({">Q5", ">Q1", ">Q0", ">Q2", ">Q6", ">Q7", ">Q3", "VSS", ">Q8", ">Q4", ">Q9", ">CO", "INH", "CLK", "RST", "VDD"});
constexpr auto k4040 = package({">Q12", ">Q6", ">Q5", ">Q7", ">Q4", ">Q3", ">Q2", "VSS", ">Q1", "CLK", "RST", ">Q9", ">Q8", ">Q10", ">Q11", "VDD"});
constexpr auto k7492 = package({"CKB", "NC", "NC", "NC", "VCC", "R01", "R02", ">QD", ">QC", "GND", ">QB", ">QA", "NC", "CKA"});
constexpr auto k74168 = package({"U/D", "CLK", "A", "B", "C", "D", "/ENP", "GND", "/LOAD", "/ENT", ">QD", ">QC", ">QB", ">QA", ">/RCO", "VCC"});
constexpr auto k74197 = package({"/LOAD", ">QC", "C", "A", ">QA", "CKB", "GND", "CKA", ">QB", "B", "D", ">QD", "/CLR", "VCC"});
constexpr auto k74290 = package({"R91", "NC", "R92", ">QC", ">QB", "NC", "GND", ">QD", ">QA", "CKA", "CKB", "R01", "R02", "VCC"});
constexpr auto k74293 = package({"NC", "NC", "NC", ">QC", ">QB", "NC", "GND", ">QD", ">QA", "CKA", "CKB", "R01", "R02", "VCC"});
constexpr auto k74568 = package({"U/D", "CLK", "A", "B", "C", "D", "/ENP", "/ACLR", "/SCLR", "GND", "/LOAD", "/ENT", "~QD", "~QC", "~QB", "~QA", "/OE", ">/CCO", ">/RCO", "VCC"});
constexpr auto k4018 = package({"DATA", "P1", "P2", ">/Q2", ">/Q1", ">/Q3", "P3", "VSS", "P4", "PE", ">/Q4", "P5", ">/Q5", "CLK", "RST", "VDD"});
constexpr auto k4020 = package({">Q12", ">Q13", ">Q14", ">Q6", ">Q5", ">Q7", ">Q4", "VSS", ">Q1", "CLK", "RST", ">Q9", ">Q8", ">Q10", ">Q11", "VDD"});
constexpr auto k4022 = package({">Q1", ">Q0", ">Q2", ">Q5", ">Q6", "NC", ">Q3", "VSS", "NC", ">Q7", ">Q4", ">CO", "INH", "CLK", "RST", "VDD"});
constexpr auto k4024 = package({"CLK", "RST", ">Q7", ">Q6", ">Q5", ">Q4", "VSS", "NC", ">Q3", "NC", ">Q2", ">Q1", "NC", "VDD"});
constexpr auto k4029 = package({"PE", ">Q4", "P4", "P1", "/CI", ">Q1", ">/CO", "VSS", "B/D", "U/D", ">Q2", "P2", "P3", ">Q3", "CLK", "VDD"});
constexpr auto k4510 = package({"PE", ">Q4", "P4", "P1", "/CI", ">Q1", ">/CO", "VSS", "RST", "U/D", ">Q2", "P2", "P3", ">Q3", "CLK", "VDD"});
constexpr auto k4518 = package({"ACLK", "AEN", ">AQ1", ">AQ2", ">AQ3", ">AQ4", "ARST", "VSS", "BCLK", "BEN", ">BQ1", ">BQ2", ">BQ3", ">BQ4", "BRST", "VDD"});
constexpr auto k4526 = package({">Q3", "P3", "PE", "INH", "P0", "CLK", ">Q0", "VSS", ">Q1", "RST", "P1", ">ZERO", "CF", "P2", ">Q2", "VDD"});

constexpr Definition kChips[] = {
    define<k7490, rippleCounter<k7490Pins, fiveSteps>>("7490", 6),
    define<k7493, rippleCounter<k7493Pins, eightSteps>>("7493", 6),
    define<k74161, counter<true, false>>("74160", 5),
    define<k74161, counter<false, false>>("74161", 5),
    define<k74161, counter<true, true>>("74162", 5),
    define<k74161, counter<false, true>>("74163", 5),
    define<k74190, upDownCounter<true>>("74190", 5),
    define<k74190, upDownCounter<false>>("74191", 5),
    define<k74193, twoClockCounter<true>>("74192", 6),
    define<k74193, twoClockCounter<false>>("74193", 6),
    define<k4017, ringCounter<10, k4017Outputs>>("4017", 5),
    define<k4040, longCounter<12, k4040Outputs, 10, 11>>("4040", 13),
    define<k7492, rippleCounter<k7492Pins, sixSteps>>("7492", 6),
    define<k74290, rippleCounter<k74290Pins, fiveSteps>>("74290", 6),
    define<k74293, rippleCounter<k74293Pins, eightSteps>>("74293", 6),
    define<k74168, clockedUpDown<true>>("74168", 5),
    define<k74168, clockedUpDown<false>>("74169", 5),
    define<k74197, presetRipple>("74197", 6),
    define<k74568, busUpDown<true>>("74568", 5),
    define<k74568, busUpDown<false>>("74569", 5),
    define<k4018, johnsonCounter>("4018", 6),
    define<k4020, longCounter<14, k4020Outputs, 10, 11>>("4020", 15),
    define<k4022, ringCounter<8, k4022Outputs>>("4022", 5),
    define<k4024, longCounter<7, k4024Outputs, 1, 2>>("4024", 8),
    define<k4029, binaryOrDecade>("4029", 5),
    define<k4510, presetUpDown<true>>("4510", 5),
    define<k4510, presetUpDown<false>>("4516", 5),
    define<k4518, dualCounter<true>>("4518", 10),
    define<k4518, dualCounter<false>>("4520", 10),
    define<k4526, downCounter<true>>("4522", 5),
    define<k4526, downCounter<false>>("4526", 5),
};

} // namespace

std::span<const Definition> counterChips() { return kChips; }

} // namespace core::chip
