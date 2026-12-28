// SPDX-License-Identifier: GPL-3.0-or-later
// The 74 series beyond the basic set of chips_test.cpp. The expected values come
// from small models written after the function tables of the data sheets.
#include "board.h"

#include <random>

using namespace test;

namespace {

bool bitOf(unsigned n, unsigned i) { return (n >> i & 1) != 0; }
char digit(bool v) { return v ? '1' : '0'; }

} // namespace

TEST_CASE("7425 has a strobe for each gate") {
  Board b("7425");
  int wrong = 0;
  for (unsigned n = 0; n < 1024; ++n) {
    b.number({1, 2, 4, 5, 3, 9, 10, 12, 13, 11}, n);
    const auto y = [&](unsigned part) { return (part & 15) == 0 || (part & 16) == 0; };
    wrong += b.read({6, 8}) != std::string{digit(y(n & 31)), digit(y(n >> 5))};
  }
  CHECK(wrong == 0);
}

TEST_CASE("74126, 74240 and 74241") {
  struct Part {
    int enable, a, y;
    Logic on;
  };
  const auto check = [](const char *id, bool inverted, const std::vector<Part> &parts) {
    Board b(id);
    for (const Part &part : parts) {
      CAPTURE(id, part.y);
      b.set({{part.enable, part.on}, {part.a, L1}});
      CHECK(b.read({part.y}) == (inverted ? "0" : "1"));
      b.set({{part.a, L0}});
      CHECK(b.read({part.y}) == (inverted ? "1" : "0"));
      b.set({{part.enable, invert(part.on)}});
      CHECK(b.read({part.y}) == "Z");
    }
  };
  check("74126", false, {{1, 2, 3, L1}, {4, 5, 6, L1}, {10, 9, 8, L1}, {13, 12, 11, L1}});
  for (const bool inverted : {true, false}) {
    const Logic second = inverted ? L0 : L1;
    check(inverted ? "74240" : "74241", inverted,
          {{1, 2, 18, L0}, {1, 4, 16, L0}, {1, 6, 14, L0}, {1, 8, 12, L0}, {19, 11, 9, second}, {19, 13, 7, second}, {19, 15, 5, second}, {19, 17, 3, second}});
  }
}

TEST_CASE("bus transceivers drive one side or none") {
  Board b("74245");
  const std::vector<int> a{2, 3, 4, 5, 6, 7, 8, 9}, other{18, 17, 16, 15, 14, 13, 12, 11};
  const auto release = [](Board &board, const std::vector<int> &pins) {
    std::map<int, Logic> open;
    for (const int pin : pins) open[pin] = LZ;
    board.set(open);
  };
  for (const unsigned n : {0xA5u, 0x5Au}) {
    b.set({{19, L1}});
    release(b, a);
    release(b, other);
    CHECK(b.read(a) == "ZZZZZZZZ");
    CHECK(b.read(other) == "ZZZZZZZZ");
    b.set({{1, L1}, {19, L0}}); // A to B
    b.number(a, n);
    CHECK(b.read(other) == bits(n, 8));
    b.set({{19, L1}});
    release(b, a);
    b.set({{1, L0}, {19, L0}}); // B to A
    b.number(other, ~n);
    CHECK(b.read(a) == bits(~n, 8));
    b.number(a, n); // two outputs against each other
    CHECK(b.read(a) == "XXXXXXXX");
  }

  for (const char *id : {"74242", "74243"}) {
    CAPTURE(id);
    const unsigned flip = std::string_view(id) == "74242" ? 15 : 0;
    const std::vector<int> left{3, 4, 5, 6}, right{11, 10, 9, 8};
    Board quad(id);
    quad.set({{1, L1}, {13, L0}});
    CHECK(quad.read(left) + quad.read(right) == "ZZZZZZZZ");
    quad.set({{1, L0}});
    quad.number(left, 6);
    CHECK(quad.read(right) == bits(6 ^ flip, 4));
    quad.set({{1, L1}});
    release(quad, left);
    quad.set({{13, L1}});
    quad.number(right, 3);
    CHECK(quad.read(left) == bits(3 ^ flip, 4));
    quad.set({{1, L0}}); // both directions at once: a latch
    release(quad, right);
    CHECK(quad.read(right) == bits(3, 4));
    CHECK(quad.read(left) == bits(3 ^ flip, 4));
  }
}

