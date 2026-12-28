// SPDX-License-Identifier: GPL-3.0-or-later
// Multiplexers, decoders and encoders.
#include "package.h"

namespace core::chip {
namespace {

// One of the data pins, the lowest select bit first.
template <std::size_t N> Logic selected(const Pins &p, const std::array<int, N> &select, const std::array<int, std::size_t{1} << N> &data) {
  Merged y;
  eachNumber(p.bits(select), [&](unsigned n) { y.add(p.in(data[n])); });
  return y.value();
}

template <bool Bus> void mux8(const Pins &p) { // 74151 and, with three-state outputs, 74251
  const Logic enable = p.enabled(7), data = selected<3>(p, {11, 10, 9}, {4, 3, 2, 1, 15, 14, 13, 12});
  p.out(5, Bus ? threeState(enable, data) : both(enable, data));
  p.out(6, Bus ? threeState(enable, invert(data)) : invert(both(enable, data)));
}
// An output with its enable input: 0, or Z on a bus, while it is not enabled.
template <bool Bus, bool Inverted> Logic gated(Logic enable, Logic v) {
  if (Bus) return threeState(enable, Inverted ? invert(v) : v);
  return Inverted ? invert(both(enable, v)) : both(enable, v);
}
template <bool Bus, bool Inverted> void dualMux(const Pins &p) { // 74153, 74253, 74352, 74353 and 4539
  p.out(7, gated<Bus, Inverted>(p.enabled(1), selected<2>(p, {14, 2}, {6, 5, 4, 3})));
  p.out(9, gated<Bus, Inverted>(p.enabled(15), selected<2>(p, {14, 2}, {10, 11, 12, 13})));
}
template <bool Bus, bool Inverted> void quadMux(const Pins &p) { // 74157, 74158, 74257 and 74258
  static constexpr int kParts[4][3] = {{2, 3, 4}, {5, 6, 7}, {11, 10, 9}, {14, 13, 12}};
  for (const auto &[a, b, y] : kParts) p.out(y, gated<Bus, Inverted>(p.enabled(15), selected<1>(p, {1}, {a, b})));
}

void mux8Cmos(const Pins &p) { // 4512
  const Logic data = selected<3>(p, {11, 12, 13}, {1, 2, 3, 4, 5, 6, 7, 9});
  p.out(14, threeState(p.enabled(15), both(p.enabled(10), data)));
}
void andOrSelect(const Pins &p) { // 4019: both selected gives A OR B
  static constexpr int kParts[4][3] = {{6, 7, 10}, {4, 5, 11}, {2, 3, 12}, {15, 1, 13}};
  for (const auto &[a, b, y] : kParts) p.out(y, oneOf(both(p.in(a), p.in(9)), both(p.in(b), p.in(14))));
}

// One output for each number, active low unless told otherwise.
enum class Active { Low, High, Open }; // Open: low or Z
template <std::size_t N, std::size_t Count>
void decodeBits(const Pins &p, Logic enable, const Bits<N> &bits, const std::array<int, Count> &outputs, Active active = Active::Low) {
  for (std::size_t i = 0; i < Count; ++i) {
    Merged chosen;
    eachNumber(bits, [&](unsigned n) { chosen.add(fromBool(n == i)); });
    const Logic on = both(enable, chosen.value());
    p.out(outputs[i], active == Active::High ? on : active == Active::Low ? invert(on) : openCollector(invert(on)));
  }
}
template <std::size_t N, std::size_t Count>
void decode(const Pins &p, Logic enable, const std::array<int, N> &address, const std::array<int, Count> &outputs, Active active = Active::Low) {
  decodeBits(p, enable, p.bits(address), outputs, active);
}

void decoder(const Pins &p) { // 74138
  const Logic enable = both(p.control(6, Logic::One), both(p.enabled(4), p.enabled(5)));
  decode<3, 8>(p, enable, {1, 2, 3}, {15, 14, 13, 12, 11, 10, 9, 7});
}
void dualDecoder(const Pins &p) { // 74139
  decode<2, 4>(p, p.enabled(1), {2, 3}, {4, 5, 6, 7});
  decode<2, 4>(p, p.enabled(15), {14, 13}, {12, 11, 10, 9});
}
template <Active A> void decimalDecoder(const Pins &p) { // 7442 and 7445
  decode<4, 10>(p, Logic::One, {15, 14, 13, 12}, {1, 2, 3, 4, 5, 6, 7, 9, 10, 11}, A);
}
void decimalDecoderCmos(const Pins &p) { // 4028
  decode<4, 10>(p, Logic::One, {10, 13, 12, 11}, {3, 14, 2, 15, 1, 6, 7, 4, 9, 5}, Active::High);
}
void decoder16(const Pins &p) { // 74154
  decode<4, 16>(p, both(p.enabled(18), p.enabled(19)), {23, 22, 21, 20}, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17});
}
void splitDecoder(const Pins &p) { // 74155: the data inputs have opposite levels
  decode<2, 4>(p, both(p.enabled(2), p.control(1, Logic::One)), {13, 3}, {7, 6, 5, 4});
  decode<2, 4>(p, both(p.enabled(14), p.enabled(15)), {13, 3}, {9, 10, 11, 12});
}
template <Active A> void latchedDecoder16(const Pins &p) { // 4514 and 4515
  const Bits<4> address = choose(p.control(1, Logic::One), p.bits<4>({2, 3, 21, 22}), loadBits<4>(p.c));
  storeBits(p.c, address);
  decodeBits<4, 16>(p, p.enabled(23), address, {11, 9, 10, 8, 7, 6, 5, 4, 18, 17, 20, 19, 14, 13, 16, 15}, A);
}
template <Active A> void dualDecoderCmos(const Pins &p) { // 4555 and 4556
  decode<2, 4>(p, p.enabled(1), {2, 3}, {4, 5, 6, 7}, A);
  decode<2, 4>(p, p.enabled(15), {14, 13}, {12, 11, 10, 9}, A);
}
void octalEncoderCmos(const Pins &p) { // 4532, everything active high
  static constexpr std::array<int, 8> kInputs{10, 11, 12, 13, 1, 2, 3, 4};
  const Logic enable = p.control(5, Logic::One);
  Logic any = Logic::Zero;
  Bits<3> code{Logic::Zero, Logic::Zero, Logic::Zero};
  for (std::size_t k = 0; k < 8; ++k) {
    const Logic pressed = p.control(kInputs[k], Logic::Zero);
    any = oneOf(any, pressed);
    for (std::size_t i = 0; i < 3; ++i) code[i] = choose(pressed, fromBool((k >> i & 1) != 0), code[i]);
  }
  p.out<3>({9, 7, 6}, Bits<3>{both(enable, code[0]), both(enable, code[1]), both(enable, code[2])});
  p.out(14, both(enable, any));
  p.out(15, both(enable, invert(any)));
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

// Lit segments a to g of a digit. Only some decoders give 6 and 9 their tails.
// `blankZero` hides a zero.
Bits<7> segments(const Bits<4> &digit, bool lettersToo, bool tails, Logic blankZero) {
  static constexpr std::uint8_t kLit[16] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7C, 0x07, 0x7F, 0x67, 0x58, 0x4C, 0x62, 0x69, 0x78, 0x00};
  std::array<Merged, 7> lit;
  eachNumber(digit, [&](unsigned n) {
    for (std::size_t i = 0; i < 7; ++i) {
      const Logic on = fromBool(((n < 10 || lettersToo) && (kLit[n] >> i & 1) != 0) || (tails && ((n == 6 && i == 0) || (n == 9 && i == 3))));
      lit[i].add(n == 0 ? choose(blankZero, Logic::Zero, on) : on);
    }
  });
  Bits<7> result;
  for (std::size_t i = 0; i < 7; ++i) result[i] = lit[i].value();
  return result;
}
constexpr std::array<int, 7> kSegmentPins{13, 12, 11, 10, 9, 15, 14};
constexpr Bits<7> filled(Logic v) { return {v, v, v, v, v, v, v}; }

// 7447 and 7448, with tails 74247 and 74248
template <bool ActiveLow, bool Tails> void segmentDriver(const Pins &p) {
  Bits<7> lit = segments(p.bits<4>({7, 1, 2, 6}), true, Tails, p.active(5));
  lit = choose(p.active(4), filled(Logic::Zero), choose(p.active(3), filled(Logic::One), lit));
  p.out(kSegmentPins, ActiveLow ? inverted(lit) : lit);
}

void latchedSegmentDriver(const Pins &p) { // 4511
  const Bits<4> digit = choose(p.control(5, Logic::Zero), loadBits<4>(p.c), p.bits<4>({7, 1, 2, 6}));
  storeBits(p.c, digit);
  const Bits<7> lit = segments(digit, false, false, Logic::Zero);
  p.out(kSegmentPins, choose(p.active(3), filled(Logic::One), choose(p.active(4), filled(Logic::Zero), lit)));
}

void displayDriver(const Pins &p) { // 4543: PH turns the outputs around
  const Bits<4> digit = choose(p.control(1, Logic::One), p.bits<4>({5, 3, 2, 4}), loadBits<4>(p.c));
  storeBits(p.c, digit);
  Bits<7> lit = choose(p.control(7, Logic::Zero), filled(Logic::Zero), segments(digit, false, true, Logic::Zero));
  for (Logic &segment : lit) segment = differ(segment, p.control(6, Logic::Zero));
  p.out<7>({9, 10, 11, 12, 13, 15, 14}, lit);
}

// --- Packages ---

constexpr auto k74138 = package({"A", "B", "C", "/G2A", "/G2B", "G1", ">/Y7", "GND", ">/Y6", ">/Y5", ">/Y4", ">/Y3", ">/Y2", ">/Y1", ">/Y0", "VCC"});
constexpr auto k74139 = package({"/1G", "1A", "1B", ">/1Y0", ">/1Y1", ">/1Y2", ">/1Y3", "GND", ">/2Y3", ">/2Y2", ">/2Y1", ">/2Y0", "2B", "2A", "/2G", "VCC"});
constexpr auto k7442 = package({">/0", ">/1", ">/2", ">/3", ">/4", ">/5", ">/6", "GND", ">/7", ">/8", ">/9", "D", "C", "B", "A", "VCC"});
constexpr auto k74147 = package({"/4", "/5", "/6", "/7", "/8", ">/C", ">/B", "GND", ">/A", "/9", "/1", "/2", "/3", ">/D", "NC", "VCC"});
constexpr auto k74148 = package({"/4", "/5", "/6", "/7", "/EI", ">/A2", ">/A1", "GND", ">/A0", "/0", "/1", "/2", "/3", ">/GS", ">/EO", "VCC"});
constexpr auto k74151 = package({"I3", "I2", "I1", "I0", ">Z", ">/Z", "/E", "GND", "S2", "S1", "S0", "I7", "I6", "I5", "I4", "VCC"});
constexpr auto k74153 = package({"/1G", "B", "1C3", "1C2", "1C1", "1C0", ">1Y", "GND", ">2Y", "2C0", "2C1", "2C2", "2C3", "A", "/2G", "VCC"});
constexpr auto k74157 = package({"S", "A1", "B1", ">Y1", "A2", "B2", ">Y2", "GND", ">Y3", "B3", "A3", ">Y4", "B4", "A4", "/G", "VCC"});
constexpr auto k7447 = package({"B", "C", "/LT", "/BI", "/RBI", "D", "A", "GND", ">/e", ">/d", ">/c", ">/b", ">/a", ">/g", ">/f", "VCC"});
constexpr auto k7448 = package({"B", "C", "/LT", "/BI", "/RBI", "D", "A", "GND", ">e", ">d", ">c", ">b", ">a", ">g", ">f", "VCC"});
constexpr auto k4511 = package({"B", "C", "/LT", "/BL", "LE", "D", "A", "VSS", ">e", ">d", ">c", ">b", ">a", ">g", ">f", "VDD"});
constexpr auto k7445 = openOutputs(k7442);
constexpr auto k74251 = openOutputs(k74151); // three-state
constexpr auto k74253 = openOutputs(k74153); // three-state
constexpr auto k74257 = openOutputs(k74157); // three-state
constexpr auto k74154 = package({">/Y0", ">/Y1", ">/Y2", ">/Y3", ">/Y4", ">/Y5", ">/Y6", ">/Y7", ">/Y8", ">/Y9", ">/Y10", "GND", ">/Y11", ">/Y12", ">/Y13", ">/Y14", ">/Y15", "/G1", "/G2", "D", "C", "B", "A", "VCC"});
constexpr auto k74155 = package({"1C", "/1G", "B", ">/1Y3", ">/1Y2", ">/1Y1", ">/1Y0", "GND", ">/2Y0", ">/2Y1", ">/2Y2", ">/2Y3", "A", "/2G", "/2C", "VCC"});
constexpr auto k74158 = package({"S", "A1", "B1", ">/Y1", "A2", "B2", ">/Y2", "GND", ">/Y3", "B3", "A3", ">/Y4", "B4", "A4", "/G", "VCC"});
constexpr auto k74258 = openOutputs(k74158); // three-state
constexpr auto k74352 = package({"/1G", "B", "1C3", "1C2", "1C1", "1C0", ">/1Y", "GND", ">/2Y", "2C0", "2C1", "2C2", "2C3", "A", "/2G", "VCC"});
constexpr auto k74353 = openOutputs(k74352); // three-state
constexpr auto k4019 = package({"B4", "A3", "B3", "A2", "B2", "A1", "B1", "VSS", "KA", ">Y1", ">Y2", ">Y3", ">Y4", "KB", "A4", "VDD"});
constexpr auto k4028 = package({">Q4", ">Q2", ">Q0", ">Q7", ">Q9", ">Q5", ">Q6", "VSS", ">Q8", "A", "D", "C", "B", ">Q1", ">Q3", "VDD"});
constexpr auto k4512 = package({"X0", "X1", "X2", "X3", "X4", "X5", "X6", "VSS", "X7", "INH", "A", "B", "C", "~Z", "/OE", "VDD"});
constexpr auto k4514 = package({"LE", "A", "B", ">Y7", ">Y6", ">Y5", ">Y4", ">Y3", ">Y1", ">Y2", ">Y0", "VSS", ">Y13", ">Y12", ">Y15", ">Y14", ">Y9", ">Y8", ">Y11", ">Y10", "C", "D", "INH", "VDD"});
constexpr auto k4515 = package({"LE", "A", "B", ">/Y7", ">/Y6", ">/Y5", ">/Y4", ">/Y3", ">/Y1", ">/Y2", ">/Y0", "VSS", ">/Y13", ">/Y12", ">/Y15", ">/Y14", ">/Y9", ">/Y8", ">/Y11", ">/Y10", "C", "D", "INH", "VDD"});
constexpr auto k4532 = package({"D4", "D5", "D6", "D7", "EI", ">Q2", ">Q1", "VSS", ">Q0", "D0", "D1", "D2", "D3", ">GS", ">EO", "VDD"});
constexpr auto k4539 = package({"/1E", "B", "1X3", "1X2", "1X1", "1X0", ">1Z", "VSS", ">2Z", "2X0", "2X1", "2X2", "2X3", "A", "/2E", "VDD"});
constexpr auto k4543 = package({"LE", "C", "B", "D", "A", "PH", "BI", "VSS", ">a", ">b", ">c", ">d", ">e", ">g", ">f", "VDD"});
constexpr auto k4555 = package({"/1E", "1A", "1B", ">1Q0", ">1Q1", ">1Q2", ">1Q3", "VSS", ">2Q3", ">2Q2", ">2Q1", ">2Q0", "2B", "2A", "/2E", "VDD"});
constexpr auto k4556 = package({"/1E", "1A", "1B", ">/1Q0", ">/1Q1", ">/1Q2", ">/1Q3", "VSS", ">/2Q3", ">/2Q2", ">/2Q1", ">/2Q0", "2B", "2A", "/2E", "VDD"});

constexpr Definition kChips[] = {
    define<k74138, decoder>("74138"),
    define<k74139, dualDecoder>("74139"),
    define<k7442, decimalDecoder<Active::Low>>("7442"),
    define<k74147, decimalEncoder>("74147"),
    define<k74148, octalEncoder>("74148"),
    define<k74151, mux8<false>>("74151"),
    define<k74153, dualMux<false, false>>("74153"),
    define<k74157, quadMux<false, false>>("74157"),
    define<k7447, segmentDriver<true, false>>("7447"),
    define<k7448, segmentDriver<false, false>>("7448"),
    define<k4511, latchedSegmentDriver>("4511", 4),
    define<k7445, decimalDecoder<Active::Open>>("7445"),
    define<k74154, decoder16>("74154"),
    define<k74155, splitDecoder>("74155"),
    define<k74158, quadMux<false, true>>("74158"),
    define<k7447, segmentDriver<true, true>>("74247"),
    define<k7448, segmentDriver<false, true>>("74248"),
    define<k74251, mux8<true>>("74251"),
    define<k74253, dualMux<true, false>>("74253"),
    define<k74257, quadMux<true, false>>("74257"),
    define<k74258, quadMux<true, true>>("74258"),
    define<k74352, dualMux<false, true>>("74352"),
    define<k74353, dualMux<true, true>>("74353"),
    define<k4019, andOrSelect>("4019"),
    define<k4028, decimalDecoderCmos>("4028"),
    define<k4512, mux8Cmos>("4512"),
    define<k4514, latchedDecoder16<Active::High>>("4514", 4),
    define<k4515, latchedDecoder16<Active::Low>>("4515", 4),
    define<k4532, octalEncoderCmos>("4532"),
    define<k4539, dualMux<false, false>>("4539"),
    define<k4543, displayDriver>("4543", 4),
    define<k4555, dualDecoderCmos<Active::High>>("4555"),
    define<k4556, dualDecoderCmos<Active::Low>>("4556"),
};

} // namespace

std::span<const Definition> selectorChips() { return kChips; }

} // namespace core::chip
