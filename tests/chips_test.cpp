// SPDX-License-Identifier: GPL-3.0-or-later
#include "circuit.h"

#include <map>
#include <random>
#include <set>

using namespace test;

namespace {

const Chip &chipOf(std::string_view id) {
  for (const Chip &chip : chips())
    if (chip.id == id) return chip;
  throw std::invalid_argument("no such chip");
}

// A chip on a test board: a switch on every input that is not left open.
struct Board {
  const Chip &chip;
  Circuit c;
  std::map<int, Circuit::Input> in;
  std::map<int, NetId> out;
  Simulator sim;

  explicit Board(std::string_view id, const std::set<int> &open = {}) : chip(chipOf(id)), sim(build(open)) {
    for (const auto &[number, input] : in)
      if (std::string_view(chip.pins[static_cast<std::size_t>(number) - 1].name) == "VCC") sim.setInput(input.id, L1);
    settle(sim);
  }

  Simulator build(const std::set<int> &open) {
    std::vector<NetId> nets(chip.pins.size());
    for (int number = 1; number <= static_cast<int>(chip.pins.size()); ++number) {
      const ChipPin &pin = chip.pins[static_cast<std::size_t>(number) - 1];
      NetId net = kNoNet;
      if (pin.output) net = out[number] = c.net();
      else if (!open.contains(number)) net = in.emplace(number, c.input()).first->second.net;
      nets[pin.index] = net;
    }
    c.add(chip.id, nets);
    return c.simulator();
  }
  // Changes the pins at the same time.
  void set(const std::map<int, Logic> &values) {
    for (const auto &[number, v] : values) sim.setInput(in.at(number).id, v);
    settle(sim);
  }
  // Pins as a number, the first one is the lowest bit.
  void number(const std::vector<int> &pins, unsigned value) {
    std::map<int, Logic> values;
    for (std::size_t i = 0; i < pins.size(); ++i) values[pins[i]] = fromBool((value >> i & 1) != 0);
    set(values);
  }
  std::string read(const std::vector<int> &pins) {
    std::string text;
    for (const int p : pins) text += "01ZX"[static_cast<int>(sim.net(out.at(p)))];
    return text;
  }
  void pulse(int clock, Logic active = L1) {
    set({{clock, active}});
    set({{clock, invert(active)}});
  }
};

std::string bits(unsigned number, int count) {
  std::string text;
  for (int i = 0; i < count; ++i) text += (number >> i & 1) != 0 ? '1' : '0';
  return text;
}

} // namespace

TEST_CASE("every chip has a complete package") {
  CHECK(chips().size() == 14);
  for (const Chip &chip : chips()) {
    CAPTURE(chip.id);
    const PinLayout layout = registry().get(chip.id).pins({});
    CHECK((chip.pins.size() == 14 || chip.pins.size() == 16));
    REQUIRE(layout.inputs + layout.outputs == chip.pins.size());
    std::set<std::uint32_t> indices;
    std::set<std::string> names;
    for (const ChipPin &pin : chip.pins) {
      indices.insert(pin.index);
      names.insert(std::string(pin.activeLow ? "/" : "") + pin.name);
      CHECK(pin.output == (pin.index >= layout.inputs));
    }
    CHECK(indices.size() == chip.pins.size());
    CHECK(names.size() == chip.pins.size());
    CHECK(names.contains("VCC"));
    CHECK(names.contains("GND"));
  }
}

TEST_CASE("gates in chips") {
  struct Case {
    const char *id;
    unsigned table; // bit n is the result for the inputs n
  };
  for (const Case &t : {Case{"7400", 0b0111}, {"7408", 0b1000}, {"7432", 0b1110}, {"7486", 0b0110}, {"7402", 0b0001}}) {
    CAPTURE(t.id);
    Board b(t.id);
    const bool nor = std::string_view(t.id) == "7402";
    const std::vector<int> in = nor ? std::vector{2, 3, 5, 6, 8, 9, 11, 12} : std::vector{1, 2, 4, 5, 9, 10, 12, 13};
    const std::vector<int> out = nor ? std::vector{1, 4, 10, 13} : std::vector{3, 6, 8, 11};
    int wrong = 0;
    for (unsigned n = 0; n < 256; ++n) { // all four gates at once
      b.number(in, n);
      std::string expected;
      for (int g = 0; g < 4; ++g) expected += (t.table >> (n >> 2 * g & 3) & 1) != 0 ? '1' : '0';
      wrong += b.read(out) != expected;
    }
    CHECK(wrong == 0);
  }
  Board inverter("7404");
  for (unsigned n = 0; n < 64; ++n) {
    inverter.number({1, 3, 5, 9, 11, 13}, n);
    CHECK(inverter.read({2, 4, 6, 8, 10, 12}) == bits(~n, 6));
  }
}

