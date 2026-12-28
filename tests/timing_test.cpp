// SPDX-License-Identifier: GPL-3.0-or-later
#include "circuit.h"

#include <utility>

using namespace test;

namespace {

using Trace = std::vector<std::pair<Tick, Logic>>;

// Every change of one net up to and including `end`, tick by tick.
Trace trace(Simulator &sim, NetId net, Tick end) {
  Trace changes;
  Logic last = sim.net(net);
  for (Tick t = sim.now() + 1; t <= end; ++t) {
    REQUIRE(sim.runUntil(t, 100000).reachedTime);
    if (sim.net(net) != last) changes.emplace_back(t, last = sim.net(net));
  }
  return changes;
}

void runTo(Simulator &sim, Tick t) { REQUIRE(sim.runUntil(t, 100000).reachedTime); }

} // namespace

TEST_CASE("a change appears at the exact expected time") {
  Circuit c;
  const auto in = c.input(L0);
  const NetId first = c.gate("not", {in.net}, 3), second = c.gate("buffer", {first}, 7);
  Simulator sim = c.simulator();
  runTo(sim, 100);
  sim.setInput(in.id, L1); // reaches in.net at 101
  Simulator copy = sim;
  CHECK(trace(sim, first, 200) == Trace{{104, L0}});
  CHECK(trace(copy, second, 200) == Trace{{111, L0}});
}

TEST_CASE("static hazard gives a one-unit glitch") {
  Circuit c;
  const auto a = c.input(L0);
  const NetId out = c.gate("and", {a.net, c.gate("not", {a.net})});
  Simulator sim = c.simulator();
  runTo(sim, 10);
  sim.setInput(a.id, L1); // a rises at 11, NOT a falls at 12
  CHECK(trace(sim, out, 30) == Trace{{12, L1}, {13, L0}});
  sim.setInput(a.id, L0); // no glitch on the falling edge
  CHECK(trace(sim, out, 50).empty());
}

TEST_CASE("a pulse shorter than the gate delay is filtered") {
  const auto pulse = [](Tick width) {
    Circuit c;
    const auto in = c.input(L0);
    const NetId out = c.gate("buffer", {in.net}, 5);
    Simulator sim = c.simulator();
    runTo(sim, 20);
    sim.setInput(in.id, L1);
    Trace changes = trace(sim, out, 20 + width);
    sim.setInput(in.id, L0);
    for (const auto &change : trace(sim, out, 60)) changes.push_back(change);
    return changes;
  };
  CHECK(pulse(1).empty());
  CHECK(pulse(4).empty());
  // A pulse as long as the delay passes, moved by switch (1) and gate (5).
  CHECK(pulse(5) == Trace{{26, L1}, {31, L0}});
  CHECK(pulse(8) == Trace{{26, L1}, {34, L0}});
}

TEST_CASE("a pending change keeps its time when it is confirmed") {
  Circuit c;
  const auto a = c.input(L1), b = c.input(L1);
  const NetId out = c.gate("and", {a.net, b.net}, 5);
  Simulator sim = c.simulator();
  runTo(sim, 20);
  sim.setInput(a.id, L0); // a falls at 21, so the output falls at 26
  runTo(sim, 23);
  sim.setInput(b.id, L0); // b falls at 24 and must not delay that
  CHECK(trace(sim, out, 60) == Trace{{26, L0}});
}

TEST_CASE("simultaneous input changes cause one evaluation and no glitch") {
  Circuit c;
  const auto a = c.input(L0), b = c.input(L1);
  const NetId out = c.gate("xor", {a.net, b.net});
  Simulator sim = c.simulator();
  runTo(sim, 10);
  sim.setInput(a.id, L1);
  sim.setInput(b.id, L0);
  CHECK(trace(sim, out, 30).empty());
}

TEST_CASE("clock has exact edges and settles between them") {
  Circuit c;
  const NetId clk = c.net();
  c.add("clock", {clk}, {.halfPeriod = 4});
  const NetId inverted = c.gate("not", {clk});
  Simulator sim = c.simulator();
  Simulator copy = sim;
  CHECK(trace(sim, clk, 14) == Trace{{1, L0}, {5, L1}, {9, L0}, {13, L1}});
  settle(copy);
  CHECK(copy.now() == 2);
  CHECK(copy.net(inverted) == L1);
}