TEST_CASE("flip-flops 7473, 74107, 74109 and 74113") {
  struct Half {
    const char *id;
    int clock, set, reset, j, k, q, notQ; // set or reset is 0 if there is none
    bool falling, invertedK;
  };
  const Half halves[] = {
      {"7473", 1, 0, 2, 14, 3, 12, 13, true, false},  {"7473", 5, 0, 6, 7, 10, 9, 8, true, false},
      {"74107", 12, 0, 13, 1, 4, 3, 2, true, false},  {"74107", 9, 0, 10, 8, 11, 5, 6, true, false},
      {"74109", 4, 5, 1, 2, 3, 6, 7, false, true},    {"74109", 12, 11, 15, 14, 13, 10, 9, false, true},
      {"74113", 1, 4, 0, 3, 2, 5, 6, true, false},    {"74113", 13, 10, 0, 11, 12, 9, 8, true, false},
  };
  for (const Half &h : halves) {
    CAPTURE(h.id, h.clock);
    Board b(h.id);
    const std::vector<int> out{h.q, h.notQ};
    const Logic rest = fromBool(h.falling);
    b.set({{h.clock, rest}});
    for (const int pin : {h.set, h.reset})
      if (pin != 0) b.set({{pin, L1}});
    bool q = false;
    for (const int pin : {h.set, h.reset}) {
      if (pin == 0) continue;
      b.pulse(pin, L0);
      q = pin == h.set;
      CHECK(b.read(out) == (q ? "10" : "01"));
    }
    std::mt19937 rng(5);
    int wrong = 0;
    for (int i = 0; i < 80; ++i) {
      const bool j = rng() % 2 != 0, k = rng() % 2 != 0;
      b.set({{h.j, fromBool(j)}, {h.k, fromBool(k != h.invertedK)}});
      wrong += b.read(out) != (q ? "10" : "01");
      b.set({{h.clock, invert(rest)}});
      q = q ? !k : j;
      wrong += b.read(out) != (q ? "10" : "01");
      b.set({{h.clock, rest}});
      wrong += b.read(out) != (q ? "10" : "01");
    }
    CHECK(wrong == 0);
  }
}

TEST_CASE("latches 7475 and 74375") {
  struct Part {
    int d, enable, q, notQ;
  };
  const auto check = [](const char *id, const std::vector<Part> &parts) {
    CAPTURE(id);
    Board b(id);
    for (const Part &part : parts) {
      const std::vector<int> out{part.q, part.notQ};
      CHECK(b.read(out) == "XX");
      b.set({{part.enable, L1}, {part.d, L1}});
      CHECK(b.read(out) == "10");
      b.set({{part.d, L0}});
      CHECK(b.read(out) == "01"); // follows while it is open
      b.set({{part.enable, L0}});
      b.set({{part.d, L1}});
      CHECK(b.read(out) == "01");
      b.set({{part.d, L0}});
    }
  };
  // Two latches share an enable input, so each half needs a board of its own.
  check("7475", {{2, 13, 16, 1}, {6, 4, 10, 11}});
  check("7475", {{3, 13, 15, 14}, {7, 4, 9, 8}});
  check("74375", {{1, 4, 3, 2}, {9, 12, 11, 10}});
  check("74375", {{7, 4, 5, 6}, {15, 12, 13, 14}});
}

