// SPDX-License-Identifier: GPL-3.0-or-later
// The 4000 series beyond the basic set of chips_test.cpp.
#include "board.h"

#include <bit>
#include <random>

using namespace test;

namespace {

bool bitOf(unsigned n, unsigned i) { return (n >> i & 1) != 0; }
char digit(bool v) { return v ? '1' : '0'; }

} // namespace

TEST_CASE("4085, 4086, 4104 and 4502") {
  int wrong = 0;
  Board two("4085"), wide("4086");
  for (unsigned n = 0; n < 1024; ++n) {
    const auto pair = [&](unsigned i) { return bitOf(n, i) && bitOf(n, i + 1); };
    two.number({1, 2, 12, 13, 10, 5, 6, 8, 9, 11}, n);
    wrong += two.read({3, 4}) != std::string{digit(!(pair(0) || pair(2) || bitOf(n, 4))), digit(!(pair(5) || pair(7) || bitOf(n, 9)))};
    wide.number({1, 2, 12, 13, 5, 6, 8, 9, 10, 11}, n); // the last two are inhibit and enable
    wrong += wide.read({3}) != std::string{digit(!(pair(0) || pair(2) || pair(4) || pair(6) || bitOf(n, 8) || !bitOf(n, 9)))};
  }
  Board shifter("4104"), strobed("4502");
  for (unsigned n = 0; n < 16; ++n) {
    shifter.number({4, 5, 11, 12}, n);
    shifter.set({{15, L1}});
    wrong += shifter.read({3, 6, 10, 13}) != bits(n, 4);
    wrong += shifter.read({2, 7, 9, 14}) != bits(~n, 4);
    shifter.set({{15, L0}});
    wrong += shifter.read({3, 6, 10, 13, 2, 7, 9, 14}) != "ZZZZZZZZ";
  }
  for (unsigned n = 0; n < 64; ++n) {
    const std::vector<int> out{5, 7, 2, 9, 11, 14};
    strobed.number({3, 6, 1, 10, 13, 15}, n);
    wrong += strobed.read(out) != bits(~n, 6);
    strobed.set({{12, L1}});
    wrong += strobed.read(out) != "000000";
    strobed.set({{4, L1}});
    wrong += strobed.read(out) != "ZZZZZZ";
    strobed.set({{4, L0}, {12, L0}});
  }
  CHECK(wrong == 0);
}

TEST_CASE("4008 and 4585") {
  int wrong = 0;
  Board adder("4008"), compare("4585");
  for (unsigned n = 0; n < 512; ++n) {
    adder.number({7, 5, 3, 1, 6, 4, 2, 15, 9}, n);
    wrong += adder.read({10, 11, 12, 13, 14}) != bits((n & 15) + (n >> 4 & 15) + (n >> 8), 5);
  }
  for (unsigned n = 0; n < 256; ++n) {
    const unsigned x = n & 15, y = n >> 4;
    compare.number({10, 7, 2, 15, 11, 9, 1, 14}, n);
    for (int lower = 0; lower < 3; ++lower) { // what the chip for the lower bits says: less, equal, greater
      compare.set({{5, fromBool(lower == 0)}, {6, fromBool(lower == 1)}, {4, L1}}); // A > B stays at 1, see the data sheet
      const int result = x < y ? 0 : x > y ? 2 : lower;
      wrong += compare.read({12, 3, 13}) != bits(1u << result, 3);
    }
  }
  CHECK(wrong == 0);
}

TEST_CASE("4014 and 4021") {
  for (const char *id : {"4014", "4021"}) {
    CAPTURE(id);
    const bool withClock = std::string_view(id) == "4014";
    Board b(id);
    const std::vector<int> data{7, 6, 5, 4, 13, 14, 15, 1}, q{2, 12, 3};
    b.number(data, 0b10110010);
    b.set({{9, L1}});
    CHECK(b.read(q) == (withClock ? "XXX" : "101"));
    b.pulse(10);
    CHECK(b.read(q) == "101");
    b.set({{9, L0}, {11, L1}});
    std::string sent;
    for (int i = 0; i < 10; ++i) {
      sent += b.read({3});
      b.pulse(10);
    }
    CHECK(sent == "1011001011"); // P8 first
  }
}