TEST_CASE("reset starts again but keeps the switch positions") {
  Circuit c;
  const auto in = c.input(L0);
  const NetId clk = c.net();
  c.add("clock", {clk}, {.halfPeriod = 3});
  const NetId out = c.gate("and", {in.net, clk});
  Simulator sim = c.simulator();
  sim.setInput(in.id, L1);
  const Trace first = trace(sim, out, 40);
  sim.reset();
  CHECK(sim.now() == 0);
  CHECK(sim.net(out) == LX);
  CHECK(sim.net(in.net) == LX);
  CHECK(trace(sim, out, 40) == first);
  CHECK_FALSE(first.empty());
}

TEST_CASE("runUntil stops when the budget is used up and can continue") {
  Circuit c;
  const NetId clk = c.net();
  c.add("clock", {clk}, {.halfPeriod = 1});
  Simulator sim = c.simulator();
  const RunResult stopped = sim.runUntil(1'000'000, 100);
  CHECK_FALSE(stopped.reachedTime);
  CHECK(stopped.events >= 100);
  CHECK(stopped.events <= 101); // at most one more time step: output and timer
  CHECK(sim.now() < 1'000'000);

  const Tick before = sim.now();
  CHECK_FALSE(sim.runUntil(1'000'000, 0).reachedTime);
  CHECK(sim.now() == before);
  CHECK(sim.runUntil(before + 10, 100).reachedTime);
  CHECK(sim.now() == before + 10);
}

TEST_CASE("stepping goes from one visible change to the next") {
  Circuit c;
  const auto in = c.input(L0);
  const NetId a = c.gate("not", {in.net}, 3), b = c.gate("not", {a}, 4);
  Simulator sim = c.simulator();
  const auto next = [&] { return sim.stepToChange() ? sim.now() : Tick{0}; };
  CHECK(next() == 1);
  CHECK(next() == 4);
  CHECK(next() == 8);
  CHECK(sim.net(b) == L0);
  CHECK(next() == 0); // nothing left
  sim.setInput(in.id, L1);
  CHECK(next() == 9);
  CHECK(next() == 12);
  CHECK(next() == 16);

  Circuit clocked;
  const NetId clk = clocked.net();
  clocked.add("clock", {clk}, {.halfPeriod = 50});
  Simulator clock = clocked.simulator();
  for (const Tick expected : {1, 51, 101}) { // the timer alone is no step
    REQUIRE(clock.stepToChange());
    CHECK(clock.now() == expected);
  }
}

TEST_CASE("the engine knows since when it is busy") {
  Circuit c;
  const auto enable = c.input(L0);
  const NetId a = c.net();
  c.gateTo(a, "nand", {enable.net, c.gate("not", {c.gate("not", {a})})});
  Simulator sim = c.simulator();
  runTo(sim, 100);
  CHECK(sim.lastSettled() == 100);
  sim.setInput(enable.id, L1);
  runTo(sim, 500);
  CHECK(sim.lastSettled() == 100);
  sim.setInput(enable.id, L0);
  runTo(sim, 600);
  CHECK(sim.lastSettled() == 600);
}

TEST_CASE("changes of watched nets are recorded at their exact time") {
  Circuit c;
  const auto a = c.input();
  const NetId n = c.net(), y = c.net();
  c.add("not", {a.net, n});
  c.add("and", {a.net, n, y});
  Simulator sim = c.simulator();
  settle(sim);
  CHECK(sim.takeChanges().empty()); // nothing is watched yet
  sim.watch({a.net, y});
  sim.setInput(a.id, L1);
  const Tick start = sim.now();
  settle(sim);
  // The static hazard: one unit wide.
  CHECK(sim.takeChanges() == std::vector<NetChange>{{start + 1, a.net, L1}, {start + 2, y, L1}, {start + 3, y, L0}});
  CHECK(sim.takeChanges().empty());
  sim.setInput(a.id, L0);
  settle(sim);
  sim.reset();
  CHECK(sim.takeChanges().empty()); // belongs to the time before the reset
  CHECK_THROWS_AS(sim.watch({NetId{99}}), std::out_of_range);
}
