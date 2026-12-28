// SPDX-License-Identifier: GPL-3.0-or-later
#include "board.h"

#include <bit>
#include <random>

using namespace test;

TEST_CASE("every chip has a complete package") {
  CHECK(chips().size() == 184);
  for (const Chip &chip : chips()) {
    CAPTURE(chip.id);
    const PinLayout layout = registry().get(chip.id).pins({});
    CHECK((chip.pins.size() == 14 || chip.pins.size() == 16 || chip.pins.size() == 20 || chip.pins.size() == 24));
    REQUIRE(layout.pins() == chip.pins.size());
    std::set<std::uint32_t> indices;
    std::set<std::string> names;
    std::size_t unused = 0, plus = 0, ground = 0;
    for (const ChipPin &pin : chip.pins) {
      indices.insert(pin.index);
      names.insert(std::string(pin.activeLow ? "/" : "") + pin.name);
      unused += std::string_view(pin.name) == "NC";
      plus += isPlus(pin.name);
      ground += isGround(pin.name);
      CHECK(pin.output == (pin.index >= layout.inputs));
    }
    CHECK(indices.size() == chip.pins.size());
    CHECK(names.size() == chip.pins.size() - unused + (unused > 0));
    CHECK(plus == 1);
    CHECK(ground == 1);
  }
}