TEST_CASE("chips need the right supply, or none") {
  Board b("7400");
  b.number({1, 2}, 1);
  CHECK(b.read({3}) == "1");
  b.set({{14, L0}});
  CHECK(b.read({3, 6, 8, 11}) == "XXXX");
  b.set({{14, L1}});
  CHECK(b.read({3}) == "1");
  b.set({{7, L1}});
  CHECK(b.read({3}) == "X");
  Board open("7400", {7, 14});
  open.number({1, 2}, 3);
  CHECK(open.read({3}) == "0");

  // Without power a flip-flop forgets.
  Board memory("7474", {1, 4});
  memory.set({{2, L1}});
  memory.pulse(3);
  CHECK(memory.read({5, 6}) == "10");
  memory.pulse(14, L0);
  CHECK(memory.read({5, 6}) == "XX");
}

TEST_CASE("7474") {
  struct Half {
    int clear, d, clock, preset, q, notQ;
  };
  for (const Half &h : {Half{1, 2, 3, 4, 5, 6}, Half{13, 12, 11, 10, 9, 8}}) {
    Board b("7474");
    const std::vector<int> q{h.q, h.notQ};
    b.set({{h.clear, L1}, {h.preset, L1}});
    CHECK(b.read(q) == "XX");
    b.set({{h.d, L1}});
    b.set({{h.clock, L1}});
    CHECK(b.read(q) == "10");
    b.set({{h.d, L0}});
    b.set({{h.clock, L0}});
    CHECK(b.read(q) == "10");
    b.set({{h.clock, L1}});
    CHECK(b.read(q) == "01");
    b.pulse(h.preset, L0);
    CHECK(b.read(q) == "10");
    b.pulse(h.clear, L0);
    CHECK(b.read(q) == "01");
    b.set({{h.clear, L0}, {h.preset, L0}});
    CHECK(b.read(q) == "11"); // as in the data sheet
    b.set({{h.preset, L1}});
    CHECK(b.read(q) == "01");
    b.set({{h.preset, L0}});
    b.set({{h.clear, L1}, {h.preset, L1}});
    CHECK(b.read(q) == "XX"); // nobody knows which one was faster
  }
}

TEST_CASE("7476") {
  struct Half {
    int clock, preset, clear, j, k, q, notQ;
  };
  for (const Half &h : {Half{1, 2, 3, 4, 16, 15, 14}, Half{6, 7, 8, 9, 12, 11, 10}}) {
    Board b("7476");
    const std::vector<int> q{h.q, h.notQ};
    b.set({{h.preset, L1}, {h.clear, L1}});
    b.pulse(h.clear, L0);
    CHECK(b.read(q) == "01");
    b.set({{h.j, L1}, {h.k, L1}});
    b.set({{h.clock, L1}});
    CHECK(b.read(q) == "01"); // not on the rising edge
    b.set({{h.clock, L0}});
    CHECK(b.read(q) == "10");
    b.pulse(h.clock);
    CHECK(b.read(q) == "01");
    b.set({{h.k, L0}});
    b.pulse(h.clock);
    b.pulse(h.clock);
    CHECK(b.read(q) == "10");
    b.set({{h.j, L0}});
    b.pulse(h.clock);
    CHECK(b.read(q) == "10");
    b.set({{h.k, L1}});
    b.pulse(h.clock);
    CHECK(b.read(q) == "01");
    b.pulse(h.preset, L0);
    CHECK(b.read(q) == "10");
  }
}

TEST_CASE("74138") {
  Board b("74138");
  const std::vector<int> out{15, 14, 13, 12, 11, 10, 9, 7};
  for (unsigned n = 0; n < 64; ++n) {
    b.number({1, 2, 3, 4, 5, 6}, n);
    const bool enabled = n >> 3 == 0b100; // G1 high, both G2 low
    CHECK(b.read(out) == bits(enabled ? ~(1u << (n & 7)) : ~0u, 8));
  }
  Board open("74138", {4, 5, 6, 8, 16});
  open.number({1, 2, 3}, 5);
  CHECK(open.read(out) == "11111011");
}