TEST_CASE("4015") {
  Board b("4015");
  struct Half {
    int clock, data, reset;
    std::vector<int> q;
  };
  std::mt19937 rng(6);
  for (const Half &h : {Half{9, 7, 6, {5, 4, 3, 10}}, Half{1, 15, 14, {13, 12, 11, 2}}}) {
    CHECK(b.read(h.q) == "XXXX");
    b.pulse(h.reset);
    unsigned value = 0;
    int wrong = 0;
    for (int i = 0; i < 30; ++i) {
      const unsigned d = rng() % 2;
      b.set({{h.data, fromBool(d != 0)}});
      wrong += b.read(h.q) != bits(value, 4);
      b.pulse(h.clock);
      value = (value << 1 | d) & 15;
      wrong += b.read(h.q) != bits(value, 4);
    }
    CHECK(wrong == 0);
  }
}

TEST_CASE("4018 divides by 2 to 10") {
  const std::vector<int> notQ{5, 4, 6, 11, 13};
  for (int stage = 1; stage <= 5; ++stage) {
    CAPTURE(stage);
    Board b("4018", {}, {{1, notQ[static_cast<std::size_t>(stage) - 1]}});
    b.pulse(15);
    CHECK(b.read(notQ) == "11111");
    std::string wave;
    for (int i = 0; i < 4 * stage; ++i) {
      wave += b.read({5});
      b.pulse(14);
    }
    const auto n = static_cast<std::size_t>(stage);
    const std::string period = "1" + std::string(n, '0') + std::string(n - 1, '1');
    CHECK(wave == period + period);
  }
  Board b("4018");
  b.number({2, 3, 7, 9, 12}, 0b01101);
  b.set({{10, L1}}); // needs no clock
  CHECK(b.read(notQ) == bits(~0b01101u, 5));
}

TEST_CASE("4019") {
  Board b("4019");
  int wrong = 0;
  for (unsigned n = 0; n < 1024; ++n) {
    b.number({6, 4, 2, 15, 7, 5, 3, 1, 9, 14}, n);
    const unsigned x = bitOf(n, 8) ? n & 15 : 0, y = bitOf(n, 9) ? n >> 4 & 15 : 0;
    wrong += b.read({10, 11, 12, 13}) != bits(x | y, 4);
  }
  CHECK(wrong == 0);
}

TEST_CASE("4020, 4022 and 4024") {
  int wrong = 0;
  Board large("4020"), small("4024");
  large.pulse(11);
  small.pulse(2);
  for (unsigned n = 1; n < 16500; ++n) {
    large.pulse(10);
    const unsigned value = n % 16384;
    if (n % 7 == 0 || n > 16300) wrong += large.read({9, 7, 5, 4, 6, 13, 12, 14, 15, 1, 2, 3}) != bits((value & 1) | (value >> 3) << 1, 12); // no Q2 and Q3
    if (n > 300) continue;
    small.pulse(1);
    wrong += small.read({12, 11, 9, 6, 5, 4, 3}) != bits(n % 128, 7);
  }
  Board ring("4022");
  const std::vector<int> out{2, 1, 3, 7, 11, 4, 5, 10, 12};
  ring.pulse(15);
  for (unsigned n = 0; n < 30; ++n) {
    wrong += ring.read(out) != bits(1u << n % 8, 8) + digit(n % 8 < 4);
    ring.pulse(14);
  }
  CHECK(wrong == 0);
  ring.set({{13, L1}});
  ring.pulse(14);
  CHECK(ring.read(out) == bits(1u << 6, 8) + "0");
}