TEST_CASE("gates in chips") {
  struct Case {
    const char *id;
    std::vector<int> in, out; // the inputs of the first gate first
    bool (*result)(int ones, int count);
    char high = '1'; // Z for an open collector
  };
  const auto nandGate = [](int ones, int count) { return ones < count; };
  const auto andGate = [](int ones, int count) { return ones == count; };
  const auto norGate = [](int ones, int) { return ones == 0; };
  const auto orGate = [](int ones, int) { return ones > 0; };
  const auto xorGate = [](int ones, int) { return ones % 2 == 1; };
  const auto xnorGate = [](int ones, int) { return ones % 2 == 0; };
  const std::vector<int> quad{1, 2, 4, 5, 9, 10, 12, 13}, quadOut{3, 6, 8, 11};
  const std::vector<int> triple{1, 2, 13, 3, 4, 5, 9, 10, 11}, tripleOut{12, 6, 8};
  const std::vector<int> cmos{1, 2, 5, 6, 8, 9, 12, 13}, cmosOut{3, 4, 10, 11};
  const std::vector<int> nor{2, 3, 5, 6, 8, 9, 11, 12}, norOut{1, 4, 10, 13};
  const std::vector<int> three{1, 2, 8, 3, 4, 5, 11, 12, 13}, threeOut{9, 6, 10};
  const std::vector<int> four{2, 3, 4, 5, 9, 10, 11, 12}, fourOut{1, 13};
  const std::vector<int> hex{1, 3, 5, 9, 11, 13}, hexOut{2, 4, 6, 8, 10, 12};
  const Case cases[] = {
      {"7400", quad, quadOut, nandGate}, {"7408", quad, quadOut, andGate}, {"7432", quad, quadOut, orGate}, {"7486", quad, quadOut, xorGate},
      {"7402", {2, 3, 5, 6, 8, 9, 11, 12}, {1, 4, 10, 13}, norGate},
      {"7410", triple, tripleOut, nandGate}, {"7411", triple, tripleOut, andGate}, {"7427", triple, tripleOut, norGate},
      {"7420", {1, 2, 4, 5, 9, 10, 12, 13}, {6, 8}, nandGate}, {"7430", {1, 2, 3, 4, 5, 6, 11, 12}, {8}, nandGate},
      {"4001", cmos, cmosOut, norGate}, {"4011", cmos, cmosOut, nandGate}, {"4070", cmos, cmosOut, xorGate},
      {"4071", cmos, cmosOut, orGate}, {"4077", cmos, cmosOut, xnorGate}, {"4081", cmos, cmosOut, andGate},
      {"7404", hex, hexOut, nandGate}, {"4069", hex, hexOut, nandGate},
      {"7401", nor, norOut, nandGate, 'Z'}, {"7433", nor, norOut, norGate, 'Z'}, {"7428", nor, norOut, norGate},
      {"7403", quad, quadOut, nandGate, 'Z'}, {"7426", quad, quadOut, nandGate, 'Z'}, {"7438", quad, quadOut, nandGate, 'Z'},
      {"7409", quad, quadOut, andGate, 'Z'}, {"74136", quad, quadOut, xorGate, 'Z'}, {"7437", quad, quadOut, nandGate},
      {"7405", hex, hexOut, nandGate, 'Z'}, {"7406", hex, hexOut, nandGate, 'Z'}, {"7416", hex, hexOut, nandGate, 'Z'},
      {"7407", hex, hexOut, andGate, 'Z'}, {"7417", hex, hexOut, andGate, 'Z'}, {"7414", hex, hexOut, nandGate},
      {"7412", triple, tripleOut, nandGate, 'Z'}, {"7415", triple, tripleOut, andGate, 'Z'},
      {"7413", quad, {6, 8}, nandGate}, {"7440", quad, {6, 8}, nandGate}, {"7421", quad, {6, 8}, andGate}, {"7422", quad, {6, 8}, nandGate, 'Z'},
      {"74133", {1, 2, 3, 4, 5, 6, 7, 10, 11, 12, 13, 14, 15}, {9}, nandGate}, {"74266", cmos, cmosOut, xnorGate, 'Z'},
      {"4030", cmos, cmosOut, xorGate}, {"4093", cmos, cmosOut, nandGate},
      {"4002", four, fourOut, norGate}, {"4012", four, fourOut, nandGate}, {"4072", four, fourOut, orGate}, {"4082", four, fourOut, andGate},
      {"4023", three, threeOut, nandGate}, {"4025", three, threeOut, norGate}, {"4073", three, threeOut, andGate}, {"4075", three, threeOut, orGate},
      {"4049", {3, 5, 7, 9, 11, 14}, {2, 4, 6, 10, 12, 15}, nandGate}, {"4050", {3, 5, 7, 9, 11, 14}, {2, 4, 6, 10, 12, 15}, andGate},
      {"4068", {2, 3, 4, 5, 9, 10, 11, 12}, {13}, nandGate}, {"4068", {2, 3, 4, 5, 9, 10, 11, 12}, {1}, andGate},
      {"4078", {2, 3, 4, 5, 9, 10, 11, 12}, {13}, norGate}, {"4078", {2, 3, 4, 5, 9, 10, 11, 12}, {1}, orGate},
      {"4000", {3, 4, 5, 11, 12, 13}, {6, 10}, norGate}, {"4000", {8}, {9}, nandGate},
      {"4041", {3, 6, 10, 13}, {1, 4, 8, 11}, andGate}, {"4041", {3, 6, 10, 13}, {2, 5, 9, 12}, nandGate},
  };
  for (const Case &t : cases) {
    CAPTURE(t.id);
    Board b(t.id);
    const std::size_t perGate = t.in.size() / t.out.size();
    int wrong = 0;
    for (unsigned n = 0; n < 1u << t.in.size(); ++n) { // all gates at once
      b.number(t.in, n);
      std::string expected;
      for (std::size_t g = 0; g < t.out.size(); ++g) {
        int ones = 0;
        for (std::size_t i = 0; i < perGate; ++i) ones += static_cast<int>(n >> (g * perGate + i) & 1);
        expected += t.result(ones, static_cast<int>(perGate)) ? t.high : '0';
      }
      wrong += b.read(t.out) != expected;
    }
    CHECK(wrong == 0);
  }
}

