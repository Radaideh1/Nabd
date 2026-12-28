// SPDX-License-Identifier: GPL-3.0-or-later
// Adders, comparators and the like.
#include "package.h"

namespace core::chip {
namespace {

struct AdderPins {
  std::array<int, 4> a, b, sum;
  int carryIn, carryOut;
};
constexpr AdderPins k7483Pins{{10, 8, 3, 1}, {11, 7, 4, 16}, {9, 6, 2, 15}, 13, 14};
constexpr AdderPins k4008Pins{{7, 5, 3, 1}, {6, 4, 2, 15}, {10, 11, 12, 13}, 9, 14};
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

struct Comparison {
  Logic less, equal, greater;
};
// `start` holds if all bits are equal. The highest bit comes last.
Comparison compare(const Pins &p, Comparison start, const int (&bits)[4][2]) {
  for (const auto &[pinA, pinB] : bits) {
    const Logic a = p.in(pinA), b = p.in(pinB);
    start.greater = choose(a, choose(b, start.greater, Logic::One), choose(b, Logic::Zero, start.greater));
    start.less = choose(a, choose(b, start.less, Logic::Zero), choose(b, Logic::One, start.less));
    start.equal = choose(a, choose(b, start.equal, Logic::Zero), choose(b, Logic::Zero, start.equal));
  }
  return start;
}

void comparator(const Pins &p) { // 7485
  // If the numbers are equal, the inputs from the lower digits decide.
  const Logic lessIn = p.control(2, Logic::Zero), equalIn = p.control(3, Logic::One), greaterIn = p.control(4, Logic::Zero);
  static constexpr int kBits[4][2] = {{10, 9}, {12, 11}, {13, 14}, {15, 1}};
  const Comparison result = compare(p, {both(invert(equalIn), invert(greaterIn)), equalIn, both(invert(equalIn), invert(lessIn))}, kBits);
  p.out(5, result.greater);
  p.out(6, result.equal);
  p.out(7, result.less);
}
void comparatorCmos(const Pins &p) { // 4585: A>B needs a 1 at its cascade input
  static constexpr int kBits[4][2] = {{10, 11}, {7, 9}, {2, 1}, {15, 14}};
  const Comparison result = compare(p, {p.control(5, Logic::Zero), p.control(6, Logic::One), Logic::Zero}, kBits);
  p.out(12, result.less);
  p.out(3, result.equal);
  p.out(13, both(p.control(4, Logic::One), invert(oneOf(result.less, result.equal))));
}

void alu(const Pins &p) { // 74181, as drawn in the data sheet
  static constexpr int kA[4] = {2, 23, 21, 19}, kB[4] = {1, 22, 20, 18}, kF[4] = {9, 10, 11, 13};
  const Logic s0 = p.in(6), s1 = p.in(5), s2 = p.in(4), s3 = p.in(3), arithmetic = invert(p.in(8)), carryIn = p.in(7);
  Logic carry = carryIn, generate = Logic::Zero, propagate = Logic::One, all = Logic::One;
  for (std::size_t i = 0; i < 4; ++i) {
    const Logic a = p.in(kA[i]), b = p.in(kB[i]);
    const Logic g = invert(oneOf(a, oneOf(both(b, s0), both(invert(b), s1))));
    const Logic t = invert(oneOf(both(a, both(invert(b), s2)), both(a, both(b, s3))));
    const Logic f = differ(differ(g, t), invert(both(arithmetic, carry)));
    p.out(kF[i], f);
    all = both(all, f);
    carry = oneOf(g, both(t, carry));
    generate = oneOf(g, both(t, generate));
    propagate = both(propagate, t);
  }
  p.out(14, openCollector(all));
  p.out(16, carry);
  p.out(17, invert(generate));
  p.out(15, invert(propagate));
}

void lookAhead(const Pins &p) { // 74182
  static constexpr int kG[4] = {3, 1, 14, 5}, kP[4] = {4, 2, 15, 6}, kCarry[3] = {12, 11, 9};
  Logic carry = p.in(13), generate = Logic::Zero, propagate = Logic::One;
  for (std::size_t i = 0; i < 4; ++i) {
    const Logic g = invert(p.in(kG[i])), t = invert(p.in(kP[i]));
    carry = oneOf(g, both(t, carry));
    generate = oneOf(g, both(t, generate));
    propagate = both(propagate, t);
    if (i < 3) p.out(kCarry[i], carry);
  }
  p.out(10, invert(generate));
  p.out(7, invert(propagate));
}

void parity(const Pins &p) { // 74280
  Logic odd = Logic::Zero;
  for (const int a : {8, 9, 10, 11, 12, 13, 1, 2, 4}) odd = differ(odd, p.in(a));
  p.out(5, invert(odd));
  p.out(6, odd);
}

// --- Packages ---

constexpr auto k7483 = package({"A4", ">S3", "A3", "B3", "VCC", ">S2", "B2", "A2", ">S1", "A1", "B1", "GND", "C0", ">C4", ">S4", "B4"});
constexpr auto k74283 = package({">S2", "B2", "A2", ">S1", "A1", "B1", "C0", "GND", ">C4", ">S4", "B4", "A4", ">S3", "A3", "B3", "VCC"});
constexpr auto k7485 = package({"B3", "A<Bin", "A=Bin", "A>Bin", ">A>Bout", ">A=Bout", ">A<Bout", "GND", "B0", "A0", "B1", "A1", "A2", "B2", "A3", "VCC"});
constexpr auto k74181 = package({"B0", "A0", "S3", "S2", "S1", "S0", "CN", "M", ">F0", ">F1", ">F2", "GND", ">F3", "~A=B", ">/P", ">CN+4", ">/G", "B3", "A3", "B2", "A2", "B1", "A1", "VCC"});
constexpr auto k74182 = package({"/G1", "/P1", "/G0", "/P0", "/G3", "/P3", ">/P", "GND", ">CN+Z", ">/G", ">CN+Y", ">CN+X", "CN", "/G2", "/P2", "VCC"});
constexpr auto k74280 = package({"G", "H", "NC", "I", ">EVEN", ">ODD", "GND", "A", "B", "C", "D", "E", "F", "VCC"});
constexpr auto k4008 = package({"A4", "B3", "A3", "B2", "A2", "B1", "A1", "VSS", "CI", ">S1", ">S2", ">S3", ">S4", ">CO", "B4", "VDD"});
constexpr auto k4585 = package({"B2", "A2", ">A=Bout", "A>Bin", "A<Bin", "A=Bin", "A1", "VSS", "B1", "A0", "B0", ">A<Bout", ">A>Bout", "B3", "A3", "VDD"});

constexpr Definition kChips[] = {
    define<k7483, adder<k7483Pins>>("7483"),
    define<k74283, adder<k74283Pins>>("74283"),
    define<k7485, comparator>("7485"),
    define<k74181, alu>("74181"),
    define<k74182, lookAhead>("74182"),
    define<k74280, parity>("74280"),
    define<k4008, adder<k4008Pins>>("4008"),
    define<k4585, comparatorCmos>("4585"),
};

} // namespace

std::span<const Definition> arithmeticChips() { return kChips; }

} // namespace core::chip