TEST_CASE("4028, 4514, 4515, 4555 and 4556") {
  int wrong = 0;
  Board ten("4028"), high("4514"), low("4515"), dualHigh("4555"), dualLow("4556");
  const std::vector<int> out{11, 9, 10, 8, 7, 6, 5, 4, 18, 17, 20, 19, 14, 13, 16, 15};
  for (unsigned n = 0; n < 16; ++n) {
    ten.number({10, 13, 12, 11}, n);
    wrong += ten.read({3, 14, 2, 15, 1, 6, 7, 4, 9, 5}) != bits(1u << n, 10);
    for (Board *b : {&high, &low}) {
      const unsigned flip = b == &low ? 0xFFFF : 0;
      b->set({{1, L1}});
      b->number({2, 3, 21, 22}, n);
      wrong += b->read(out) != bits(1u << n ^ flip, 16);
      b->set({{1, L0}});
      b->number({2, 3, 21, 22}, ~n); // the latch holds
      wrong += b->read(out) != bits(1u << n ^ flip, 16);
      b->set({{23, L1}});
      wrong += b->read(out) != bits(flip, 16);
      b->set({{23, L0}});
    }
    for (Board *b : {&dualHigh, &dualLow}) {
      const unsigned flip = b == &dualLow ? 15 : 0;
      b->number({2, 3, 1}, n & 7);
      b->number({14, 13, 15}, n >> 1);
      wrong += b->read({4, 5, 6, 7}) != bits(((n & 4) == 0 ? 1u << (n & 3) : 0) ^ flip, 4);
      wrong += b->read({12, 11, 10, 9}) != bits(((n & 8) == 0 ? 1u << (n >> 1 & 3) : 0) ^ flip, 4);
    }
  }
  CHECK(wrong == 0);
}

TEST_CASE("up/down counters 4029, 4510 and 4516") {
  for (const char *id : {"4029", "4510", "4516"}) {
    CAPTURE(id);
    const bool choice = std::string_view(id) == "4029", decade = std::string_view(id) == "4510";
    Board b(id);
    const std::vector<int> q{6, 11, 14, 2}, data{4, 12, 13, 3};
    b.pulse(1); // preset to 0, without a clock
    CHECK(b.read(q) == "0000");
    std::mt19937 rng(8);
    unsigned value = 0;
    int wrong = 0;
    for (int i = 0; i < 400; ++i) {
      const bool binary = choice ? i < 200 : !decade, up = i / 30 % 2 == 0, counts = rng() % 6 != 0;
      const unsigned size = binary ? 16 : 10;
      if (value >= size || rng() % 50 == 0) {
        value = rng() % size;
        b.number(data, value);
        b.pulse(1);
      }
      if (choice) b.set({{9, fromBool(binary)}});
      b.set({{10, fromBool(up)}, {5, fromBool(!counts)}});
      wrong += b.read({7}) != (counts && value == (up ? size - 1 : 0) ? "0" : "1");
      b.pulse(15);
      if (counts) value = (value + (up ? 1 : size - 1)) % size;
      wrong += b.read(q) != bits(value, 4);
    }
    CHECK(wrong == 0);
    if (choice) continue;
    b.number(data, 5);
    b.set({{1, L1}});
    CHECK(b.read(q) == bits(5, 4));
    b.set({{9, L1}}); // reset is stronger
    CHECK(b.read(q) == "0000");
  }
}

TEST_CASE("4031") {
  Board b("4031");
  std::mt19937 rng(12);
  std::vector<bool> sent;
  int wrong = 0;
  for (int i = 0; i < 200; ++i) {
    const bool d = rng() % 2 != 0;
    const bool back = i >= 130; // then the second input is used
    b.set({{10, fromBool(back)}, {back ? 1 : 15, fromBool(d)}, {back ? 15 : 1, fromBool(!d)}});
    const std::string half = b.read({5});
    b.set({{2, L1}});
    sent.push_back(d);
    wrong += b.read({9}) != "1";
    if (sent.size() < 64) {
      b.set({{2, L0}});
      continue;
    }
    const char expected = digit(sent[sent.size() - 64]);
    wrong += b.read({6}) != std::string{expected} || b.read({7}) == b.read({6});
    if (sent.size() > 64) wrong += b.read({5}) != half; // changes with the falling edge
    b.set({{2, L0}});
    wrong += b.read({5}) != std::string{expected};
  }
  CHECK(wrong == 0);
}

