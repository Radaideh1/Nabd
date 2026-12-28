// SPDX-License-Identifier: GPL-3.0-or-later
// Gates, inverters and buffers.
#include "package.h"

namespace core::chip {
namespace {

struct GatePins {
  int y;
  std::array<int, 13> in; // 0: not used
};
constexpr GatePins kQuad[] = {{3, {1, 2}}, {6, {4, 5}}, {8, {9, 10}}, {11, {12, 13}}};
constexpr GatePins kQuadNor[] = {{1, {2, 3}}, {4, {5, 6}}, {10, {8, 9}}, {13, {11, 12}}};
constexpr GatePins kQuadCmos[] = {{3, {1, 2}}, {4, {5, 6}}, {10, {8, 9}}, {11, {12, 13}}};
constexpr GatePins kTriple[] = {{12, {1, 2, 13}}, {6, {3, 4, 5}}, {8, {9, 10, 11}}};
constexpr GatePins kDual[] = {{6, {1, 2, 4, 5}}, {8, {9, 10, 12, 13}}};
constexpr GatePins kTripleCmos[] = {{9, {1, 2, 8}}, {6, {3, 4, 5}}, {10, {11, 12, 13}}};
constexpr GatePins kTwoTriple[] = {{6, {3, 4, 5}}, {10, {11, 12, 13}}};
constexpr GatePins kDualCmos[] = {{1, {2, 3, 4, 5}}, {13, {9, 10, 11, 12}}};
constexpr GatePins kEightCmos[] = {{13, {2, 3, 4, 5, 9, 10, 11, 12}}};
constexpr GatePins kThirteen[] = {{9, {1, 2, 3, 4, 5, 6, 7, 10, 11, 12, 13, 14, 15}}};
constexpr GatePins kHexCmos[] = {{2, {3}}, {4, {5}}, {6, {7}}, {10, {9}}, {12, {11}}, {15, {14}}};
constexpr GatePins kSingle[] = {{8, {1, 2, 3, 4, 5, 6, 11, 12}}};
constexpr GatePins kHex[] = {{2, {1}}, {4, {3}}, {6, {5}}, {8, {9}}, {10, {11}}, {12, {13}}};

template <const auto &Gates, Logic (*Join)(Logic, Logic), bool Inverted, bool OpenCollector = false> void gates(const Pins &p) {
  for (const GatePins &gate : Gates) {
    Logic y = p.in(gate.in[0]);
    for (std::size_t i = 1; i < gate.in.size() && gate.in[i] != 0; ++i) y = Join(y, p.in(gate.in[i]));
    if (Inverted) y = invert(y);
    p.out(gate.y, OpenCollector ? openCollector(y) : y);
  }
}

template <bool ActiveLow> void quadBuffer(const Pins &p) { // 74125 and 74126
  static constexpr int kGates[4][3] = {{1, 2, 3}, {4, 5, 6}, {10, 9, 8}, {13, 12, 11}};
  for (const auto &[enable, a, y] : kGates) p.out(y, threeState(ActiveLow ? p.enabled(enable) : p.control(enable, Logic::One), p.in(a)));
}

// 74240, 74241 and 74244. The second enable input of the 74241 is active high.
template <bool Inverted, bool SecondHigh> void octalBuffer(const Pins &p) {
  const auto value = [&](int a) { return Inverted ? invert(p.in(a)) : p.in(a); };
  const Logic second = SecondHigh ? p.control(19, Logic::One) : p.enabled(19);
  for (const int a : {2, 4, 6, 8}) p.out(20 - a, threeState(p.enabled(1), value(a)));
  for (const int a : {11, 13, 15, 17}) p.out(20 - a, threeState(second, value(a)));
}

// Drives one side of a bus from the other one.
template <std::size_t N>
void transceiver(const Pins &p, const std::array<int, N> &a, const std::array<int, N> &b, Logic toB, Logic toA, bool inverted) {
  for (std::size_t i = 0; i < N; ++i) {
    const Logic fromA = p.in(a[i]), fromB = p.in(b[i]);
    p.out(b[i], threeState(toB, inverted ? invert(fromA) : fromA));
    p.out(a[i], threeState(toA, inverted ? invert(fromB) : fromB));
  }
}
template <bool Inverted> void quadTransceiver(const Pins &p) { // 74242 and 74243
  transceiver<4>(p, {3, 4, 5, 6}, {11, 10, 9, 8}, p.enabled(1), p.control(13, Logic::Zero), Inverted);
}
void octalTransceiver(const Pins &p) { // 74245
  const Logic enable = p.enabled(19), direction = p.in(1);
  transceiver<8>(p, {2, 3, 4, 5, 6, 7, 8, 9}, {18, 17, 16, 15, 14, 13, 12, 11}, both(enable, direction), both(enable, invert(direction)), false);
}

void strobedNor(const Pins &p) { // 7425
  static constexpr int kGates[2][6] = {{6, 3, 1, 2, 4, 5}, {8, 11, 9, 10, 12, 13}};
  for (const auto &[y, strobe, a, b, c, d] : kGates)
    p.out(y, invert(both(p.control(strobe, Logic::One), oneOf(oneOf(p.in(a), p.in(b)), oneOf(p.in(c), p.in(d))))));
}
void norAndInverter(const Pins &p) { // 4000
  gates<kTwoTriple, oneOf, true>(p);
  p.out(9, invert(p.in(8)));
}
// 4068 and 4078: one gate with both the plain and the inverted output.
template <Logic (*Join)(Logic, Logic)> void eightInputs(const Pins &p) {
  gates<kEightCmos, Join, true>(p);
  Logic y = p.in(2);
  for (const int a : {3, 4, 5, 9, 10, 11, 12}) y = Join(y, p.in(a));
  p.out(1, y);
}
void trueAndComplement(const Pins &p) { // 4041
  static constexpr int kParts[4][3] = {{3, 1, 2}, {6, 4, 5}, {10, 8, 9}, {13, 11, 12}};
  for (const auto &[a, y, notY] : kParts) {
    p.out(y, p.in(a));
    p.out(notY, invert(p.in(a)));
  }
}
void levelShifter(const Pins &p) { // 4104; voltages are not simulated
  static constexpr int kParts[4][3] = {{4, 3, 2}, {5, 6, 7}, {11, 10, 9}, {12, 13, 14}};
  const Logic enable = p.control(15, Logic::One);
  for (const auto &[a, y, notY] : kParts) {
    p.out(y, threeState(enable, p.in(a)));
    p.out(notY, threeState(enable, invert(p.in(a))));
  }
}
void strobedInverter(const Pins &p) { // 4502
  static constexpr int kParts[6][2] = {{3, 5}, {6, 7}, {1, 2}, {10, 9}, {13, 11}, {15, 14}};
  const Logic enable = p.enabled(4), inhibit = p.control(12, Logic::Zero);
  for (const auto &[a, y] : kParts) p.out(y, threeState(enable, invert(oneOf(p.in(a), inhibit))));
}
void andOrInvert(const Pins &p) { // 4085
  p.out(3, invert(oneOf(p.control(10, Logic::Zero), oneOf(both(p.in(1), p.in(2)), both(p.in(12), p.in(13))))));
  p.out(4, invert(oneOf(p.control(11, Logic::Zero), oneOf(both(p.in(5), p.in(6)), both(p.in(8), p.in(9))))));
}
void wideAndOrInvert(const Pins &p) { // 4086
  Logic y = oneOf(p.control(10, Logic::Zero), invert(p.control(11, Logic::One)));
  static constexpr int kParts[4][2] = {{1, 2}, {12, 13}, {5, 6}, {8, 9}};
  for (const auto &[a, b] : kParts) y = oneOf(y, both(p.in(a), p.in(b)));
  p.out(3, invert(y));
}

// --- Packages ---

constexpr auto k7400 = package({"1A", "1B", ">1Y", "2A", "2B", ">2Y", "GND", ">3Y", "3A", "3B", ">4Y", "4A", "4B", "VCC"});
constexpr auto k7402 = package({">1Y", "1A", "1B", ">2Y", "2A", "2B", "GND", "3A", "3B", ">3Y", "4A", "4B", ">4Y", "VCC"});
constexpr auto k7404 = package({"1A", ">1Y", "2A", ">2Y", "3A", ">3Y", "GND", ">4Y", "4A", ">5Y", "5A", ">6Y", "6A", "VCC"});
constexpr auto k7410 = package({"1A", "1B", "2A", "2B", "2C", ">2Y", "GND", ">3Y", "3A", "3B", "3C", ">1Y", "1C", "VCC"});
constexpr auto k7420 = package({"1A", "1B", "NC", "1C", "1D", ">1Y", "GND", ">2Y", "2A", "2B", "NC", "2C", "2D", "VCC"});
constexpr auto k7430 = package({"A", "B", "C", "D", "E", "F", "GND", ">Y", "NC", "NC", "G", "H", "NC", "VCC"});
constexpr auto k74125 = package({"/1G", "1A", "~1Y", "/2G", "2A", "~2Y", "GND", "~3Y", "3A", "/3G", "~4Y", "4A", "/4G", "VCC"});
constexpr auto k74244 = package({"/1G", "1A1", "~2Y4", "1A2", "~2Y3", "1A3", "~2Y2", "1A4", "~2Y1", "GND", "2A1", "~1Y4", "2A2", "~1Y3", "2A3", "~1Y2", "2A4", "~1Y1", "/2G", "VCC"});
constexpr auto k4001 = package({"1A", "1B", ">1Y", ">2Y", "2A", "2B", "VSS", "3A", "3B", ">3Y", ">4Y", "4A", "4B", "VDD"});
constexpr auto k4069 = package({"1A", ">1Y", "2A", ">2Y", "3A", ">3Y", "VSS", ">4Y", "4A", ">5Y", "5A", ">6Y", "6A", "VDD"});
constexpr auto k7401 = openOutputs(k7402);
constexpr auto k7403 = openOutputs(k7400);
constexpr auto k7405 = openOutputs(k7404);
constexpr auto k7412 = openOutputs(k7410);
constexpr auto k7422 = openOutputs(k7420);
constexpr auto k7425 = package({"1A", "1B", "1G", "1C", "1D", ">1Y", "GND", ">2Y", "2A", "2B", "2G", "2C", "2D", "VCC"});
constexpr auto k74126 = package({"1G", "1A", "~1Y", "2G", "2A", "~2Y", "GND", "~3Y", "3A", "3G", "~4Y", "4A", "4G", "VCC"});
constexpr auto k74133 = package({"A", "B", "C", "D", "E", "F", "G", "GND", ">Y", "H", "I", "J", "K", "L", "M", "VCC"});
constexpr auto k74240 = package({"/1G", "1A1", "~/2Y4", "1A2", "~/2Y3", "1A3", "~/2Y2", "1A4", "~/2Y1", "GND", "2A1", "~/1Y4", "2A2", "~/1Y3", "2A3", "~/1Y2", "2A4", "~/1Y1", "/2G", "VCC"});
constexpr auto k74241 = package({"/1G", "1A1", "~2Y4", "1A2", "~2Y3", "1A3", "~2Y2", "1A4", "~2Y1", "GND", "2A1", "~1Y4", "2A2", "~1Y3", "2A3", "~1Y2", "2A4", "~1Y1", "2G", "VCC"});
constexpr auto k74243 = package({"/GAB", "NC", "<A1", "<A2", "<A3", "<A4", "GND", "<B4", "<B3", "<B2", "<B1", "NC", "GBA", "VCC"});
constexpr auto k74245 = package({"DIR", "<A1", "<A2", "<A3", "<A4", "<A5", "<A6", "<A7", "<A8", "GND", "<B8", "<B7", "<B6", "<B5", "<B4", "<B3", "<B2", "<B1", "/OE", "VCC"});
constexpr auto k74266 = package({"1A", "1B", "~1Y", "~2Y", "2A", "2B", "GND", "3A", "3B", "~3Y", "~4Y", "4A", "4B", "VCC"});
constexpr auto k4000 = package({"NC", "NC", "1A", "1B", "1C", ">1Y", "VSS", "2A", ">2Y", ">3Y", "3A", "3B", "3C", "VDD"});
constexpr auto k4002 = package({">1Y", "1A", "1B", "1C", "1D", "NC", "VSS", "NC", "2A", "2B", "2C", "2D", ">2Y", "VDD"});
constexpr auto k4023 = package({"1A", "1B", "2A", "2B", "2C", ">2Y", "VSS", "1C", ">1Y", ">3Y", "3A", "3B", "3C", "VDD"});
constexpr auto k4041 = package({">1Y", ">/1Y", "1A", ">2Y", ">/2Y", "2A", "VSS", ">3Y", ">/3Y", "3A", ">4Y", ">/4Y", "4A", "VDD"});
constexpr auto k4049 = package({"VDD", ">1Y", "1A", ">2Y", "2A", ">3Y", "3A", "VSS", "4A", ">4Y", "5A", ">5Y", "NC", "6A", ">6Y", "NC"});
constexpr auto k4068 = package({">Y", "A", "B", "C", "D", "NC", "VSS", "NC", "E", "F", "G", "H", ">/Y", "VDD"});
constexpr auto k4085 = package({"1A", "1B", ">1Y", ">2Y", "2A", "2B", "VSS", "2C", "2D", "1INH", "2INH", "1C", "1D", "VDD"});
constexpr auto k4086 = package({"A", "B", ">Y", "NC", "E", "F", "VSS", "G", "H", "INH", "EN", "C", "D", "VDD"});
constexpr auto k4104 = package({"VDDO", "~/1Y", "~1Y", "1A", "2A", "~2Y", "~/2Y", "VSS", "~/3Y", "~3Y", "3A", "4A", "~4Y", "~/4Y", "EN", "VDD"});
constexpr auto k4502 = package({"3A", "~/3Y", "1A", "/EN", "~/1Y", "2A", "~/2Y", "VSS", "~/4Y", "4A", "~/5Y", "INH", "5A", "~/6Y", "6A", "VDD"});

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
    define<k74125, quadBuffer<true>>("74125"),
    define<k74244, octalBuffer<false, false>>("74244"),
    define<k4001, gates<kQuadCmos, oneOf, true>>("4001"),
    define<k4001, gates<kQuadCmos, both, true>>("4011"),
    define<k4001, gates<kQuadCmos, differ, false>>("4070"),
    define<k4001, gates<kQuadCmos, oneOf, false>>("4071"),
    define<k4001, gates<kQuadCmos, differ, true>>("4077"),
    define<k4001, gates<kQuadCmos, both, false>>("4081"),
    define<k4069, gates<kHex, both, true>>("4069"),
    define<k7401, gates<kQuadNor, both, true, true>>("7401"),
    define<k7403, gates<kQuad, both, true, true>>("7403"),
    define<k7405, gates<kHex, both, true, true>>("7405"),
    define<k7405, gates<kHex, both, true, true>>("7406"),
    define<k7405, gates<kHex, both, true, true>>("7416"),
    define<k7405, gates<kHex, both, false, true>>("7407"),
    define<k7405, gates<kHex, both, false, true>>("7417"),
    define<k7403, gates<kQuad, both, false, true>>("7409"),
    define<k7412, gates<kTriple, both, true, true>>("7412"),
    define<k7420, gates<kDual, both, true>>("7413"),
    define<k7404, gates<kHex, both, true>>("7414"),
    define<k7412, gates<kTriple, both, false, true>>("7415"),
    define<k7420, gates<kDual, both, false>>("7421"),
    define<k7422, gates<kDual, both, true, true>>("7422"),
    define<k7425, strobedNor>("7425"),
    define<k7403, gates<kQuad, both, true, true>>("7426"),
    define<k7402, gates<kQuadNor, oneOf, true>>("7428"),
    define<k7401, gates<kQuadNor, oneOf, true, true>>("7433"),
    define<k7400, gates<kQuad, both, true>>("7437"),
    define<k7403, gates<kQuad, both, true, true>>("7438"),
    define<k7420, gates<kDual, both, true>>("7440"),
    define<k74126, quadBuffer<false>>("74126"),
    define<k74133, gates<kThirteen, both, true>>("74133"),
    define<k7403, gates<kQuad, differ, false, true>>("74136"),
    define<k74240, octalBuffer<true, false>>("74240"),
    define<k74241, octalBuffer<false, true>>("74241"),
    define<k74243, quadTransceiver<true>>("74242"),
    define<k74243, quadTransceiver<false>>("74243"),
    define<k74245, octalTransceiver>("74245"),
    define<k74266, gates<kQuadCmos, differ, true, true>>("74266"),
    define<k4000, norAndInverter>("4000"),
    define<k4002, gates<kDualCmos, oneOf, true>>("4002"),
    define<k4002, gates<kDualCmos, both, true>>("4012"),
    define<k4023, gates<kTripleCmos, both, true>>("4023"),
    define<k4023, gates<kTripleCmos, oneOf, true>>("4025"),
    define<k4001, gates<kQuadCmos, differ, false>>("4030"),
    define<k4041, trueAndComplement>("4041"),
    define<k4049, gates<kHexCmos, both, true>>("4049"),
    define<k4049, gates<kHexCmos, both, false>>("4050"),
    define<k4068, eightInputs<both>>("4068"),
    define<k4068, eightInputs<oneOf>>("4078"),
    define<k4002, gates<kDualCmos, oneOf, false>>("4072"),
    define<k4023, gates<kTripleCmos, both, false>>("4073"),
    define<k4023, gates<kTripleCmos, oneOf, false>>("4075"),
    define<k4002, gates<kDualCmos, both, false>>("4082"),
    define<k4085, andOrInvert>("4085"),
    define<k4086, wideAndOrInvert>("4086"),
    define<k4001, gates<kQuadCmos, both, true>>("4093"),
    define<k4104, levelShifter>("4104"),
    define<k4502, strobedInverter>("4502"),
};

} // namespace

std::span<const Definition> gateChips() { return kChips; }

} // namespace core::chip
