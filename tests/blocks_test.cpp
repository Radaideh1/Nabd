// SPDX-License-Identifier: GPL-3.0-or-later
#include "circuit.h"

#include <bit>
#include <optional>
#include <random>
#include <set>

using namespace test;

namespace {

// One component with a switch on every connected input. Open inputs are given
// by the letter '-', the others start at 0.
struct Block {
  Circuit c;
  std::vector<std::optional<Circuit::Input>> in;
  std::vector<NetId> out;
  Simulator sim;

  Block(std::string_view type, std::string_view inputs) : sim(build(type, inputs)) { settle(sim); }

  Simulator build(std::string_view type, std::string_view inputs) {
    std::vector<NetId> pins;
    for (const char letter : inputs) {
      in.push_back(letter == '-' ? std::nullopt : std::optional(c.input()));
      pins.push_back(in.back() ? in.back()->net : kNoNet);
    }
    for (std::uint32_t i = 0; i < registry().get(type).pins({}).outputs; ++i) {
      out.push_back(c.net());
      pins.push_back(out.back());
    }
    c.add(type, pins);
    return c.simulator();
  }
  // One letter per input, in the order of the pins; gives one per output.
  std::string operator()(std::string_view values) {
    for (std::size_t i = 0; i < in.size(); ++i)
      if (in[i]) sim.setInput(in[i]->id, static_cast<Logic>(std::string_view("01ZX").find(values[i])));
    settle(sim);
    std::string result;
    for (const NetId net : out) result += "01ZX"[static_cast<int>(sim.net(net))];
    return result;
  }
};

std::string bits(unsigned number, int count) { // lowest first, as the pins
  std::string text;
  for (int i = 0; i < count; ++i) text += (number >> i & 1) != 0 ? '1' : '0';
  return text;
}

} // namespace

TEST_CASE("multiplexers pass the selected input") {
  Block two("mux2", "000"), four("mux4", "000000");
  for (unsigned n = 0; n < 8; ++n) CHECK(two(bits(n, 3)) == bits(n >> (n >> 2), 1));
  for (unsigned n = 0; n < 64; ++n) CHECK(four(bits(n, 6)) == bits(n >> (n >> 4), 1));
  CHECK(two("01X") == "X");
  CHECK(two("11X") == "1"); // the same either way
  CHECK(two("X10") == "X");
  CHECK(two("X11") == "1");
  CHECK(two("Z10") == "X");
  CHECK(four("0110X0") == "X"); // I0 or I1
  CHECK(four("0110X1") == "X"); // I2 or I3
  CHECK(four("01111X") == "1"); // I1 or I3
}

TEST_CASE("decoders switch on one output") {
  Block two("decoder2", "000"), three("decoder3", "0000"), open("decoder2", "00-");
  for (unsigned n = 0; n < 4; ++n) {
    CHECK(two(bits(n, 2) + "1") == bits(1u << n, 4));
    CHECK(two(bits(n, 2) + "0") == "0000");
    CHECK(two(bits(n, 2) + "Z") == bits(1u << n, 4));
    CHECK(open(bits(n, 2) + "-") == bits(1u << n, 4)); // open enable: on
  }
  for (unsigned n = 0; n < 8; ++n) CHECK(three(bits(n, 3) + "1") == bits(1u << n, 8));
  CHECK(two("X11") == "00XX");
  CHECK(two("01X") == "00X0");
  CHECK(two("XX0") == "0000");
}

TEST_CASE("the 7-segment decoder shows all digits") {
  // Number of lit segments, and all digits look different.
  const int lit[16] = {6, 2, 5, 5, 4, 5, 6, 3, 7, 6, 6, 5, 4, 5, 5, 4};
  std::set<unsigned> seen;
  Block decoder("segdecoder", "0000");
  for (unsigned n = 0; n < 16; ++n) {
    CHECK(decoder(bits(n, 4)) == bits(segmentsOf(n), 7));
    CHECK(std::popcount(segmentsOf(n)) == lit[n]);
    seen.insert(segmentsOf(n));
  }
  CHECK(seen.size() == 16);
  CHECK(decoder("1000") == "0110000"); // 1: the two segments on the right
  CHECK(decoder("X000") == "X11XXX0"); // 0 or 1
}