TEST_CASE("three-state buffers in chips") {
  struct Part {
    int enable, a, y;
  };
  const auto check = [](const char *id, const std::vector<Part> &parts) {
    Board b(id);
    for (const Part &part : parts) {
      CAPTURE(id, part.y);
      b.set({{part.enable, L0}, {part.a, L1}});
      CHECK(b.read({part.y}) == "1");
      b.set({{part.a, L0}});
      CHECK(b.read({part.y}) == "0");
      b.set({{part.enable, L1}});
      CHECK(b.read({part.y}) == "Z");
      b.set({{part.a, L1}});
      CHECK(b.read({part.y}) == "Z");
    }
  };
  check("74125", {{1, 2, 3}, {4, 5, 6}, {10, 9, 8}, {13, 12, 11}});
  check("74244", {{1, 2, 18}, {1, 4, 16}, {1, 6, 14}, {1, 8, 12}, {19, 11, 9}, {19, 13, 7}, {19, 15, 5}, {19, 17, 3}});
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

TEST_CASE("74112, 4013 and 4027") {
  struct Half {
    const char *id;
    int clock, set, reset, j, k, q, notQ;
    bool falling, activeLow;
  };
  const Half halves[] = {
      {"74112", 1, 4, 15, 3, 2, 5, 6, true, true},       {"74112", 13, 10, 14, 11, 12, 9, 7, true, true},
      {"4013", 3, 6, 4, 5, 0, 1, 2, false, false},       {"4013", 11, 8, 10, 9, 0, 13, 12, false, false},
      {"4027", 13, 9, 12, 10, 11, 15, 14, false, false}, {"4027", 3, 7, 4, 6, 5, 1, 2, false, false},
  };
  for (const Half &h : halves) {
    CAPTURE(h.id, h.clock);
    Board b(h.id);
    const Logic on = fromBool(!h.activeLow);
    const std::vector<int> out{h.q, h.notQ};
    b.set({{h.set, invert(on)}, {h.reset, invert(on)}, {h.clock, fromBool(h.falling)}});
    b.pulse(h.set, on);
    CHECK(b.read(out) == "10");
    b.pulse(h.reset, on);
    CHECK(b.read(out) == "01");
    bool q = false;
    std::mt19937 rng(7);
    int wrong = 0;
    for (int i = 0; i < 60; ++i) {
      const bool j = rng() % 2 != 0, k = rng() % 2 != 0;
      b.set({{h.j, fromBool(j)}});
      if (h.k != 0) b.set({{h.k, fromBool(k)}});
      b.set({{h.clock, fromBool(!h.falling)}}); // the active edge
      q = h.k == 0 ? j : (q ? !k : j);
      wrong += b.read(out) != (q ? "10" : "01");
      b.set({{h.j, fromBool(!j)}});
      b.set({{h.clock, fromBool(h.falling)}});
      wrong += b.read(out) != (q ? "10" : "01");
    }
    CHECK(wrong == 0);
    b.set({{h.set, on}, {h.reset, on}});
    CHECK(b.read(out) == "11");
  }
}

TEST_CASE("registers in chips") {
  struct Case {
    const char *id;
    int clock;
    std::vector<int> d, q;
  };
  const std::vector<int> d{3, 4, 7, 8, 13, 14, 17, 18}, q{2, 5, 6, 9, 12, 15, 16, 19};
  for (const Case &t : {Case{"74174", 9, {3, 4, 6, 11, 13, 14}, {2, 5, 7, 10, 12, 15}}, Case{"74175", 9, {4, 5, 12, 13}, {2, 7, 10, 15}},
                        Case{"74273", 11, d, q}}) {
    CAPTURE(t.id);
    const int count = static_cast<int>(t.d.size());
    Board b(t.id);
    b.set({{1, L1}});
    for (const unsigned n : {0xA5u, 0x5Au, 0xFFu}) {
      b.number(t.d, n);
      b.pulse(t.clock);
      CHECK(b.read(t.q) == bits(n, count));
      b.number(t.d, ~n);
      CHECK(b.read(t.q) == bits(n, count));
    }
    if (count == 4) CHECK(b.read({3, 6, 11, 14}) == "0000");
    b.set({{1, L0}}); // needs no clock
    CHECK(b.read(t.q) == bits(0, count));
  }
  Board flipFlops("74374"), latch("74373");
  for (Board *b : {&flipFlops, &latch}) {
    b->number(d, 0x3C);
    b->set({{11, L1}});
    CHECK(b->read(q) == bits(0x3C, 8));
    b->number(d, 0x81);
    CHECK(b->read(q) == bits(b == &latch ? 0x81 : 0x3C, 8)); // the latch is open
    b->set({{11, L0}});
    b->number(d, 0xFF);
    CHECK(b->read(q) == bits(b == &latch ? 0x81 : 0x3C, 8));
    b->set({{1, L1}});
    CHECK(b->read(q) == "ZZZZZZZZ");
    b->pulse(11); // also stores while the outputs are off
    b->set({{1, L0}});
    CHECK(b->read(q) == "11111111");
  }
}

TEST_CASE("74165, 74194 and 74595") {
  Board out("74165");
  const std::vector<int> data{11, 12, 13, 14, 3, 4, 5, 6}; // A to H
  out.set({{1, L1}});
  out.number(data, 0b10110010);
  out.pulse(1, L0);
  std::string sent;
  out.set({{10, L1}});
  for (int i = 0; i < 10; ++i) {
    sent += out.read({9});
    CHECK(out.read({7}) != out.read({9}));
    out.pulse(2);
  }
  CHECK(sent == "1011001011"); // H first, then the serial input
  out.pulse(1, L0);
  CHECK(out.read({9}) == "1");
  out.set({{2, L1}}); // shifts once
  CHECK(out.read({9}) == "0");
  out.set({{15, L1}}); // clock inhibit, allowed while the clock is high
  out.set({{2, L0}});
  out.pulse(2);
  CHECK(out.read({9}) == "0");
  out.set({{15, L0}}); // a rise of either one shifts
  out.set({{15, L1}});
  CHECK(out.read({9}) == "1");

  Board shift("74194");
  const std::vector<int> q{15, 14, 13, 12};
  CHECK(shift.read(q) == "0000");
  shift.set({{1, L1}});
  unsigned value = 0;
  std::mt19937 rng(3);
  int wrong = 0;
  for (int i = 0; i < 200; ++i) {
    const unsigned load = rng() % 16, mode = rng() % 4, right = rng() % 2, left = rng() % 2;
    shift.number({3, 4, 5, 6}, load);
    shift.number({9, 10, 2, 7}, mode | right << 2 | left << 3);
    shift.pulse(11);
    if (mode == 3) value = load;
    else if (mode == 1) value = (value << 1 | right) & 15; // towards QD
    else if (mode == 2) value = value >> 1 | left << 3;
    wrong += shift.read(q) != bits(value, 4);
  }
  CHECK(wrong == 0);

  Board store("74595");
  const std::vector<int> stored{15, 1, 2, 3, 4, 5, 6, 7};
  store.set({{10, L1}});
  for (int bit = 7; bit >= 0; --bit) {
    store.set({{14, fromBool((0xB1 >> bit & 1) != 0)}});
    store.pulse(11);
    CHECK(store.read(stored) == "XXXXXXXX");
  }
  store.pulse(12);
  CHECK(store.read(stored) == bits(0xB1, 8));
  CHECK(store.read({9}) == "1");
  store.set({{14, L0}});
  store.set({{11, L1}, {12, L1}}); // together: the storage is one step behind
  CHECK(store.read(stored) == bits(0xB1, 8));
  store.set({{12, L0}});
  store.pulse(12);
  CHECK(store.read(stored) == bits(0x62, 8));
  store.pulse(10, L0); // clears only the shift register
  CHECK(store.read(stored) == bits(0x62, 8));
  store.pulse(12);
  CHECK(store.read(stored) == bits(0, 8));
  store.set({{13, L1}});
  CHECK(store.read(stored) == "ZZZZZZZZ");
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

TEST_CASE("74139 and 7442") {
  Board b("74139");
  for (unsigned n = 0; n < 8; ++n) {
    b.number({2, 3, 1}, n);
    b.number({14, 13, 15}, n ^ 1);
    CHECK(b.read({4, 5, 6, 7}) == bits(n < 4 ? ~(1u << n) : ~0u, 4));
    CHECK(b.read({12, 11, 10, 9}) == bits(n < 4 ? ~(1u << (n ^ 1)) : ~0u, 4));
  }
  Board decimal("7442");
  for (unsigned n = 0; n < 16; ++n) {
    decimal.number({15, 14, 13, 12}, n);
    CHECK(decimal.read({1, 2, 3, 4, 5, 6, 7, 9, 10, 11}) == bits(~(1u << n), 10)); // nothing above 9
  }
}

TEST_CASE("74151 and 74157") {
  Board b("74151");
  for (unsigned select = 0; select < 8; ++select)
    for (const unsigned data : {0x5Au, 0xA5u, 1u << select, ~(1u << select)}) {
      b.number({4, 3, 2, 1, 15, 14, 13, 12}, data);
      b.number({11, 10, 9, 7}, select);
      CHECK(b.read({5, 6}) == ((data >> select & 1) != 0 ? "10" : "01"));
      b.set({{7, L1}});
      CHECK(b.read({5, 6}) == "01");
    }
  Board quad("74157");
  for (unsigned n = 0; n < 256; ++n) {
    quad.number({2, 5, 11, 14, 3, 6, 10, 13}, n);
    quad.set({{1, L0}});
    CHECK(quad.read({4, 7, 9, 12}) == bits(n, 4));
    quad.set({{1, L1}});
    CHECK(quad.read({4, 7, 9, 12}) == bits(n >> 4, 4));
  }
  quad.set({{15, L1}});
  CHECK(quad.read({4, 7, 9, 12}) == "0000");
}

TEST_CASE("74147 and 74148") {
  Board ten("74147");
  int wrong = 0;
  for (unsigned n = 0; n < 512; ++n) { // a set bit is an active input, 1 to 9
    ten.number({11, 12, 13, 1, 2, 3, 4, 5, 10}, ~n);
    wrong += ten.read({9, 7, 6, 14}) != bits(~static_cast<unsigned>(std::bit_width(n)), 4);
  }
  Board eight("74148");
  const std::vector<int> in{10, 11, 12, 13, 1, 2, 3, 4}, out{9, 7, 6, 14, 15}; // A0 to A2, GS, EO
  for (unsigned n = 0; n < 256; ++n) {
    eight.number(in, ~n);
    const unsigned highest = n == 0 ? 0 : static_cast<unsigned>(std::bit_width(n)) - 1;
    wrong += eight.read(out) != bits(~highest, 3) + (n == 0 ? "10" : "01");
  }
  CHECK(wrong == 0);
  eight.set({{5, L1}});
  CHECK(eight.read(out) == "11111");
}

TEST_CASE("7483 and 74283") {
  struct Case {
    const char *id;
    std::vector<int> in, out; // A, B and carry; sum and carry
  };
  for (const Case &t : {Case{"7483", {10, 8, 3, 1, 11, 7, 4, 16, 13}, {9, 6, 2, 15, 14}}, Case{"74283", {5, 3, 14, 12, 6, 2, 15, 11, 7}, {4, 1, 13, 10, 9}}}) {
    Board b(t.id);
    int wrong = 0;
    for (unsigned n = 0; n < 512; ++n) {
      b.number(t.in, n);
      wrong += b.read(t.out) != bits((n & 15) + (n >> 4 & 15) + (n >> 8), 5);
    }
    CHECK(wrong == 0);
  }
}

TEST_CASE("7485") {
  Board b("7485");
  const std::vector<int> out{5, 6, 7}; // greater, equal, less
  int wrong = 0;
  for (unsigned n = 0; n < 256; ++n) {
    b.number({10, 12, 13, 15, 9, 11, 14, 1}, n);
    const unsigned x = n & 15, y = n >> 4;
    b.number({4, 3, 2}, 0b010);
    wrong += b.read(out) != (x > y ? "100" : x == y ? "010" : "001");
    b.number({4, 3, 2}, 0b001);
    wrong += b.read(out) != (x >= y ? "100" : "001");
    b.number({4, 3, 2}, 0b100);
    wrong += b.read(out) != (x > y ? "100" : "001");
  }
  CHECK(wrong == 0);
  b.number({10, 12, 13, 15, 9, 11, 14, 1}, 0x55);
  b.number({4, 3, 2}, 0b101); // the odd rows of the function table
  CHECK(b.read(out) == "000");
  b.number({4, 3, 2}, 0b000);
  CHECK(b.read(out) == "101");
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

TEST_CASE("7448 and 4511") {
  const char *const lit[16] = {"1111110", "0110000", "1101101", "1111001", "0110011", "1011011", "0011111", "1110000",
                               "1111111", "1110011", "0001101", "0011001", "0100011", "1001011", "0001111", "0000000"};
  const std::vector<int> digit{7, 1, 2, 6}, out{13, 12, 11, 10, 9, 15, 14};
  Board ttl("7448"), cmos("4511");
  ttl.set({{3, L1}, {4, L1}, {5, L1}});
  cmos.set({{3, L1}, {4, L1}});
  for (unsigned n = 0; n < 16; ++n) {
    ttl.number(digit, n);
    CHECK(ttl.read(out) == lit[n]);
    cmos.number(digit, n);
    CHECK(cmos.read(out) == (n < 10 ? lit[n] : "0000000"));
  }
  cmos.number(digit, 5);
  cmos.set({{5, L1}}); // holds the 5
  cmos.number(digit, 2);
  CHECK(cmos.read(out) == lit[5]);
  cmos.set({{4, L0}});
  CHECK(cmos.read(out) == "0000000");
  cmos.set({{3, L0}});
  CHECK(cmos.read(out) == "1111111"); // the lamp test is stronger here
  cmos.set({{3, L1}, {4, L1}, {5, L0}});
  CHECK(cmos.read(out) == lit[2]);
}

TEST_CASE("74160, 74162 and 74163") {
  const std::vector<int> q{14, 13, 12, 11, 15};
  for (const char *id : {"74160", "74162", "74163"}) {
    CAPTURE(id);
    const unsigned size = std::string_view(id) == "74163" ? 16 : 10;
    const bool withClock = std::string_view(id) != "74160";
    Board b(id);
    if (withClock) {
      CHECK(b.read(q) == "XXXX0"); // clear is on, but there was no clock
      b.pulse(2);
    }
    CHECK(b.read(q) == "00000");
    b.set({{1, L1}, {9, L1}, {7, L1}, {10, L1}});
    for (unsigned n = 1; n < 40; ++n) {
      b.pulse(2);
      CHECK(b.read(q) == bits(n % size, 4) + (n % size == size - 1 ? "1" : "0"));
    }
    b.number({3, 4, 5, 6}, 6);
    b.set({{9, L0}});
    b.pulse(2);
    CHECK(b.read(q) == "01100");
    b.set({{1, L0}});
    CHECK(b.read(q) == (withClock ? "01100" : "00000"));
    b.pulse(2);
    CHECK(b.read(q) == "00000"); // clear is stronger than load
  }
}

TEST_CASE("74190 and 74191") {
  for (const char *id : {"74190", "74191"}) {
    CAPTURE(id);
    const unsigned size = std::string_view(id) == "74190" ? 10 : 16;
    const std::vector<int> q{3, 2, 6, 7}, ends{12, 13}; // max/min and ripple clock
    Board b(id);
    b.set({{14, L1}}); // load is on, with 0
    CHECK(b.read(q) == "0000");
    b.set({{11, L1}});
    unsigned value = 0;
    for (int i = 0; i < 90; ++i) {
      const bool down = i >= 35 && i % 7 != 0;
      b.set({{5, fromBool(down)}});
      const bool end = value == (down ? 0 : size - 1);
      CHECK(b.read(ends) == (end ? "11" : "01"));
      b.set({{14, L0}});
      CHECK(b.read(ends) == (end ? "10" : "01"));
      b.set({{14, L1}});
      value = (value + (down ? size - 1 : 1)) % size;
      CHECK(b.read(q) == bits(value, 4));
    }
    b.set({{4, L1}});
    b.pulse(14, L0);
    CHECK(b.read(q) == bits(value, 4));
    b.number({15, 1, 10, 9}, 7);
    b.set({{11, L0}}); // needs no clock
    CHECK(b.read(q) == bits(7, 4));
  }
}

TEST_CASE("74192") {
  Board b("74192");
  const std::vector<int> q{3, 2, 6, 7}, carries{12, 13};
  b.set({{4, L1}, {5, L1}, {11, L1}});
  b.pulse(14);
  unsigned value = 0;
  for (int i = 0; i < 60; ++i) {
    const bool up = i < 25;
    b.set({{up ? 5 : 4, L0}});
    CHECK(b.read(carries) == std::string(up && value == 9 ? "0" : "1") + (!up && value == 0 ? "0" : "1"));
    b.set({{up ? 5 : 4, L1}});
    value = (value + (up ? 1 : 9)) % 10;
    CHECK(b.read(q) == bits(value, 4));
  }
}

TEST_CASE("7490 and 7493") {
  const std::vector<int> q{12, 9, 8, 11};
  for (const char *id : {"7490", "7493"}) {
    CAPTURE(id);
    const bool decade = std::string_view(id) == "7490";
    // QA goes to the second clock, as in the data sheet.
    Circuit c;
    const auto clock = c.input(L1), reset = c.input(L1), nine = c.input(L0);
    std::map<int, NetId> at{{14, clock.net}, {2, reset.net}, {3, reset.net}};
    if (decade) at[6] = at[7] = nine.net;
    for (const int number : q) at[number] = c.net();
    at[1] = at[12];
    std::vector<NetId> nets(14, kNoNet);
    for (const auto &[number, net] : at) nets[chipOf(id).pins[static_cast<std::size_t>(number) - 1].index] = net;
    c.add(id, nets);
    Simulator sim = c.simulator();
    settle(sim);
    const auto shows = [&](unsigned value) {
      for (std::size_t i = 0; i < 4; ++i)
        if (sim.net(at[q[i]]) != fromBool((value >> i & 1) != 0)) return false;
      return true;
    };
    CHECK(shows(0));
    sim.setInput(reset.id, L0);
    settle(sim);
    const unsigned size = decade ? 10 : 16;
    int wrong = 0;
    for (unsigned n = 0; n < 50; ++n) {
      sim.setInput(clock.id, L0); // the falling edge counts
      settle(sim);
      wrong += !shows((n + 1) % size);
      sim.setInput(clock.id, L1);
      settle(sim);
      wrong += !shows((n + 1) % size);
    }
    CHECK(wrong == 0);
    if (!decade) continue;
    sim.setInput(reset.id, L1);
    sim.setInput(nine.id, L1);
    settle(sim);
    CHECK(shows(9)); // stronger than the reset to 0
  }
}

TEST_CASE("4017 and 4040") {
  Board ring("4017");
  const std::vector<int> out{3, 2, 4, 7, 10, 1, 5, 6, 9, 11, 12};
  CHECK(ring.read(out) == "XXXXXXXXXXX");
  ring.pulse(15);
  for (unsigned n = 0; n < 33; ++n) {
    CHECK(ring.read(out) == bits(1u << n % 10, 10) + (n % 10 < 5 ? "1" : "0"));
    ring.pulse(14);
  }
  ring.set({{13, L1}}); // clock inhibit
  ring.pulse(14);
  CHECK(ring.read(out) == bits(1u << 3, 10) + "1");

  Board counter("4040");
  const std::vector<int> q{9, 7, 6, 5, 3, 2, 4, 13, 12, 14, 15, 1};
  counter.pulse(11);
  int wrong = 0;
  for (unsigned n = 1; n < 4200; ++n) {
    counter.pulse(10);
    wrong += counter.read(q) != bits(n % 4096, 12);
  }
  CHECK(wrong == 0);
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