TEST_CASE("registers with an enable input") {
  struct Case {
    const char *id;
    int clock;
    std::vector<int> d, q;
  };
  for (const Case &t : {Case{"74377", 11, {3, 4, 7, 8, 13, 14, 17, 18}, {2, 5, 6, 9, 12, 15, 16, 19}},
                        Case{"74378", 9, {3, 4, 6, 11, 13, 14}, {2, 5, 7, 10, 12, 15}}}) {
    CAPTURE(t.id);
    const int count = static_cast<int>(t.d.size());
    Board b(t.id);
    b.number(t.d, 0x2D);
    b.pulse(t.clock);
    CHECK(b.read(t.q) == bits(0x2D, count));
    b.number(t.d, 0x12);
    b.set({{1, L1}});
    b.pulse(t.clock);
    CHECK(b.read(t.q) == bits(0x2D, count)); // keeps its value
    b.set({{1, L0}});
    CHECK(b.read(t.q) == bits(0x2D, count)); // and needs an edge
    b.pulse(t.clock);
    CHECK(b.read(t.q) == bits(0x12, count));
  }
  for (const char *id : {"74173", "4076"}) {
    CAPTURE(id);
    Board b(id);
    const std::vector<int> d{14, 13, 12, 11}, q{3, 4, 5, 6};
    b.number(d, 9);
    b.pulse(7);
    CHECK(b.read(q) == bits(9, 4));
    b.number(d, 6);
    for (const int gate : {9, 10}) {
      b.set({{gate, L1}});
      b.pulse(7);
      CHECK(b.read(q) == bits(9, 4));
      b.set({{gate, L0}});
    }
    for (const int output : {1, 2}) {
      b.set({{output, L1}});
      CHECK(b.read(q) == "ZZZZ");
      b.set({{output, L0}});
    }
    CHECK(b.read(q) == bits(9, 4));
    b.pulse(7);
    CHECK(b.read(q) == bits(6, 4));
    b.set({{15, L1}}); // active high, without a clock
    CHECK(b.read(q) == "0000");
  }
  Board choice("74298");
  const std::vector<int> one{3, 4, 9, 7}, two{2, 1, 5, 6}, q{15, 14, 13, 12};
  choice.number(one, 5);
  choice.number(two, 12);
  choice.set({{11, L1}});
  CHECK(choice.read(q) == "XXXX");
  choice.set({{11, L0}}); // the falling edge stores
  CHECK(choice.read(q) == bits(5, 4));
  choice.set({{10, L1}});
  CHECK(choice.read(q) == bits(5, 4));
  choice.pulse(11);
  CHECK(choice.read(q) == bits(12, 4));
}

TEST_CASE("addressable latches 74256 and 74259") {
  Board eight("74259"), four("74256");
  const std::vector<int> q{4, 5, 6, 7, 9, 10, 11, 12};
  for (Board *b : {&eight, &four}) b->set({{14, L1}}); // only clear is on
  CHECK(eight.read(q) == "00000000");
  CHECK(four.read(q) == "00000000");
  // With clear and enable both on, they are decoders.
  eight.number({1, 2, 3, 13}, 8 + 5);
  eight.set({{14, L0}});
  CHECK(eight.read(q) == bits(1u << 5, 8));
  for (Board *b : {&eight, &four}) {
    b->set({{14, L1}});
    b->set({{15, L1}});
  }
  CHECK(eight.read(q) == "00000000"); // clear had the last word
  unsigned inEight = 0, inFour = 0;
  std::mt19937 rng(11);
  int wrong = 0;
  for (int i = 0; i < 120; ++i) {
    const unsigned address = rng() % 8, data = rng() % 2, second = rng() % 2;
    eight.number({1, 2, 3, 13}, address | data << 3);
    four.number({1, 2, 3, 13}, (address & 3) | data << 2 | second << 3);
    wrong += eight.read(q) != bits(inEight, 8);
    eight.pulse(14, L0);
    four.pulse(14, L0);
    inEight = (inEight & ~(1u << address)) | data << address;
    const unsigned at = address & 3;
    inFour = (inFour & ~(0x11u << at)) | data << at | second << (at + 4);
    wrong += eight.read(q) != bits(inEight, 8);
    wrong += four.read(q) != bits(inFour, 8);
  }
  CHECK(wrong == 0);
}

