// SPDX-License-Identifier: GPL-3.0-or-later
#include "circuit.h"

using namespace test;

TEST_CASE("tri-state bus with two drivers") {
  Circuit c;
  const auto d1 = c.input(L0), e1 = c.input(L0), d2 = c.input(L1), e2 = c.input(L0);
  const NetId bus = c.net();
  c.gateTo(bus, "tristate", {d1.net, e1.net});
  c.gateTo(bus, "tristate", {d2.net, e2.net});
  Simulator sim = c.simulator();
  const auto busWith = [&](Logic en1, Logic en2) {
    sim.setInput(e1.id, en1);
    sim.setInput(e2.id, en2);
    settle(sim);
    return sim.net(bus);
  };
  CHECK(busWith(L0, L0) == LZ);
  CHECK(busWith(L1, L0) == L0);
  CHECK(busWith(L0, L1) == L1);
  CHECK(busWith(L1, L1) == LX); // conflict
  sim.setInput(d1.id, L1);
  CHECK(busWith(L1, L1) == L1); // both agree
  CHECK(busWith(L0, L0) == LZ);
}

TEST_CASE("half adder") {
  Circuit c;
  const auto a = c.input(), b = c.input();
  const NetId sum = c.gate("xor", {a.net, b.net}), carry = c.gate("and", {a.net, b.net});
  Simulator sim = c.simulator();
  for (int row = 0; row < 4; ++row) {
    CAPTURE(row);
    sim.setInput(a.id, fromBool(row & 1));
    sim.setInput(b.id, fromBool(row & 2));
    settle(sim);
    const int total = (row & 1) + (row >> 1);
    CHECK(sim.net(sum) == fromBool(total & 1));
    CHECK(sim.net(carry) == fromBool(total & 2));
  }
}

TEST_CASE("full adder") {
  Circuit c;
  const auto a = c.input(), b = c.input(), cin = c.input();
  const NetId half = c.gate("xor", {a.net, b.net});
  const NetId sum = c.gate("xor", {half, cin.net});
  const NetId carry = c.gate("or", {c.gate("and", {a.net, b.net}), c.gate("and", {half, cin.net})});
  Simulator sim = c.simulator();
  for (int row = 0; row < 8; ++row) {
    CAPTURE(row);
    sim.setInput(a.id, fromBool(row & 1));
    sim.setInput(b.id, fromBool(row & 2));
    sim.setInput(cin.id, fromBool(row & 4));
    settle(sim);
    const int total = (row & 1) + ((row >> 1) & 1) + ((row >> 2) & 1);
    CHECK(sim.net(sum) == fromBool(total & 1));
    CHECK(sim.net(carry) == fromBool(total & 2));
  }
}

TEST_CASE("NOR SR latch") {
  Circuit c;
  const auto s = c.input(), r = c.input();
  const NetId q = c.net(), nq = c.net();
  c.gateTo(q, "nor", {r.net, nq});
  c.gateTo(nq, "nor", {s.net, q});
  Simulator sim = c.simulator();
  const auto apply = [&](Logic sv, Logic rv) {
    sim.setInput(s.id, sv);
    sim.setInput(r.id, rv);
    settle(sim);
  };
  const auto expect = [&](Logic qv, Logic nqv) {
    CHECK(sim.net(q) == qv);
    CHECK(sim.net(nq) == nqv);
  };
  apply(L0, L0);
  expect(LX, LX); // nothing stored yet
  apply(L1, L0);
  expect(L1, L0);
  apply(L0, L0);
  expect(L1, L0); // hold
  apply(L0, L1);
  expect(L0, L1);
  apply(L0, L0);
  expect(L0, L1); // hold
  apply(L1, L1);
  expect(L0, L0); // both outputs low
}

TEST_CASE("ring oscillator does not settle and does not hang") {
  Circuit c;
  const auto enable = c.input(L0);
  const NetId a = c.net();
  const NetId b = c.gate("not", {a}), d = c.gate("not", {b});
  c.gateTo(a, "nand", {enable.net, d});
  const NetId quiet = c.gate("not", {enable.net});
  Simulator sim = c.simulator();
  settle(sim);
  CHECK(sim.net(a) == L1);

  sim.setInput(enable.id, L1);
  const SettleResult result = sim.settle(1000);
  CHECK(result.status == SettleStatus::DidNotSettle);
  CHECK(result.events == 1000);
  CHECK(result.changingNets == std::vector<NetId>{a, b, d});
  CHECK(sim.net(quiet) == L0);

  // Three gates of delay 1: the level of a net flips every 3 ticks.
  const Logic before = sim.net(a);
  REQUIRE(sim.runUntil(sim.now() + 3, 1000).reachedTime);
  CHECK(sim.net(a) == invert(before));

  sim.setInput(enable.id, L0);
  settle(sim); // it can be stopped again
}

TEST_CASE("a ring of NOT gates settles at X") {
  Circuit c;
  const NetId a = c.net();
  c.gateTo(a, "not", {c.gate("not", {c.gate("not", {a})})});
  Simulator sim = c.simulator();
  settle(sim);
  CHECK(sim.net(a) == LX);
}