TEST_CASE("74153") {
  Board b("74153");
  const std::vector<int> first{6, 5, 4, 3}, second{10, 11, 12, 13};
  for (unsigned select = 0; select < 4; ++select)
    for (unsigned n = 0; n < 16; ++n) {
      b.number({14, 2}, select);
      b.number(first, n);
      b.number(second, ~n);
      b.set({{1, L0}, {15, L0}});
      const bool value = (n >> select & 1) != 0;
      CHECK(b.read({7, 9}) == (value ? "10" : "01"));
      b.set({{1, L1}});
      CHECK(b.read({7, 9}) == (value ? "00" : "01"));
    }
}

TEST_CASE("7447") {
  // Lit segments a to g from the function table of the data sheet.
  const char *const lit[16] = {"1111110", "0110000", "1101101", "1111001", "0110011", "1011011", "0011111", "1110000",
                               "1111111", "1110011", "0001101", "0011001", "0100011", "1001011", "0001111", "0000000"};
  const std::vector<int> digit{7, 1, 2, 6}, out{13, 12, 11, 10, 9, 15, 14};
  Board b("7447");
  const auto shown = [&] { // the outputs are 0 for a lit segment
    std::string text = b.read(out);
    for (char &v : text) v = v == '0' ? '1' : v == '1' ? '0' : v;
    return text;
  };
  b.set({{3, L1}, {4, L1}, {5, L1}});
  for (unsigned n = 0; n < 16; ++n) {
    b.number(digit, n);
    b.set({{5, L1}});
    CHECK(shown() == lit[n]);
    b.set({{5, L0}}); // hides only zero
    CHECK(shown() == (n == 0 ? "0000000" : lit[n]));
    b.set({{3, L0}});
    CHECK(shown() == "1111111"); // lamp test
    b.set({{4, L0}});
    CHECK(shown() == "0000000"); // blanking is stronger
    b.set({{3, L1}, {4, L1}});
  }
  Board open("7447", {3, 4, 5, 8, 16});
  open.number(digit, 0);
  CHECK(open.read(out) == "0000001");
}

TEST_CASE("74161") {
  const std::vector<int> q{14, 13, 12, 11, 15}, data{3, 4, 5, 6};
  Board b("74161");
  CHECK(b.read(q) == "00000"); // cleared without a clock
  b.set({{1, L1}, {9, L1}, {7, L1}, {10, L1}});
  for (unsigned n = 1; n < 36; ++n) {
    b.pulse(2);
    CHECK(b.read(q) == bits(n % 16, 4) + (n % 16 == 15 ? "1" : "0"));
  }
  b.number(data, 14);
  b.set({{9, L0}});
  CHECK(b.read(q) == "11000"); // 35 = 2 * 16 + 3; loads on the clock
  b.set({{7, L0}});
  b.pulse(2);
  CHECK(b.read(q) == "01110"); // also while counting is disabled
  b.set({{9, L1}, {7, L1}});
  b.pulse(2);
  CHECK(b.read(q) == "11111");
  b.set({{7, L0}});
  b.pulse(2);
  CHECK(b.read(q) == "11111"); // ENP stops the counting, not RCO
  b.set({{10, L0}});
  CHECK(b.read(q) == "11110"); // ENT stops both
}

TEST_CASE("chips with memory start unknown") {
  CHECK(Board("74161", {1, 9}).read({14, 13, 12, 11, 15}) == "XXXX0"); // ENT is 0
  CHECK(Board("74164", {9}).read({3, 4, 5, 6, 10, 11, 12, 13}) == "XXXXXXXX");
  CHECK(Board("74193", {11, 14}).read({3, 2, 6, 7}) == "XXXX");
  CHECK(Board("7476", {2, 3}).read({15, 14}) == "XX");
}

TEST_CASE("74164") {
  const std::vector<int> q{3, 4, 5, 6, 10, 11, 12, 13};
  Board b("74164");
  b.set({{9, L0}});
  b.set({{9, L1}});
  CHECK(b.read(q) == "00000000");
  unsigned expected = 0;
  std::mt19937 rng(1);
  for (int i = 0; i < 40; ++i) {
    const unsigned n = rng() % 4;
    b.number({1, 2}, n);
    b.pulse(8);
    expected = (expected << 1 | (n == 3)) & 255;
    CHECK(b.read(q) == bits(expected, 8));
  }
}