TEST_CASE("shift registers 7495, 7496, 74166 and 74195") {
  std::mt19937 rng(9);
  int wrong = 0;
  Board b("7495");
  const std::vector<int> q{13, 12, 11, 10}, data{2, 3, 4, 5};
  b.set({{8, L1}, {9, L1}});
  b.set({{6, L1}});
  b.number(data, 0);
  b.set({{8, L0}});
  b.set({{8, L1}});
  unsigned value = 0;
  for (int i = 0; i < 80; ++i) {
    const unsigned load = rng() % 16, serial = rng() % 2;
    const bool parallel = rng() % 3 == 0;
    b.number({2, 3, 4, 5, 1}, load | serial << 4);
    b.set({{6, fromBool(parallel)}}); // both clocks are 1, so this is no edge
    b.pulse(parallel ? 9 : 8, L0);    // the other clock does nothing
    wrong += b.read(q) != bits(value, 4);
    b.pulse(parallel ? 8 : 9, L0);
    value = parallel ? load : (value << 1 | serial) & 15;
    wrong += b.read(q) != bits(value, 4);
  }
  CHECK(wrong == 0);

  Board five("7496");
  const std::vector<int> q5{15, 14, 13, 11, 10};
  CHECK(five.read(q5) == "00000"); // cleared
  five.set({{16, L1}});
  five.number({2, 3, 4, 6, 7}, 0b10010);
  CHECK(five.read(q5) == "00000");
  five.pulse(8);
  CHECK(five.read(q5) == bits(0b10010, 5));
  five.number({2, 3, 4, 6, 7}, 0b00001);
  five.pulse(8);
  CHECK(five.read(q5) == bits(0b10011, 5)); // a preset only sets
  five.set({{9, L1}});
  five.pulse(1);
  CHECK(five.read(q5) == bits(0b00111, 5));

  Board out("74166");
  out.set({{9, L1}});
  out.number({2, 3, 4, 5, 10, 11, 12, 14}, 0b10110010);
  CHECK(out.read({13}) == "0"); // cleared at the start
  out.pulse(7);                 // loads with the clock
  out.set({{15, L1}, {1, L1}});
  std::string sent;
  for (int i = 0; i < 10; ++i) {
    sent += out.read({13});
    out.set({{6, L1}}); // rises like a clock ...
    out.pulse(7);       // ... and then blocks the other one
    out.set({{6, L0}});
  }
  CHECK(sent == "1011001011");

  Board jk("74195");
  const std::vector<int> all{15, 14, 13, 12, 11};
  CHECK(jk.read(all) == "00001");
  jk.set({{1, L1}});
  value = 0;
  for (int i = 0; i < 120; ++i) {
    const unsigned load = rng() % 16, j = rng() % 2, notK = rng() % 2;
    const bool shift = rng() % 4 != 0;
    jk.number({4, 5, 6, 7, 2, 3, 9}, load | j << 4 | notK << 5 | (shift ? 64u : 0u));
    jk.pulse(10);
    const unsigned first = (value & 1) != 0 ? notK : j;
    value = shift ? ((value << 1) & 15) | first : load;
    wrong += jk.read(all) != bits(value, 4) + digit((value & 8) == 0);
  }
  CHECK(wrong == 0);
}

