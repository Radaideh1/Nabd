// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/block_components.h"

#include <optional>

namespace core {
namespace {

template <std::uint32_t In, std::uint32_t Out> PinLayout pins(const Params &) { return {In, Out}; }

void evalNothing(EvalContext &) {}

// Calls f with every number the inputs may stand for: more than one when
// some of them are unknown.
template <std::size_t Bits, class F> void eachNumber(const EvalContext &c, std::size_t first, F f) {
  for (unsigned n = 0; n < 1u << Bits; ++n) {
    bool possible = true;
    for (std::size_t bit = 0; bit < Bits; ++bit) {
      const Logic v = asInput(c.in(first + bit));
      possible = possible && (v == Logic::X || (v == Logic::One) == ((n >> bit & 1) != 0));
    }
    if (possible) f(n);
  }
}

// Collects possible results: known only if all agree.
class Merged {
public:
  void add(Logic v) { value_ = value_ ? either(*value_, v) : v; }
  Logic value() const { return value_.value_or(Logic::X); }

private:
  std::optional<Logic> value_;
};

template <std::size_t Bits> void evalMux(EvalContext &c) {
  Merged y;
  eachNumber<Bits>(c, std::size_t{1} << Bits, [&](unsigned n) { y.add(asInput(c.in(n))); });
  c.out(0, y.value());
}

template <std::size_t Bits> void evalDecoder(EvalContext &c) {
  const Logic enable = c.in(Bits) == Logic::Z ? Logic::One : c.in(Bits);
  for (unsigned i = 0; i < 1u << Bits; ++i) {
    Merged y;
    eachNumber<Bits>(c, 0, [&](unsigned n) { y.add(fromBool(n == i)); });
    c.out(i, enable == Logic::Zero ? Logic::Zero : enable == Logic::One ? y.value() : either(y.value(), Logic::Zero));
  }
}

void evalSegments(EvalContext &c) {
  for (unsigned i = 0; i < 7; ++i) {
    Merged segment;
    eachNumber<4>(c, 0, [&](unsigned n) { segment.add(fromBool((segmentsOf(n) >> i & 1) != 0)); });
    c.out(i, segment.value());
  }
}

} // namespace

unsigned segmentsOf(unsigned digit) {
  static constexpr std::uint8_t kSegments[16] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x77, 0x7C, 0x39, 0x5E, 0x79, 0x71};
  return kSegments[digit & 15];
}

void registerBlockComponents(Registry &r) {
  r.add({.id = "mux2", .pins = pins<3, 1>, .evaluate = evalMux<1>});
  r.add({.id = "mux4", .pins = pins<6, 1>, .evaluate = evalMux<2>});
  r.add({.id = "decoder2", .pins = pins<3, 4>, .evaluate = evalDecoder<2>});
  r.add({.id = "decoder3", .pins = pins<4, 8>, .evaluate = evalDecoder<3>});
  r.add({.id = "segdecoder", .pins = pins<4, 7>, .evaluate = evalSegments});
  r.add({.id = "segdisplay", .pins = pins<7, 0>, .evaluate = evalNothing});
  r.add({.id = "hexdisplay", .pins = pins<4, 0>, .evaluate = evalNothing});
}

} // namespace core
