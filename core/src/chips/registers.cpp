// SPDX-License-Identifier: GPL-3.0-or-later
// Flip-flops, latches, registers and shift registers.
#include "package.h"

namespace core::chip {
namespace {

struct FlipFlop {
  int clock, set, reset, j, k, q, notQ; // k is 0 for a D flip-flop, set or reset if there is none
};
constexpr FlipFlop k7474Pins[] = {{3, 4, 1, 2, 0, 5, 6}, {11, 10, 13, 12, 0, 9, 8}};
constexpr FlipFlop k7476Pins[] = {{1, 2, 3, 4, 16, 15, 14}, {6, 7, 8, 9, 12, 11, 10}};
constexpr FlipFlop k74112Pins[] = {{1, 4, 15, 3, 2, 5, 6}, {13, 10, 14, 11, 12, 9, 7}};
constexpr FlipFlop k7473Pins[] = {{1, 0, 2, 14, 3, 12, 13}, {5, 0, 6, 7, 10, 9, 8}};
constexpr FlipFlop k74107Pins[] = {{12, 0, 13, 1, 4, 3, 2}, {9, 0, 10, 8, 11, 5, 6}};
constexpr FlipFlop k74109Pins[] = {{4, 5, 1, 2, 3, 6, 7}, {12, 11, 15, 14, 13, 10, 9}};
constexpr FlipFlop k74113Pins[] = {{1, 4, 0, 3, 2, 5, 6}, {13, 10, 0, 11, 12, 9, 8}};
constexpr FlipFlop k4013Pins[] = {{3, 6, 4, 5, 0, 1, 2}, {11, 8, 10, 9, 0, 13, 12}};
constexpr FlipFlop k4027Pins[] = {{13, 9, 12, 10, 11, 15, 14}, {3, 7, 4, 6, 5, 1, 2}};

template <const auto &FlipFlops, bool FallingEdge, bool ActiveLow, bool InvertedK = false> void flipFlops(const Pins &p) {
  std::size_t word = 0;
  const auto force = [&p](int pin) { return pin == 0 ? Logic::Zero : ActiveLow ? p.active(pin) : p.control(pin, Logic::Zero); };
  for (const FlipFlop &f : FlipFlops) {
    const auto state = p.c.state().subspan(word, 2);
    word += 2;
    const Logic clock = FallingEdge ? invert(p.in(f.clock)) : p.in(f.clock);
    const Logic set = force(f.set), reset = force(f.reset);
    const Logic q = clocked(risingEdge(state[1], clock), clock, Bits<1>{load(state[0])}, [&](const Bits<1> &now) {
      if (f.k == 0) return Bits<1>{p.in(f.j)};
      return Bits<1>{nextJk(now[0], p.in(f.j), InvertedK ? invert(p.in(f.k)) : p.in(f.k))};
    })[0];
    // Set and reset together make both outputs 1. What is left when they end
    // is not known, so the stored value becomes X.
    state[0] = store(forced(q, set, reset));
    p.out(f.q, choose(set, Logic::One, forced(q, Logic::Zero, reset)));
    p.out(f.notQ, choose(reset, Logic::One, forced(invert(q), Logic::Zero, set)));
  }
}

// D flip-flops with one clock.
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
  p.out(kOctalQ, threeState(p.enabled(1), q));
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
  p.out<8>({15, 1, 2, 3, 4, 5, 6, 7}, threeState(p.enabled(13), stored));
}


// 74377 and 74378: registers that keep their value while /E is 1.
template <std::size_t N, const std::array<int, N> &D, const std::array<int, N> &Q, int Clock> void enabledRegister(const Pins &p) {
  const Bits<N> q = clockedState<N>(p, p.in(Clock), [&](const Bits<N> &now) { return choose(p.enabled(1), p.bits(D), now); });
  storeBits(p.c, q);
  p.out(Q, q);
}
constexpr std::array<int, 6> kHexD{3, 4, 6, 11, 13, 14}, kHexQ{2, 5, 7, 10, 12, 15};

void busRegister4(const Pins &p) { // 74173 and 4076
  const Logic load = both(p.enabled(9), p.enabled(10));
  const Bits<4> next = p.bits<4>({14, 13, 12, 11});
  const Bits<4> q = cleared(clockedState<4>(p, p.in(7), [&](const Bits<4> &now) { return choose(load, next, now); }), p.control(15, Logic::Zero));
  storeBits(p.c, q);
  p.out<4>({3, 4, 5, 6}, threeState(both(p.enabled(1), p.enabled(2)), q));
}

void selectAndStore(const Pins &p) { // 74298, falling edge
  const Bits<4> q = clockedState<4>(p, invert(p.in(11)), [&](const Bits<4> &) { return choose(p.in(10), p.bits<4>({2, 1, 5, 6}), p.bits<4>({3, 4, 9, 7})); });
  storeBits(p.c, q);
  p.out<4>({15, 14, 13, 12}, q);
}

// --- Latches ---

struct LatchPins {
  int d, enable, q, notQ;
};
constexpr LatchPins k7475Pins[] = {{2, 13, 16, 1}, {3, 13, 15, 14}, {6, 4, 10, 11}, {7, 4, 9, 8}};
constexpr LatchPins k74375Pins[] = {{1, 4, 3, 2}, {7, 4, 5, 6}, {9, 12, 11, 10}, {15, 12, 13, 14}};
template <const auto &Latches> void latches(const Pins &p) {
  std::size_t word = 0;
  for (const LatchPins &latch : Latches) {
    std::uint64_t &state = p.c.state()[word++];
    const Logic q = choose(p.in(latch.enable), p.in(latch.d), load(state));
    state = store(q);
    p.out(latch.q, q);
    p.out(latch.notQ, invert(q));
  }
}

void polarityLatch(const Pins &p) { // 4042: open while the clock equals POL
  const Bits<4> q = choose(invert(differ(p.in(5), p.in(6))), p.bits<4>({4, 7, 13, 14}), loadBits<4>(p.c));
  storeBits(p.c, q);
  p.out<4>({2, 10, 11, 1}, q);
  p.out<4>({3, 9, 12, 15}, inverted(q));
}

// 4043 has active-high inputs and set wins; 4044 has active-low ones and reset wins.
template <bool ActiveLow> void setResetLatches(const Pins &p) {
  static constexpr int kNor[4][3] = {{4, 3, 2}, {6, 7, 9}, {12, 11, 10}, {14, 15, 1}};
  static constexpr int kNand[4][3] = {{3, 4, 13}, {7, 6, 9}, {11, 12, 10}, {15, 14, 1}};
  std::size_t word = 0;
  for (const auto &[setPin, resetPin, y] : ActiveLow ? kNand : kNor) {
    std::uint64_t &state = p.c.state()[word++];
    const Logic set = ActiveLow ? p.active(setPin) : p.control(setPin, Logic::Zero);
    const Logic reset = ActiveLow ? p.active(resetPin) : p.control(resetPin, Logic::Zero);
    const Logic before = load(state);
    state = store(forced(before, set, reset)); // after both together nobody knows
    const Logic q = ActiveLow ? choose(reset, Logic::Zero, choose(set, Logic::One, before)) : choose(set, Logic::One, choose(reset, Logic::Zero, before));
    p.out(y, threeState(p.control(5, Logic::One), q));
  }
}

void dualLatch4(const Pins &p) { // 4508
  for (const int first : {0, 12}) {
    const auto state = p.c.state().subspan(first == 0 ? 0 : 4, 4);
    const Logic reset = p.control(first + 1, Logic::Zero), strobe = p.in(first + 2), enable = p.enabled(first + 3);
    for (int i = 0; i < 4; ++i) {
      std::uint64_t &word = state[static_cast<std::size_t>(i)];
      const Logic q = forced(choose(strobe, p.in(first + 4 + 2 * i), load(word)), Logic::Zero, reset);
      word = store(q);
      p.out(first + 5 + 2 * i, threeState(enable, q));
    }
  }
}

// One of the bits follows the data while /E is 0; clear sets the others to 0.
template <std::size_t Select, std::size_t N>
void addressable(const Pins &p, std::size_t firstWord, const std::array<int, Select> &address, int data, int enablePin, const std::array<int, N> &outputs) {
  const Logic enable = p.enabled(enablePin), clear = p.active(15);
  const Bits<Select> bits = p.bits(address);
  for (std::size_t i = 0; i < N; ++i) {
    Merged chosen;
    eachNumber(bits, [&](unsigned n) { chosen.add(fromBool(n == i)); });
    std::uint64_t &word = p.c.state()[firstWord + i];
    const Logic kept = choose(clear, Logic::Zero, load(word));
    const Logic q = choose(both(enable, chosen.value()), p.in(data), kept);
    word = store(q);
    p.out(outputs[i], q);
  }
}
void addressable8(const Pins &p) { addressable<3, 8>(p, 0, {1, 2, 3}, 13, 14, {4, 5, 6, 7, 9, 10, 11, 12}); } // 74259
void addressable4(const Pins &p) {                                                                             // 74256
  addressable<2, 4>(p, 0, {1, 2}, 3, 14, {4, 5, 6, 7});
  addressable<2, 4>(p, 4, {1, 2}, 13, 14, {9, 10, 11, 12});
}

// --- More shift registers ---

void parallelIn8(const Pins &p) { // 74166: load and shift both need the clock
  const Logic clock = oneOf(p.in(7), p.control(6, Logic::Zero)), load = p.active(15);
  const Bits<8> data = p.bits<8>({2, 3, 4, 5, 10, 11, 12, 14});
  const Bits<8> q = cleared(clockedState<8>(p, clock, [&](const Bits<8> &now) { return choose(load, data, shifted(now, p.in(1))); }), p.active(9));
  storeBits(p.c, q);
  p.out(13, q[7]);
}

void jkShift(const Pins &p) { // 74195
  const Bits<4> q = cleared(clockedState<4>(p, p.in(10), [&](const Bits<4> &now) {
    return choose(p.active(9), p.bits<4>({4, 5, 6, 7}), shifted(now, nextJk(now[0], p.in(2), invert(p.in(3)))));
  }), p.active(1));
  storeBits(p.c, q);
  p.out<4>({15, 14, 13, 12}, q);
  p.out(11, invert(q[3]));
}
void jkShiftCmos(const Pins &p) { // 4035
  const Bits<4> q = cleared(clockedState<4>(p, p.in(6), [&](const Bits<4> &now) {
    return choose(p.control(7, Logic::Zero), p.bits<4>({9, 10, 11, 12}), shifted(now, nextJk(now[0], p.in(4), invert(p.in(3)))));
  }), p.control(5, Logic::Zero));
  storeBits(p.c, q);
  p.out<4>({1, 15, 14, 13}, choose(p.control(2, Logic::One), q, inverted(q)));
}

void twoClockShift(const Pins &p) { // 7495: the mode chooses the clock; falling edge
  const Logic mode = p.in(6);
  const Bits<4> q = clockedState<4>(p, invert(choose(mode, p.in(8), p.in(9))), [&](const Bits<4> &now) {
    return choose(mode, p.bits<4>({2, 3, 4, 5}), shifted(now, p.in(1)));
  });
  storeBits(p.c, q);
  p.out<4>({13, 12, 11, 10}, q);
}

void fiveBitShift(const Pins &p) { // 7496: preset can only set bits
  Bits<5> q = clockedState<5>(p, p.in(1), [&](const Bits<5> &now) { return shifted(now, p.in(9)); });
  const Bits<5> preset = p.bits<5>({2, 3, 4, 6, 7});
  for (std::size_t i = 0; i < 5; ++i) q[i] = forced(q[i], both(p.control(8, Logic::Zero), preset[i]), p.active(16));
  storeBits(p.c, q);
  p.out<5>({15, 14, 13, 11, 10}, q);
}

constexpr std::array<int, 8> k4014Data{7, 6, 5, 4, 13, 14, 15, 1};
template <bool WithClock> void parallelInCmos(const Pins &p) { // 4014 loads with the clock, 4021 without
  const Logic load = p.control(9, Logic::Zero);
  Bits<8> q = clockedState<8>(p, p.in(10), [&](const Bits<8> &now) {
    const Bits<8> next = shifted(now, p.in(11));
    return WithClock ? choose(load, p.bits(k4014Data), next) : next;
  });
  if (!WithClock) q = choose(load, p.bits(k4014Data), q);
  storeBits(p.c, q);
  p.out<3>({2, 12, 3}, Bits<3>{q[5], q[6], q[7]});
}

void dualShift(const Pins &p) { // 4015
  struct Half {
    int clock, data, reset;
    std::array<int, 4> q;
  };
  static constexpr Half kHalves[] = {{9, 7, 6, {5, 4, 3, 10}}, {1, 15, 14, {13, 12, 11, 2}}};
  std::size_t word = 0;
  for (const Half &half : kHalves) {
    const auto state = p.c.state().subspan(word, 5);
    word += 5;
    Bits<4> q{load(state[0]), load(state[1]), load(state[2]), load(state[3])};
    const Logic clock = p.in(half.clock);
    q = clocked(risingEdge(state[4], clock), clock, q, [&](const Bits<4> &now) { return shifted(now, p.in(half.data)); });
    q = cleared(q, p.control(half.reset, Logic::Zero));
    for (std::size_t i = 0; i < 4; ++i) state[i] = store(q[i]);
    p.out(half.q, q);
  }
}

void longShift(const Pins &p) { // 4031; word 65 holds the half stage
  const Logic clock = p.in(2), next = choose(p.control(10, Logic::Zero), p.in(1), p.in(15));
  const Bits<64> q = clockedState<64>(p, clock, [&](const Bits<64> &now) { return shifted(now, next); });
  storeBits(p.c, q);
  std::uint64_t &half = p.c.state()[65];
  half = store(choose(clock, load(half), q[63]));
  p.out(6, q[63]);
  p.out(7, invert(q[63]));
  p.out(5, load(half));
  p.out(9, clock);
}

void shiftAndLatch(const Pins &p) { // 4094: 8 bits, their clock, 8 latches, the half stage
  const Logic clock = p.in(3), strobe = p.control(1, Logic::One);
  const auto state = p.c.state();
  const Bits<8> q = clockedState<8>(p, clock, [&](const Bits<8> &now) { return shifted(now, p.in(2)); });
  storeBits(p.c, q);
  Bits<8> latch;
  for (std::size_t i = 0; i < 8; ++i) {
    latch[i] = choose(strobe, q[i], load(state[9 + i]));
    state[9 + i] = store(latch[i]);
  }
  state[17] = store(choose(clock, load(state[17]), q[7]));
  p.out(9, q[7]);
  p.out(10, load(state[17]));
  p.out<8>({4, 5, 6, 7, 14, 13, 12, 11}, threeState(p.control(15, Logic::One), latch));
}

void tappedShift(const Pins &p) { // 4517: while WE is 1 the taps are inputs
  struct Half {
    int clock, data, writeEnable;
    std::array<int, 4> taps; // after 16, 32, 48 and 64 stages
  };
  static constexpr Half kHalves[] = {{4, 7, 3, {1, 6, 2, 5}}, {12, 9, 13, {15, 10, 14, 11}}};
  std::size_t word = 0;
  for (const Half &half : kHalves) {
    const auto state = p.c.state().subspan(word, 65);
    word += 65;
    Bits<64> q;
    for (std::size_t i = 0; i < 64; ++i) q[i] = load(state[i]);
    const Logic clock = p.in(half.clock), write = p.control(half.writeEnable, Logic::Zero);
    q = clocked(risingEdge(state[64], clock), clock, q, [&](const Bits<64> &now) {
      Bits<64> next = shifted(now, p.in(half.data));
      for (std::size_t tap = 0; tap < 3; ++tap) next[16 * (tap + 1)] = choose(write, p.in(half.taps[tap]), next[16 * (tap + 1)]);
      return next;
    });
    for (std::size_t i = 0; i < 64; ++i) state[i] = store(q[i]);
    for (std::size_t tap = 0; tap < 4; ++tap) p.out(half.taps[tap], threeState(invert(write), q[16 * tap + 15]));
  }
}

// --- Packages ---

constexpr auto k7474 = package({"/1CLR", "1D", "1CLK", "/1PRE", ">1Q", ">/1Q", "GND", ">/2Q", ">2Q", "/2PRE", "2CLK", "2D", "/2CLR", "VCC"});
constexpr auto k7476 = package({"1CLK", "/1PRE", "/1CLR", "1J", "VCC", "2CLK", "/2PRE", "/2CLR", "2J", ">/2Q", ">2Q", "2K", "GND", ">/1Q", ">1Q", "1K"});
constexpr auto k74112 = package({"1CLK", "1K", "1J", "/1PRE", ">1Q", ">/1Q", ">/2Q", "GND", ">2Q", "/2PRE", "2J", "2K", "2CLK", "/2CLR", "/1CLR", "VCC"});
constexpr auto k74174 = package({"/CLR", ">1Q", "1D", "2D", ">2Q", "3D", ">3Q", "GND", "CLK", ">4Q", "4D", ">5Q", "5D", "6D", ">6Q", "VCC"});
constexpr auto k74175 = package({"/CLR", ">1Q", ">/1Q", "1D", "2D", ">/2Q", ">2Q", "GND", "CLK", ">3Q", ">/3Q", "3D", "4D", ">/4Q", ">4Q", "VCC"});
constexpr auto k74273 = package({"/CLR", ">1Q", "1D", "2D", ">2Q", ">3Q", "3D", "4D", ">4Q", "GND", "CLK", ">5Q", "5D", "6D", ">6Q", ">7Q", "7D", "8D", ">8Q", "VCC"});
constexpr auto k74373 = package({"/OC", "~1Q", "1D", "2D", "~2Q", "~3Q", "3D", "4D", "~4Q", "GND", "C", "~5Q", "5D", "6D", "~6Q", "~7Q", "7D", "8D", "~8Q", "VCC"});
constexpr auto k74374 = package({"/OC", "~1Q", "1D", "2D", "~2Q", "~3Q", "3D", "4D", "~4Q", "GND", "CLK", "~5Q", "5D", "6D", "~6Q", "~7Q", "7D", "8D", "~8Q", "VCC"});
constexpr auto k74164 = package({"A", "B", ">QA", ">QB", ">QC", ">QD", "GND", "CLK", "/CLR", ">QE", ">QF", ">QG", ">QH", "VCC"});
constexpr auto k74165 = package({"SH/LD", "CLK", "E", "F", "G", "H", ">/QH", "GND", ">QH", "SER", "A", "B", "C", "D", "INH", "VCC"});
constexpr auto k74194 = package({"/CLR", "SR", "A", "B", "C", "D", "SL", "GND", "S0", "S1", "CLK", ">QD", ">QC", ">QB", ">QA", "VCC"});
constexpr auto k74595 = package({"~QB", "~QC", "~QD", "~QE", "~QF", "~QG", "~QH", "GND", ">QH'", "/SRCLR", "SRCLK", "RCLK", "/OE", "SER", "~QA", "VCC"});
constexpr auto k4013 = package({">1Q", ">/1Q", "1CLK", "1RST", "1D", "1SET", "VSS", "2SET", "2D", "2RST", "2CLK", ">/2Q", ">2Q", "VDD"});
constexpr auto k4027 = package({">2Q", ">/2Q", "2CLK", "2RST", "2K", "2J", "2SET", "VSS", "1SET", "1J", "1K", "1RST", "1CLK", ">/1Q", ">1Q", "VDD"});
constexpr auto k7473 = package({"1CLK", "/1CLR", "1K", "VCC", "2CLK", "/2CLR", "2J", ">/2Q", ">2Q", "2K", "GND", ">1Q", ">/1Q", "1J"});
constexpr auto k7475 = package({">/1Q", "1D", "2D", "3C4C", "VCC", "3D", "4D", ">/4Q", ">4Q", ">3Q", ">/3Q", "GND", "1C2C", ">/2Q", ">2Q", ">1Q"});
constexpr auto k7495 = package({"SER", "A", "B", "C", "D", "MODE", "GND", "CLK2", "CLK1", ">QD", ">QC", ">QB", ">QA", "VCC"});
constexpr auto k7496 = package({"CLK", "A", "B", "C", "VCC", "D", "E", "PE", "SER", ">QE", ">QD", "GND", ">QC", ">QB", ">QA", "/CLR"});
constexpr auto k74107 = package({"1J", ">/1Q", ">1Q", "1K", ">2Q", ">/2Q", "GND", "2J", "2CLK", "/2CLR", "2K", "1CLK", "/1CLR", "VCC"});
constexpr auto k74109 = package({"/1CLR", "1J", "/1K", "1CLK", "/1PRE", ">1Q", ">/1Q", "GND", ">/2Q", ">2Q", "/2PRE", "2CLK", "/2K", "2J", "/2CLR", "VCC"});
constexpr auto k74113 = package({"1CLK", "1K", "1J", "/1PRE", ">1Q", ">/1Q", "GND", ">/2Q", ">2Q", "/2PRE", "2J", "2K", "2CLK", "VCC"});
constexpr auto k74166 = package({"SER", "A", "B", "C", "D", "INH", "CLK", "GND", "/CLR", "E", "F", "G", ">QH", "H", "SH/LD", "VCC"});
constexpr auto k74173 = package({"/M", "/N", "~1Q", "~2Q", "~3Q", "~4Q", "CLK", "GND", "/G1", "/G2", "4D", "3D", "2D", "1D", "CLR", "VCC"});
constexpr auto k74195 = package({"/CLR", "J", "/K", "A", "B", "C", "D", "GND", "SH/LD", "CLK", ">/QD", ">QD", ">QC", ">QB", ">QA", "VCC"});
constexpr auto k74256 = package({"A0", "A1", "DA", ">QA0", ">QA1", ">QA2", ">QA3", "GND", ">QB0", ">QB1", ">QB2", ">QB3", "DB", "/E", "/CLR", "VCC"});
constexpr auto k74259 = package({"A0", "A1", "A2", ">Q0", ">Q1", ">Q2", ">Q3", "GND", ">Q4", ">Q5", ">Q6", ">Q7", "D", "/E", "/CLR", "VCC"});
constexpr auto k74298 = package({"B2", "A2", "A1", "B1", "C2", "D2", "D1", "GND", "C1", "WS", "CLK", ">QD", ">QC", ">QB", ">QA", "VCC"});
constexpr auto k74375 = package({"1D", ">/1Q", ">1Q", "1C2C", ">2Q", ">/2Q", "2D", "GND", "3D", ">/3Q", ">3Q", "3C4C", ">4Q", ">/4Q", "4D", "VCC"});
constexpr auto k74377 = package({"/E", ">1Q", "1D", "2D", ">2Q", ">3Q", "3D", "4D", ">4Q", "GND", "CLK", ">5Q", "5D", "6D", ">6Q", ">7Q", "7D", "8D", ">8Q", "VCC"});
constexpr auto k74378 = package({"/E", ">1Q", "1D", "2D", ">2Q", "3D", ">3Q", "GND", "CLK", ">4Q", "4D", ">5Q", "5D", "6D", ">6Q", "VCC"});
constexpr auto k4014 = package({"P8", ">Q6", ">Q8", "P4", "P3", "P2", "P1", "VSS", "P/S", "CLK", "SER", ">Q7", "P5", "P6", "P7", "VDD"});
constexpr auto k4015 = package({"BCLK", ">BQ4", ">AQ3", ">AQ2", ">AQ1", "ARST", "AD", "VSS", "ACLK", ">AQ4", ">BQ3", ">BQ2", ">BQ1", "BRST", "BD", "VDD"});
constexpr auto k4031 = package({"D2", "CLK", "NC", "NC", ">Q'", ">Q", ">/Q", "VSS", ">CLD", "MODE", "NC", "NC", "NC", "NC", "D1", "VDD"});
constexpr auto k4035 = package({">Q1", "T/C", "/K", "J", "RST", "CLK", "P/S", "VSS", "P1", "P2", "P3", "P4", ">Q4", ">Q3", ">Q2", "VDD"});
constexpr auto k4042 = package({">4Q", ">1Q", ">/1Q", "1D", "CLK", "POL", "2D", "VSS", ">/2Q", ">2Q", ">3Q", ">/3Q", "3D", "4D", ">/4Q", "VDD"});
constexpr auto k4043 = package({"~4Q", "~1Q", "1R", "1S", "EN", "2S", "2R", "VSS", "~2Q", "~3Q", "3R", "3S", "NC", "4S", "4R", "VDD"});
constexpr auto k4044 = package({"~4Q", "NC", "/1S", "/1R", "EN", "/2R", "/2S", "VSS", "~2Q", "~3Q", "/3S", "/3R", "~1Q", "/4R", "/4S", "VDD"});
constexpr auto k4094 = package({"STR", "D", "CLK", "~Q1", "~Q2", "~Q3", "~Q4", "VSS", ">QS", ">QS'", "~Q8", "~Q7", "~Q6", "~Q5", "OE", "VDD"});
constexpr auto k4508 = package({"ARST", "ASTR", "/AOE", "AD0", "~AQ0", "AD1", "~AQ1", "AD2", "~AQ2", "AD3", "~AQ3", "VSS", "BRST", "BSTR", "/BOE", "BD0", "~BQ0", "BD1", "~BQ1", "BD2", "~BQ2", "BD3", "~BQ3", "VDD"});
constexpr auto k4517 = package({"<AQ16", "<AQ48", "AWE", "ACLK", "~AQ64", "<AQ32", "AD", "VSS", "BD", "<BQ32", "~BQ64", "BCLK", "BWE", "<BQ48", "<BQ16", "VDD"});
constexpr auto k4076 = package({"/M", "/N", "~1Q", "~2Q", "~3Q", "~4Q", "CLK", "VSS", "/G1", "/G2", "4D", "3D", "2D", "1D", "CLR", "VDD"});

constexpr Definition kChips[] = {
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
    define<k4013, flipFlops<k4013Pins, false, false>>("4013", 4),
    define<k4027, flipFlops<k4027Pins, false, false>>("4027", 4),
    define<k7473, flipFlops<k7473Pins, true, true>>("7473", 4),
    define<k74107, flipFlops<k74107Pins, true, true>>("74107", 4),
    define<k74109, flipFlops<k74109Pins, false, true, true>>("74109", 4),
    define<k74113, flipFlops<k74113Pins, true, true>>("74113", 4),
    define<k74173, busRegister4>("74173", 5),
    define<k74298, selectAndStore>("74298", 5),
    define<k74377, enabledRegister<8, kOctalD, kOctalQ, 11>>("74377", 9),
    define<k74378, enabledRegister<6, kHexD, kHexQ, 9>>("74378", 7),
    define<k7475, latches<k7475Pins>>("7475", 4),
    define<k74375, latches<k74375Pins>>("74375", 4),
    define<k74256, addressable4>("74256", 8),
    define<k74259, addressable8>("74259", 8),
    define<k7495, twoClockShift>("7495", 5),
    define<k7496, fiveBitShift>("7496", 6),
    define<k74166, parallelIn8>("74166", 9),
    define<k74195, jkShift>("74195", 5),
    define<k4014, parallelInCmos<true>>("4014", 9),
    define<k4015, dualShift>("4015", 10),
    define<k4014, parallelInCmos<false>>("4021", 9),
    define<k4031, longShift>("4031", 66),
    define<k4035, jkShiftCmos>("4035", 5),
    define<k4042, polarityLatch>("4042", 4),
    define<k4043, setResetLatches<false>>("4043", 4),
    define<k4044, setResetLatches<true>>("4044", 4),
    define<k4076, busRegister4>("4076", 5),
    define<k4094, shiftAndLatch>("4094", 18),
    define<k4508, dualLatch4>("4508", 8),
    define<k4517, tappedShift>("4517", 130),
};

} // namespace

std::span<const Definition> memoryChips() { return kChips; }

} // namespace core::chip