TEST_CASE("4035") {
  Board b("4035");
  const std::vector<int> q{1, 15, 14, 13};
  b.set({{2, L1}});
  b.pulse(5);
  CHECK(b.read(q) == "0000");
  std::mt19937 rng(13);
  unsigned value = 0;
  int wrong = 0;
  for (int i = 0; i < 150; ++i) {
    const unsigned load = rng() % 16, j = rng() % 2, notK = rng() % 2;
    const bool parallel = rng() % 4 == 0;
    b.number({9, 10, 11, 12, 4, 3, 7}, load | j << 4 | notK << 5 | (parallel ? 64u : 0u));
    b.pulse(6);
    value = parallel ? load : ((value << 1) & 15) | ((value & 1) != 0 ? notK : j);
    wrong += b.read(q) != bits(value, 4);
    b.set({{2, L0}}); // the complement
    wrong += b.read(q) != bits(~value, 4);
    b.set({{2, L1}});
  }
  CHECK(wrong == 0);
}

TEST_CASE("4042, 4043 and 4044") {
  Board latch("4042");
  const std::vector<int> d{4, 7, 13, 14}, q{2, 10, 11, 1}, notQ{3, 9, 12, 15};
  for (const Logic polarity : {L0, L1}) {
    latch.set({{6, polarity}, {5, polarity}});
    latch.number(d, 5);
    CHECK(latch.read(q) == bits(5, 4)); // open
    CHECK(latch.read(notQ) == bits(10, 4));
    latch.set({{5, invert(polarity)}});
    latch.number(d, 9);
    CHECK(latch.read(q) == bits(5, 4));
    latch.set({{5, polarity}});
    CHECK(latch.read(q) == bits(9, 4));
  }
  struct Part {
    int set, reset, q;
  };
  const auto check = [](const char *id, Logic on, const char *together, const std::vector<Part> &parts) {
    CAPTURE(id);
    const Logic off = invert(on);
    Board b(id);
    for (const Part &part : parts) b.set({{part.set, off}, {part.reset, off}});
    b.set({{5, L1}});
    for (const Part &part : parts) {
      CHECK(b.read({part.q}) == "X");
      b.pulse(part.set, on);
      CHECK(b.read({part.q}) == "1");
      b.pulse(part.reset, on);
      CHECK(b.read({part.q}) == "0");
      b.set({{5, L0}});
      CHECK(b.read({part.q}) == "Z");
      b.set({{5, L1}});
      b.set({{part.set, on}, {part.reset, on}});
      CHECK(b.read({part.q}) == together);
      b.set({{part.set, off}});
      CHECK(b.read({part.q}) == "0");
      b.set({{part.reset, off}});
      CHECK(b.read({part.q}) == "0");
    }
  };
  check("4043", L1, "1", {{4, 3, 2}, {6, 7, 9}, {12, 11, 10}, {14, 15, 1}});
  check("4044", L0, "0", {{3, 4, 13}, {7, 6, 9}, {11, 12, 10}, {15, 14, 1}});
}

TEST_CASE("4094") {
  Board b("4094");
  const std::vector<int> q{4, 5, 6, 7, 14, 13, 12, 11};
  b.set({{15, L1}});
  for (int bit = 7; bit >= 0; --bit) {
    b.set({{2, fromBool(bitOf(0xB1, static_cast<unsigned>(bit)))}});
    b.pulse(3);
    CHECK(b.read(q) == "XXXXXXXX"); // the strobe is 0
  }
  b.set({{1, L1}});
  CHECK(b.read(q) == bits(0xB1, 8));
  CHECK(b.read({9, 10}) == "11");
  b.set({{2, L0}});
  b.set({{3, L1}});
  CHECK(b.read(q) == bits(0x62, 8)); // open: follows at once
  CHECK(b.read({9, 10}) == "01");    // the second output waits for the falling edge
  b.set({{3, L0}});
  CHECK(b.read({9, 10}) == "00");
  b.set({{1, L0}});
  b.pulse(3);
  CHECK(b.read(q) == bits(0x62, 8));
  b.set({{15, L0}});
  CHECK(b.read(q) == "ZZZZZZZZ");
}

