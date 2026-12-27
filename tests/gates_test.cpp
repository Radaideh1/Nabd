// SPDX-License-Identifier: GPL-3.0-or-later
#include "circuit.h"

using namespace test;

namespace {

// The rules of the brief, written with counts instead of the engine's loops.
struct Counts {
  int zeros = 0, ones = 0, unknown = 0;
};

Logic andRule(Counts n) { return n.zeros ? L0 : n.unknown ? LX : L1; }
Logic orRule(Counts n) { return n.ones ? L1 : n.unknown ? LX : L0; }
Logic xorRule(Counts n) { return n.unknown ? LX : fromBool(n.ones % 2 == 1); }
Logic opposite(Logic v) { return v == L0 ? L1 : v == L1 ? L0 : LX; }

// Runs every combination of 0, 1, Z and X on 2 to 8 inputs.
template <typename Rule> void checkGate(std::string_view type, Rule rule) {
  for (std::uint32_t inputs = 2; inputs <= 8; ++inputs) {
    Circuit c;
    std::vector<Circuit::Input> in;
    std::vector<NetId> nets;
    for (std::uint32_t i = 0; i < inputs; ++i) {
      in.push_back(c.input());
      nets.push_back(in.back().net);
    }
    const NetId out = c.gate(type, nets);
    Simulator sim = c.simulator();

    std::uint32_t wrong = 0;
    for (std::uint32_t row = 0; row < (1u << (2 * inputs)); ++row) {
      Counts n;
      for (std::uint32_t i = 0; i < inputs; ++i) {
        const Logic v = kAll[(row >> (2 * i)) & 3];
        sim.setInput(in[i].id, v);
        ++(v == L0 ? n.zeros : v == L1 ? n.ones : n.unknown);
      }
      if (sim.settle(1000).status != SettleStatus::Settled || sim.net(out) != rule(n)) {
        if (wrong++ == 0) UNSCOPED_INFO("first wrong row: " << row);
      }
    }
    CAPTURE(type, inputs);
    CHECK(wrong == 0);
  }
}

Logic oneInput(std::string_view type, Logic v) {
  Circuit c;
  const NetId out = c.gate(type, {c.input(v).net});
  Simulator sim = c.simulator();
  settle(sim);
  return sim.net(out);
}

} // namespace

TEST_CASE("truth table of AND") { checkGate("and", andRule); }
TEST_CASE("truth table of OR") { checkGate("or", orRule); }
TEST_CASE("truth table of XOR") { checkGate("xor", xorRule); }
TEST_CASE("truth table of NAND") { checkGate("nand", [](Counts n) { return opposite(andRule(n)); }); }
TEST_CASE("truth table of NOR") { checkGate("nor", [](Counts n) { return opposite(orRule(n)); }); }
TEST_CASE("truth table of XNOR") { checkGate("xnor", [](Counts n) { return opposite(xorRule(n)); }); }

TEST_CASE("truth table of NOT and buffer") {
  CHECK(oneInput("not", L0) == L1);
  CHECK(oneInput("not", L1) == L0);
  CHECK(oneInput("not", LZ) == LX);
  CHECK(oneInput("not", LX) == LX);
  CHECK(oneInput("buffer", L0) == L0);
  CHECK(oneInput("buffer", L1) == L1);
  CHECK(oneInput("buffer", LZ) == LX);
  CHECK(oneInput("buffer", LX) == LX);
}

TEST_CASE("truth table of the tri-state buffer") {
  // Rows: data 0, 1, Z, X. Columns: enable 0, 1, Z, X.
  const Logic expected[4][4] = {
      {LZ, L0, LX, LX}, {LZ, L1, LX, LX}, {LZ, LX, LX, LX}, {LZ, LX, LX, LX}};
  for (int d = 0; d < 4; ++d)
    for (int e = 0; e < 4; ++e) {
      Circuit c;
      const NetId out = c.gate("tristate", {c.input(kAll[d]).net, c.input(kAll[e]).net});
      Simulator sim = c.simulator();
      settle(sim);
      CAPTURE(kAll[d], kAll[e]);
      CHECK(sim.net(out) == expected[d][e]);
    }
}

TEST_CASE("constants, LED and open inputs") {
  Circuit c;
  const NetId zero = c.net(), one = c.net();
  c.add("const0", {zero});
  c.add("const1", {one});
  const ComponentId led = c.add("led", {one});
  const ComponentId gate = c.add("and", {one, kNoNet, kNoNet});
  Simulator sim = c.simulator();
  settle(sim);
  CHECK(sim.net(zero) == L0);
  CHECK(sim.net(one) == L1);
  CHECK(sim.pin(led, 0) == L1);
  CHECK(sim.pin(gate, 1) == LZ);
  CHECK(sim.pin(gate, 2) == LX);
  CHECK_THROWS_AS(sim.pin(gate, 3), std::out_of_range);
}