TEST_CASE("ripple counters 7492, 74290 and 74293") {
  struct Case {
    const char *id;
    int clock, second; // the second clock comes from QA
    std::vector<int> q, zero, nine;
    unsigned size;
  };
  for (const Case &t : {Case{"7492", 14, 1, {12, 11, 9, 8}, {6, 7}, {}, 12}, Case{"74290", 10, 11, {9, 5, 4, 8}, {12, 13}, {1, 3}, 10},
                        Case{"74293", 10, 11, {9, 5, 4, 8}, {12, 13}, {}, 16}}) {
    CAPTURE(t.id);
    Board b(t.id, {}, {{t.second, t.q[0]}});
    const auto shown = [&](unsigned n) { // the 7492 leaves out 6 and 7
      return bits(t.size == 12 && n >= 6 ? n + 2 : n, 4);
    };
    b.set({{t.clock, L1}});
    b.set({{t.zero[0], L1}});
    CHECK(b.read(t.q) == "XXXX"); // needs both
    b.set({{t.zero[1], L1}});
    CHECK(b.read(t.q) == "0000");
    b.set({{t.zero[0], L0}});
    int wrong = 0;
    for (unsigned n = 1; n < 50; ++n) {
      b.set({{t.clock, L0}});
      wrong += b.read(t.q) != shown(n % t.size);
      b.set({{t.clock, L1}});
      wrong += b.read(t.q) != shown(n % t.size);
    }
    CHECK(wrong == 0);
    if (t.nine.empty()) continue;
    b.set({{t.nine[0], L1}, {t.nine[1], L1}, {t.zero[0], L1}});
    CHECK(b.read(t.q) == bits(9, 4));
  }
}

TEST_CASE("up/down counters 74168, 74169, 74568 and 74569") {
  for (const char *id : {"74168", "74169", "74568", "74569"}) {
    CAPTURE(id);
    const std::string_view name = id;
    const bool bus = name.starts_with("745");
    const unsigned size = name.ends_with("8") ? 10 : 16;
    const int enableP = 7, enableT = bus ? 12 : 10, load = bus ? 11 : 9, ripple = bus ? 19 : 15;
    const std::vector<int> q = bus ? std::vector<int>{16, 15, 14, 13} : std::vector<int>{14, 13, 12, 11};
    Board b(id);
    if (bus) b.set({{8, L1}, {9, L1}});
    unsigned value = 0;
    b.pulse(2); // loads 0
    std::mt19937 rng(4);
    int wrong = 0;
    for (int i = 0; i < 300; ++i) {
      const bool up = i / 40 % 2 == 0, p = rng() % 8 != 0, t = rng() % 8 != 0, loads = rng() % 40 == 0;
      const unsigned data = rng() % size;
      b.number({3, 4, 5, 6}, data);
      b.set({{1, fromBool(up)}, {enableP, fromBool(!p)}, {enableT, fromBool(!t)}, {load, fromBool(!loads)}});
      const auto check = [&](bool clock) {
        const bool end = value == (up ? size - 1 : 0);
        wrong += b.read(q) != bits(value, 4);
        wrong += b.read({ripple}) != (t && end ? "0" : "1");
        if (bus) wrong += b.read({18}) != (p && t && end && !clock ? "0" : "1");
      };
      check(false);
      b.set({{2, L1}});
      if (loads) value = data;
      else if (p && t) value = (value + (up ? 1 : size - 1)) % size;
      check(true);
      b.set({{2, L0}});
    }
    CHECK(wrong == 0);
    if (!bus) continue;
    b.number({3, 4, 5, 6}, 7);
    b.set({{load, L0}});
    b.pulse(2);
    b.set({{17, L1}});
    CHECK(b.read(q) == "ZZZZ");
    b.set({{17, L0}, {9, L0}}); // the clear with the clock
    CHECK(b.read(q) == bits(7, 4));
    b.pulse(2);
    CHECK(b.read(q) == "0000");
    b.set({{9, L1}});
    b.pulse(2);
    CHECK(b.read(q) == bits(7, 4));
    b.set({{8, L0}}); // the one without
    CHECK(b.read(q) == "0000");
  }
}