TEST_CASE("74193") {
  const std::vector<int> q{3, 2, 6, 7}, data{15, 1, 10, 9}, carries{12, 13};
  Board b("74193");
  b.set({{4, L1}, {5, L1}, {11, L1}});
  b.pulse(14); // clear is active high
  CHECK(b.read(q) == "0000");
  unsigned value = 0;
  for (int i = 0; i < 80; ++i) {
    const bool up = i < 20 || (i >= 45 && i % 3 != 0);
    const int clock = up ? 5 : 4;
    b.set({{clock, L0}});
    // A carry or borrow is low while its clock is.
    CHECK(b.read(carries) == std::string(up && value == 15 ? "0" : "1") + (!up && value == 0 ? "0" : "1"));
    CHECK(b.read(q) == bits(value, 4));
    b.set({{clock, L1}});
    value = (value + (up ? 1 : 15)) % 16;
    CHECK(b.read(q) == bits(value, 4));
    CHECK(b.read(carries) == "11");
  }
  b.number(data, 9);
  CHECK(b.read(q) == bits(value, 4));
  b.set({{11, L0}}); // loads without a clock
  CHECK(b.read(q) == bits(9, 4));
  b.set({{14, L1}});
  CHECK(b.read(q) == "0000"); // clear is stronger
}

TEST_CASE("two 74193 in a row count to 255 and back") {
  Circuit c;
  const auto up = c.input(L1), down = c.input(L1), clear = c.input(L1);
  std::vector<NetId> q;
  NetId upNet = up.net, downNet = down.net;
  for (int k = 0; k < 2; ++k) {
    std::map<int, NetId> at{{5, upNet}, {4, downNet}, {14, clear.net}};
    for (const int number : {3, 2, 6, 7}) q.push_back(at[number] = c.net());
    upNet = at[12] = c.net();
    downNet = at[13] = c.net();
    std::vector<NetId> nets(16);
    for (int number = 1; number <= 16; ++number)
      nets[chipOf("74193").pins[static_cast<std::size_t>(number) - 1].index] = at.contains(number) ? at[number] : kNoNet;
    c.add("74193", nets);
  }
  Simulator sim = c.simulator();
  settle(sim);
  sim.setInput(clear.id, L0);
  settle(sim);
  int wrong = 0;
  for (int i = 1; i <= 600; ++i) {
    const ComponentId clock = i <= 300 ? up.id : down.id;
    sim.setInput(clock, L0);
    settle(sim);
    sim.setInput(clock, L1);
    settle(sim);
    const unsigned value = static_cast<unsigned>(i <= 300 ? i : 600 - i) & 255;
    for (std::size_t bit = 0; bit < 8; ++bit) wrong += sim.net(q[bit]) != fromBool((value >> bit & 1) != 0);
  }
  CHECK(wrong == 0);
}

// X must stand for every possible value, as for the other components.
TEST_CASE("unknown inputs of chips never give a wrong known value") {
  int known = 0, unknown = 0;
  for (const Chip &chip : chips()) {
    std::vector<int> inputs, outputs;
    std::set<int> rare; // clear, preset, load and so on: seldom active
    for (std::size_t i = 0; i < chip.pins.size(); ++i) {
      const std::string_view name = chip.pins[i].name;
      if (name == "VCC" || name == "GND") continue;
      (chip.pins[i].output ? outputs : inputs).push_back(static_cast<int>(i) + 1);
      if (chip.pins[i].activeLow || name == "CLR") rare.insert(static_cast<int>(i) + 1);
    }
    int wrong = 0;
    for (std::uint32_t seed = 0; seed < 60; ++seed) {
      std::mt19937 rng(seed);
      std::vector<std::map<int, Logic>> plan(8);
      std::vector<Logic *> open;
      for (std::size_t s = 0; s < plan.size(); ++s)
        for (const int number : inputs) {
          const ChipPin &pin = chip.pins[static_cast<std::size_t>(number) - 1];
          bool value = rng() % 2 == 0;
          if (rare.contains(number)) value = (s > 0 && rng() % 5 != 0) == pin.activeLow;
          plan[s][number] = fromBool(value);
          if (s > 1 && open.size() < 4 && rng() % 12 == 0) open.push_back(&plan[s][number]);
        }
      const auto run = [&] {
        Board b(chip.id);
        std::string all;
        for (const auto &step : plan) {
          b.set(step);
          all += b.read(outputs);
        }
        return all;
      };
      for (Logic *v : open) *v = LX;
      const std::string result = run();
      for (std::uint32_t choice = 0; choice < 1u << open.size(); ++choice) {
        for (std::size_t k = 0; k < open.size(); ++k) *open[k] = fromBool((choice >> k & 1) != 0);
        const std::string exact = run();
        for (std::size_t i = 0; i < exact.size(); ++i) wrong += result[i] != 'X' && result[i] != exact[i];
      }
      for (const char v : result) ++(v == 'X' ? unknown : known);
    }
    CAPTURE(chip.id);
    CHECK(wrong == 0);
  }
  CHECK(known > 10'000);
  CHECK(unknown > 1000);
}