TEST_CASE("4508") {
  Board b("4508");
  for (const int first : {0, 12}) {
    CAPTURE(first);
    const std::vector<int> d{first + 4, first + 6, first + 8, first + 10}, q{first + 5, first + 7, first + 9, first + 11};
    b.number(d, 6);
    CHECK(b.read(q) == "XXXX");
    b.set({{first + 2, L1}});
    CHECK(b.read(q) == bits(6, 4));
    b.set({{first + 2, L0}});
    b.number(d, 9);
    CHECK(b.read(q) == bits(6, 4));
    b.set({{first + 3, L1}});
    CHECK(b.read(q) == "ZZZZ");
    b.set({{first + 3, L0}});
    b.set({{first + 1, L1}});
    CHECK(b.read(q) == "0000");
  }
}

TEST_CASE("4512 and 4539") {
  int wrong = 0;
  Board b("4512"), dual("4539");
  for (unsigned n = 0; n < 2048; ++n) {
    b.number({1, 2, 3, 4, 5, 6, 7, 9, 11, 12, 13}, n);
    wrong += b.read({14}) != std::string{digit(bitOf(n, n >> 8))};
  }
  b.set({{10, L1}});
  CHECK(b.read({14}) == "0");
  b.set({{15, L1}});
  CHECK(b.read({14}) == "Z");
  for (unsigned n = 0; n < 1024; ++n) {
    dual.number({6, 5, 4, 3, 10, 11, 12, 13, 14, 2}, n);
    wrong += dual.read({7, 9}) != std::string{digit(bitOf(n, n >> 8)), digit(bitOf(n >> 4, n >> 8))};
  }
  CHECK(wrong == 0);
  dual.set({{1, L1}});
  CHECK(dual.read({7, 9}) == "01");
}

TEST_CASE("4517") {
  Board b("4517");
  struct Half {
    int clock, data, write;
    std::vector<int> taps;
  };
  for (const Half &h : {Half{4, 7, 3, {1, 6, 2, 5}}, Half{12, 9, 13, {15, 10, 14, 11}}}) {
    CAPTURE(h.clock);
    std::mt19937 rng(14);
    std::vector<bool> sent;
    int wrong = 0;
    for (int i = 0; i < 100; ++i) {
      const bool d = rng() % 2 != 0;
      b.set({{h.data, fromBool(d)}});
      b.pulse(h.clock);
      sent.push_back(d);
      std::string expected;
      for (const std::size_t delay : {16u, 32u, 48u, 64u}) expected += sent.size() < delay ? 'X' : digit(sent[sent.size() - delay]);
      wrong += b.read(h.taps) != expected;
    }
    CHECK(wrong == 0);
    b.set({{h.write, L1}});
    CHECK(b.read(h.taps) == "ZZZZ");
    // Now four parts of 16 bits are filled at the same time.
    b.set({{h.data, L1}, {h.taps[0], L0}, {h.taps[1], L1}, {h.taps[2], L0}});
    for (int i = 0; i < 16; ++i) b.pulse(h.clock);
    b.set({{h.taps[0], LZ}, {h.taps[1], LZ}, {h.taps[2], LZ}});
    b.set({{h.write, L0}});
    CHECK(b.read(h.taps) == "1010");
  }
}