TEST_CASE("74197") {
  Board b("74197", {}, {{6, 5}}); // QA to the second clock
  const std::vector<int> q{5, 9, 2, 12}, data{4, 10, 3, 11};
  b.set({{1, L1}, {8, L1}});
  CHECK(b.read(q) == "0000"); // clear is on
  b.set({{13, L1}});
  int wrong = 0;
  for (unsigned n = 1; n < 40; ++n) {
    b.set({{8, L0}});
    wrong += b.read(q) != bits(n % 16, 4);
    b.set({{8, L1}});
  }
  CHECK(wrong == 0);
  b.number(data, 13);
  b.set({{1, L0}}); // loads without a clock
  CHECK(b.read(q) == bits(13, 4));
  b.number(data, 6);
  CHECK(b.read(q) == bits(6, 4));
  b.set({{13, L0}});
  CHECK(b.read(q) == "0000");
}

TEST_CASE("decoders 7445, 74154 and 74155") {
  Board open("7445");
  for (unsigned n = 0; n < 16; ++n) {
    open.number({15, 14, 13, 12}, n);
    std::string expected(10, 'Z');
    if (n < 10) expected[n] = '0';
    CHECK(open.read({1, 2, 3, 4, 5, 6, 7, 9, 10, 11}) == expected);
  }
  Board b("74154");
  const std::vector<int> out{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17};
  int wrong = 0;
  for (unsigned n = 0; n < 64; ++n) {
    b.number({23, 22, 21, 20, 18, 19}, n);
    wrong += b.read(out) != bits(n < 16 ? ~(1u << n) : ~0u, 16);
  }
  Board split("74155");
  for (unsigned n = 0; n < 64; ++n) { // A, B, 1C, /1G, /2C, /2G
    split.number({13, 3, 1, 2, 15, 14}, n);
    const unsigned chosen = ~(1u << (n & 3));
    wrong += split.read({7, 6, 5, 4}) != bits((n >> 2 & 3) == 1 ? chosen : ~0u, 4);
    wrong += split.read({9, 10, 11, 12}) != bits(n >> 4 == 0 ? chosen : ~0u, 4);
  }
  CHECK(wrong == 0);
}

TEST_CASE("multiplexers with inverted or three-state outputs") {
  int wrong = 0;
  Board one("74251");
  for (unsigned n = 0; n < 1024; ++n) {
    const unsigned data = n * 37 % 256, select = n % 8;
    one.number({4, 3, 2, 1, 15, 14, 13, 12, 11, 10, 9}, data | select << 8);
    one.set({{7, L0}});
    wrong += one.read({5, 6}) != (bitOf(data, select) ? "10" : "01");
  }
  one.set({{7, L1}});
  CHECK(one.read({5, 6}) == "ZZ");

  struct Kind {
    const char *id;
    bool inverted;
    char off;
  };
  for (const Kind &kind : {Kind{"74253", false, 'Z'}, Kind{"74352", true, '1'}, Kind{"74353", true, 'Z'}}) {
    CAPTURE(kind.id);
    Board b(kind.id);
    for (unsigned n = 0; n < 1024; ++n) {
      b.number({6, 5, 4, 3, 10, 11, 12, 13, 14, 2}, n);
      const unsigned select = n >> 8;
      b.set({{1, L0}, {15, L0}});
      const char first = digit(bitOf(n, select) != kind.inverted), second = digit(bitOf(n >> 4, select) != kind.inverted);
      wrong += b.read({7, 9}) != std::string{first, second};
      if (n % 16 != 0) continue;
      b.set({{1, L1}});
      wrong += b.read({7, 9}) != std::string{kind.off, second};
      b.set({{1, L0}, {15, L1}});
      wrong += b.read({7, 9}) != std::string{first, kind.off};
    }
  }
  for (const Kind &kind : {Kind{"74158", true, '1'}, Kind{"74257", false, 'Z'}, Kind{"74258", true, 'Z'}}) {
    CAPTURE(kind.id);
    Board b(kind.id);
    const unsigned flip = kind.inverted ? 15 : 0;
    for (unsigned n = 0; n < 256; ++n) {
      b.number({2, 5, 11, 14, 3, 6, 10, 13}, n);
      b.set({{1, L0}});
      wrong += b.read({4, 7, 9, 12}) != bits((n & 15) ^ flip, 4);
      b.set({{1, L1}});
      wrong += b.read({4, 7, 9, 12}) != bits((n >> 4) ^ flip, 4);
    }
    b.set({{15, L1}});
    CHECK(b.read({4, 7, 9, 12}) == std::string(4, kind.off));
  }
  CHECK(wrong == 0);
}

