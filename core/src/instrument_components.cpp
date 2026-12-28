// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/instrument_components.h"

#include "helpers.h"

namespace core {
namespace {

template <std::uint32_t In, std::uint32_t Out, std::uint32_t Both = 0> PinLayout pins(const Params &) { return {In, Out, Both}; }

void evalNothing(EvalContext &) {}

std::string_view checkKey(const Params &p) {
  return p.data.size() > 1 || (p.data.size() == 1 && p.data[0] > 15) ? "a key pad holds one number from 0 to 15" : std::string_view{};
}
std::string_view checkSequencer(const Params &p) { return p.data.size() > kMaxData ? "a data sequencer holds up to 256 bytes" : std::string_view{}; }
std::string_view checkRom(const Params &p) { return p.data.size() > kRomBytes ? "a ROM holds up to 32 bytes" : std::string_view{}; }

void evalKey(EvalContext &c) {
  for (std::size_t i = 0; i < 4; ++i) c.out(i, fromBool((c.externalNumber() >> i & 1) != 0));
}

// However long the button is held, there is one pulse, always of the same length.
void evalPulser(EvalContext &c) {
  std::uint64_t &held = c.state()[0], &end = c.state()[1];
  const bool pressed = c.external() == Logic::One;
  if (pressed && held == 0 && c.now() >= end) end = c.now() + kPulseLength;
  held = pressed;
  const bool active = c.now() < end;
  if (active) c.wakeAt(end);
  c.out(0, fromBool(active));
  c.out(1, fromBool(!active));
}

// An instrument, not a chip: it starts at the first byte and moves only on a
// clear rise from 0 to 1, so that it works without a reset.
void evalSequencer(EvalContext &c) {
  std::uint64_t &position = c.state()[0];
  const std::vector<std::uint8_t> &data = c.params().data;
  const bool forward = risingEdge(c.state()[1], asInput(c.in(0))) == Edge::Yes;
  if (forward) position = position + 1 < data.size() ? position + 1 : 0;
  if (whenOpen(c.in(1), Logic::Zero) == Logic::One) position = 0;
  const unsigned byte = data.empty() ? 0 : data[position];
  for (std::size_t i = 0; i < 8; ++i) c.out(i, fromBool((byte >> i & 1) != 0));
}

Logic threeState(Logic enable, Logic v) { return enable == Logic::One ? v : enable == Logic::Zero ? Logic::Z : Logic::X; }

template <std::size_t N> Bits<N> inputs(const EvalContext &c, std::size_t first) {
  Bits<N> bits;
  for (std::size_t i = 0; i < N; ++i) bits[i] = asInput(c.in(first + i));
  return bits;
}

void evalRom(EvalContext &c) {
  const std::vector<std::uint8_t> &data = c.params().data;
  std::array<Merged, 8> read;
  eachNumber(inputs<5>(c, 0), [&](unsigned address) {
    const unsigned byte = address < data.size() ? data[address] : 0;
    for (std::size_t i = 0; i < 8; ++i) read[i].add(fromBool((byte >> i & 1) != 0));
  });
  const Logic enable = invert(whenOpen(c.in(5), Logic::Zero));
  for (std::size_t i = 0; i < 8; ++i) c.out(i, threeState(enable, read[i].value()));
}

// One byte in a word: two bits for each, 0 while nobody has written it.
Logic cell(std::uint64_t word, std::size_t i) { return load(word >> (2 * i) & 3); }
std::uint64_t cells(const Bits<8> &byte) {
  std::uint64_t word = 0;
  for (std::size_t i = 0; i < 8; ++i) word |= store(byte[i]) << (2 * i);
  return word;
}

void evalRam(EvalContext &c) {
  const Bits<8> data = inputs<8>(c, 0);
  const Bits<10> address = inputs<10>(c, 8);
  const Logic selected = invert(whenOpen(c.in(18), Logic::Zero));
  const Logic write = both(selected, invert(whenOpen(c.in(19), Logic::One)));
  const Logic read = both(both(selected, invert(write)), invert(whenOpen(c.in(20), Logic::Zero)));
  int possible = 0;
  if (write != Logic::Zero) eachNumber(address, [&](unsigned) { ++possible; });
  std::array<Merged, 8> out;
  if (write != Logic::Zero || read != Logic::Zero)
    eachNumber(address, [&](unsigned n) {
      std::uint64_t &word = c.state()[n];
      if (write != Logic::Zero) {
        // With an unknown address or write input the byte may also stay as it is.
        const bool certain = write == Logic::One && possible == 1;
        Bits<8> byte;
        for (std::size_t i = 0; i < 8; ++i) byte[i] = certain ? data[i] : either(data[i], cell(word, i));
        word = cells(byte);
      }
      for (std::size_t i = 0; i < 8; ++i) out[i].add(cell(word, i));
    });
  for (std::size_t i = 0; i < 8; ++i) c.out(i, threeState(read, out[i].value()));
}

} // namespace

void registerInstrumentComponents(Registry &r) {
  r.add({.id = "hexkey", .pins = pins<0, 4>, .evaluate = evalKey, .check = checkKey, .acceptsInput = true});
  r.add({.id = "pulser", .pins = pins<0, 2>, .evaluate = evalPulser, .stateWords = 2, .acceptsInput = true});
  r.add({.id = "sequencer", .pins = pins<2, 8>, .evaluate = evalSequencer, .check = checkSequencer, .stateWords = 2});
  r.add({.id = "rom", .pins = pins<6, 8>, .evaluate = evalRom, .check = checkRom, .sharesNet = [](std::uint32_t) { return true; }});
  r.add({.id = "ram", .pins = pins<21, 8, 8>, .evaluate = evalRam, .stateWords = kRamBytes});
  r.add({.id = "logicdisplay", .pins = pins<1, 0>, .evaluate = evalNothing});
  r.add({.id = "asciidisplay", .pins = pins<7, 0>, .evaluate = evalNothing});
  r.add({.id = "stoplight", .pins = pins<3, 0>, .evaluate = evalNothing});
}

} // namespace core