TEST_CASE("the register loads on the rising edge while enabled") {
  Block r("register4", "0000000"); // D0..D3, CLK, E, R
  CHECK(r("1010010") == "XXXX");
  CHECK(r("1010110") == "1010");
  CHECK(r("0110110") == "1010");
  CHECK(r("0110010") == "1010");
  CHECK(r("0110000") == "1010");
  CHECK(r("0110100") == "1010"); // not enabled
  CHECK(r("0110010") == "1010");
  CHECK(r("0110110") == "0110");
  CHECK(r("1111000") == "0110");
  CHECK(r("0111100") == "0110");
  CHECK(r("0111000") == "0110");
  CHECK(r("01110X0") == "0110");
  CHECK(r("01111X0") == "011X"); // loaded or not
  CHECK(r("0111101") == "0000"); // reset needs no clock

  Block open("register4", "00000--"); // always enabled, never reset
  open("11010--");
  CHECK(open("11011--") == "1101");
}

TEST_CASE("the counter counts, stops and resets") {
  Block c("counter4", "000"); // E, CLK, R; Q0..Q3, C
  CHECK(c("100") == "XXXXX");
  CHECK(c("110") == "XXXXX");
  CHECK(c("101") == "00000");
  CHECK(c("100") == "00000");
  for (unsigned n = 1; n < 40; ++n) {
    const std::string expected = bits(n % 16, 4) + (n % 16 == 15 ? "1" : "0");
    CHECK(c("110") == expected);
    CHECK(c("100") == expected);
  }
  CHECK(c("000") == "11100"); // 39 = 2 * 16 + 7
  CHECK(c("010") == "11100");
  CHECK(c("000") == "11100");
  CHECK(c("011") == "00000");

  Block open("counter4", "-0-");
  CHECK(open("-1-") == "XXXXX");
}

TEST_CASE("two counters count further through the carry") {
  Circuit c;
  const auto clock = c.input(), reset = c.input(L1);
  std::vector<NetId> q;
  NetId enable = kNoNet;
  for (int i = 0; i < 2; ++i) {
    std::vector<NetId> pins{enable, clock.net, reset.net};
    for (int bit = 0; bit < 4; ++bit) {
      q.push_back(c.net());
      pins.push_back(q.back());
    }
    enable = c.net();
    pins.push_back(enable);
    c.add("counter4", pins);
  }
  Simulator sim = c.simulator();
  settle(sim);
  sim.setInput(reset.id, L0);
  settle(sim);
  int wrong = 0;
  for (unsigned n = 1; n <= 300; ++n) {
    sim.setInput(clock.id, L1);
    settle(sim);
    sim.setInput(clock.id, L0);
    settle(sim);
    for (std::size_t bit = 0; bit < 8; ++bit) wrong += sim.net(q[bit]) != fromBool((n >> bit & 1) != 0);
  }
  CHECK(wrong == 0);
}

// X must stand for every possible value, as for the flip-flops.
TEST_CASE("unknown inputs of blocks never give a wrong known value") {
  int known = 0, unknown = 0;
  for (const char *type : {"mux2", "mux4", "decoder2", "decoder3", "segdecoder", "register4", "counter4"}) {
    const std::size_t inputs = registry().get(type).pins({}).inputs;
    const bool stored = registry().get(type).stateWords > 0;
    int wrong = 0;
    for (std::uint32_t seed = 0; seed < 100; ++seed) {
      std::mt19937 rng(seed);
      std::vector<std::string> plan(8, std::string(inputs, '0'));
      std::vector<char *> open;
      for (std::size_t s = 0; s < plan.size(); ++s)
        for (std::size_t i = 0; i < inputs; ++i) {
          const bool reset = stored && i + 1 == inputs;
          plan[s][i] = rng() % (reset ? 5 : 2) == 0 || (reset && s == 0) ? '1' : '0';
          if (s > 1 && open.size() < 4 && rng() % 8 == 0) open.push_back(&plan[s][i]);
        }
      const auto run = [&] {
        Block block(type, std::string(inputs, '0'));
        std::string all;
        for (const std::string &step : plan) all += block(step);
        return all;
      };
      for (char *value : open) *value = 'X';
      const std::string result = run();
      for (std::uint32_t choice = 0; choice < 1u << open.size(); ++choice) {
        for (std::size_t k = 0; k < open.size(); ++k) *open[k] = (choice >> k & 1) != 0 ? '1' : '0';
        const std::string exact = run();
        for (std::size_t i = 0; i < exact.size(); ++i) wrong += result[i] != 'X' && result[i] != exact[i];
      }
      for (const char v : result) ++(v == 'X' ? unknown : known);
    }
    CAPTURE(type);
    CHECK(wrong == 0);
  }
  CHECK(known > 10'000);
  CHECK(unknown > 1000);
}