TEST_CASE("74247 and 74248 give 6 and 9 their tails") {
  const char *const lit[16] = {"1111110", "0110000", "1101101", "1111001", "0110011", "1011011", "1011111", "1110000",
                               "1111111", "1111011", "0001101", "0011001", "0100011", "1001011", "0001111", "0000000"};
  Board low("74247"), high("74248");
  for (Board *b : {&low, &high}) b->set({{3, L1}, {4, L1}, {5, L1}});
  for (unsigned n = 0; n < 16; ++n) {
    CAPTURE(n);
    std::string dark = lit[n];
    for (char &v : dark) v = v == '1' ? '0' : '1';
    low.number({7, 1, 2, 6}, n);
    high.number({7, 1, 2, 6}, n);
    CHECK(low.read({13, 12, 11, 10, 9, 15, 14}) == dark);
    CHECK(high.read({13, 12, 11, 10, 9, 15, 14}) == lit[n]);
  }
}

TEST_CASE("74181: all 32 functions of the data sheet") {
  Board b("74181");
  // The table for active-high data. Every sum has two parts; "minus 1" adds 15.
  const auto logic = [](unsigned s, unsigned x, unsigned y) -> unsigned {
    const unsigned table[16] = {~x, ~(x | y), ~x & y, 0, ~(x & y), ~y, x ^ y, x & ~y, ~x | y, ~(x ^ y), y, x & y, 15, x | ~y, x | y, x};
    return table[s] & 15;
  };
  const auto sum = [](unsigned s, unsigned x, unsigned y) -> unsigned {
    const unsigned notY = ~y & 15;
    const unsigned first[16] = {x, x | y, x | notY, 15, x, x | y, x, x & notY, x, x, x | notY, x & y, x, x | y, x | notY, x};
    const unsigned second[16] = {0, 0, 0, 0, x & notY, x & notY, notY, 15, x & y, y, x & y, 15, x, x, x, 15};
    return first[s] + second[s];
  };
  const std::vector<int> f{9, 10, 11, 13};
  int wrong = 0;
  for (unsigned n = 0; n < 1u << 14; ++n) {
    b.number({2, 23, 21, 19, 1, 22, 20, 18, 6, 5, 4, 3, 7, 8}, n);
    const unsigned x = n & 15, y = n >> 4 & 15, s = n >> 8 & 15;
    const bool noCarry = bitOf(n, 12), mode = bitOf(n, 13);
    const unsigned total = sum(s, x, y) + (noCarry ? 0 : 1), result = mode ? logic(s, x, y) : total & 15;
    wrong += b.read(f) != bits(result, 4);
    wrong += b.read({14}) != (result == 15 ? "Z" : "0"); // open collector
    if (mode) continue;
    wrong += b.read({16}) != (total > 15 ? "0" : "1"); // carries are active low here
    const std::string group = b.read({17, 15});
    wrong += (group[0] == '0') != (sum(s, x, y) < 15);
    wrong += (group != "11") != (sum(s, x, y) < 16);
  }
  CHECK(wrong == 0);
}