TEST_CASE("4518 and 4520") {
  for (const char *id : {"4518", "4520"}) {
    CAPTURE(id);
    const unsigned size = std::string_view(id) == "4518" ? 10 : 16;
    Board b(id);
    for (const int first : {0, 8}) {
      const std::vector<int> q{first + 3, first + 4, first + 5, first + 6};
      const int clock = first + 1, enable = first + 2;
      b.pulse(first + 7);
      CHECK(b.read(q) == "0000");
      unsigned value = 0;
      b.set({{enable, L1}});
      for (int i = 0; i < 25; ++i) {
        b.pulse(clock); // the rising edge
        CHECK(b.read(q) == bits(++value % size, 4));
      }
      for (int i = 0; i < 25; ++i) { // the falling edge of the other input
        b.set({{enable, L0}});
        CHECK(b.read(q) == bits(++value % size, 4));
        b.set({{enable, L1}});
        CHECK(b.read(q) == bits(value % size, 4));
      }
      b.set({{clock, L1}}); // counts, and then blocks the enable input
      ++value;
      b.pulse(enable, L0);
      CHECK(b.read(q) == bits(value % size, 4));
    }
  }
}

TEST_CASE("4522 and 4526 divide by a number") {
  for (const char *id : {"4522", "4526"}) {
    CAPTURE(id);
    const unsigned size = std::string_view(id) == "4522" ? 10 : 16;
    Board b(id);
    const std::vector<int> q{7, 9, 15, 1}, data{5, 11, 14, 2};
    b.set({{10, L1}});
    CHECK(b.read(q) == "0000");
    CHECK(b.read({12}) == "0"); // needs the cascade input
    b.set({{13, L1}});
    CHECK(b.read({12}) == "1");
    b.set({{10, L0}});
    b.number(data, 6);
    b.pulse(3);
    for (unsigned n = 6; n > 0; --n) {
      CHECK(b.read(q) == bits(n, 4));
      CHECK(b.read({12}) == "0");
      b.pulse(6);
    }
    CHECK(b.read({12}) == "1");
    b.pulse(6);
    CHECK(b.read(q) == bits(size - 1, 4));
    b.set({{4, L1}});
    b.pulse(6); // inhibited
    CHECK(b.read(q) == bits(size - 1, 4));
    b.set({{6, L1}});
    b.set({{4, L0}}); // the falling edge of inhibit counts while the clock is 1
    CHECK(b.read(q) == bits(size - 2, 4));

    // The output for zero loads the number again: 5, 4, 3, 2, 1, 5, ...
    Board loop(id, {}, {{3, 12}});
    loop.set({{13, L1}});
    loop.number(data, 5);
    loop.pulse(10);
    std::string zeros;
    for (int i = 0; i < 12; ++i) {
      loop.pulse(6);
      zeros += loop.read(q) == bits(5, 4) ? '5' : '.';
    }
    CHECK(zeros.find("5....5") != std::string::npos);
  }
}

TEST_CASE("4532") {
  Board b("4532");
  const std::vector<int> out{9, 7, 6, 14, 15};
  int wrong = 0;
  for (unsigned n = 0; n < 256; ++n) {
    b.number({10, 11, 12, 13, 1, 2, 3, 4}, n);
    b.set({{5, L1}});
    const unsigned highest = n == 0 ? 0 : static_cast<unsigned>(std::bit_width(n)) - 1;
    wrong += b.read(out) != bits(highest, 3) + (n == 0 ? "01" : "10");
    b.set({{5, L0}});
    wrong += b.read(out) != "00000";
  }
  CHECK(wrong == 0);
}

TEST_CASE("4543") {
  const char *const lit[10] = {"1111110", "0110000", "1101101", "1111001", "0110011", "1011011", "1011111", "1110000", "1111111", "1111011"};
  const std::vector<int> number{5, 3, 2, 4}, out{9, 10, 11, 12, 13, 15, 14};
  Board b("4543");
  for (unsigned n = 0; n < 16; ++n) {
    CAPTURE(n);
    const std::string expected = n < 10 ? lit[n] : "0000000";
    std::string dark = expected;
    for (char &v : dark) v = v == '1' ? '0' : '1';
    b.set({{1, L1}});
    b.number(number, n);
    CHECK(b.read(out) == expected);
    b.set({{1, L0}});
    b.number(number, 8);
    CHECK(b.read(out) == expected); // holds
    b.set({{6, L1}});
    CHECK(b.read(out) == dark);
    b.set({{6, L0}, {7, L1}});
    CHECK(b.read(out) == "0000000");
    b.set({{7, L0}});
  }
}