TEST_CASE("four 74181 and a 74182 add and subtract 16 bits") {
  Circuit c;
  std::vector<Circuit::Input> x, y;
  for (int i = 0; i < 16; ++i) {
    x.push_back(c.input());
    y.push_back(c.input());
  }
  const auto adds = c.input(L1), subtracts = c.input(L0), carryIn = c.input(L1), low = c.input(L0);
  std::map<int, NetId> ahead{{13, carryIn.net}};
  for (const int pin : {12, 11, 9}) ahead[pin] = c.net();
  const auto place = [&](const char *id, const std::map<int, NetId> &at) {
    const Chip &chip = chipOf(id);
    std::vector<NetId> nets(chip.pins.size(), kNoNet);
    for (std::size_t i = 0; i < nets.size(); ++i) nets[chip.pins[i].index] = at.contains(static_cast<int>(i) + 1) ? at.at(static_cast<int>(i) + 1) : chip.pins[i].output ? c.net() : kNoNet;
    c.add(id, nets);
  };
  const int a[4] = {2, 23, 21, 19}, b[4] = {1, 22, 20, 18}, f[4] = {9, 10, 11, 13};
  const int generate[4] = {3, 1, 14, 5}, propagate[4] = {4, 2, 15, 6}, carry[4] = {13, 12, 11, 9};
  std::vector<NetId> result;
  for (std::size_t k = 0; k < 4; ++k) {
    std::map<int, NetId> at{{7, ahead[carry[k]]}, {8, low.net}, {6, adds.net}, {3, adds.net}, {5, subtracts.net}, {4, subtracts.net}};
    for (std::size_t i = 0; i < 4; ++i) {
      at[a[i]] = x[4 * k + i].net;
      at[b[i]] = y[4 * k + i].net;
      result.push_back(at[f[i]] = c.net());
    }
    ahead[generate[k]] = at[17] = c.net();
    ahead[propagate[k]] = at[15] = c.net();
    place("74181", at);
  }
  const NetId groupG = ahead[10] = c.net(), groupP = ahead[7] = c.net();
  place("74182", ahead);
  Simulator sim = c.simulator();
  std::mt19937 rng(2);
  int wrong = 0;
  for (int i = 0; i < 600; ++i) {
    const unsigned p = rng() & 0xFFFF, q = i % 5 == 0 ? p : rng() & 0xFFFF;
    const bool minus = rng() % 2 == 0, extra = rng() % 2 == 0;
    for (unsigned k = 0; k < 16; ++k) {
      sim.setInput(x[k].id, fromBool(bitOf(p, k)));
      sim.setInput(y[k].id, fromBool(bitOf(q, k)));
    }
    sim.setInput(adds.id, fromBool(!minus)); // S = 1001 adds, 0110 subtracts
    sim.setInput(subtracts.id, fromBool(minus));
    sim.setInput(carryIn.id, fromBool(!extra));
    settle(sim);
    const unsigned plain = p + (minus ? ~q & 0xFFFF : q), expected = plain + (extra ? 1 : 0);
    for (unsigned k = 0; k < 16; ++k) wrong += sim.net(result[k]) != fromBool(bitOf(expected, k));
    wrong += (sim.net(groupG) == L0) != (plain < 0xFFFF);
    wrong += (sim.net(groupG) == L0 || sim.net(groupP) == L0) != (plain < 0x10000);
  }
  CHECK(wrong == 0);
}

TEST_CASE("74280") {
  Board b("74280");
  int wrong = 0;
  for (unsigned n = 0; n < 512; ++n) {
    b.number({8, 9, 10, 11, 12, 13, 1, 2, 4}, n);
    int ones = 0;
    for (unsigned i = 0; i < 9; ++i) ones += bitOf(n, i);
    wrong += b.read({5, 6}) != (ones % 2 == 0 ? "10" : "01");
  }
  CHECK(wrong == 0);
}
