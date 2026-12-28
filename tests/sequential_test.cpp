// SPDX-License-Identifier: GPL-3.0-or-later
#include "circuit.h"

#include <random>

using namespace test;

namespace {

// One component with a switch on every input.
struct Bench {
  Circuit c;
  std::vector<Circuit::Input> in;
  NetId q = c.net(), notQ = c.net();
  Simulator sim;

  Bench(std::string_view type, std::size_t inputs, std::size_t connected) : sim(build(type, inputs, connected)) { settle(sim); }
  Bench(std::string_view type, std::size_t inputs) : Bench(type, inputs, inputs) {}

  Simulator build(std::string_view type, std::size_t inputs, std::size_t connected) {
    std::vector<NetId> pins;
    for (std::size_t i = 0; i < inputs; ++i) {
      if (i < connected) in.push_back(c.input());
      pins.push_back(i < connected ? in.back().net : kNoNet);
    }
    pins.push_back(q);
    pins.push_back(notQ);
    c.add(type, pins);
    return c.simulator();
  }
  // Changes all inputs at the same time; returns Q.
  Logic set(const std::vector<Logic> &values) {
    for (std::size_t i = 0; i < values.size(); ++i) sim.setInput(in[i].id, values[i]);
    settle(sim);
    CHECK(sim.net(notQ) == invert(sim.net(q)));
    return sim.net(q);
  }
  // A full clock pulse with the other inputs steady; the clock is input 1.
  Logic pulse(std::vector<Logic> values) {
    values[1] = L0;
    set(values);
    values[1] = L1;
    set(values);
    values[1] = L0;
    return set(values);
  }
};

} // namespace

TEST_CASE("SR latch") {
  Bench b("srlatch", 2);
  CHECK(b.set({L0, L0}) == LX); // nothing stored yet
  CHECK(b.set({L1, L0}) == L1);
  CHECK(b.set({L0, L0}) == L1);
  CHECK(b.set({L0, L1}) == L0);
  CHECK(b.set({L0, L0}) == L0);
  CHECK(b.set({L0, LX}) == L0); // a reset would change nothing
  CHECK(b.set({LX, L0}) == LX);
  CHECK(b.set({L1, L0}) == L1);
  CHECK(b.set({L1, L1}) == LX); // not allowed
  CHECK(b.set({L0, L0}) == LX);
  CHECK(b.set({L0, L1}) == L0);
  CHECK(b.set({LZ, L0}) == LX); // an open input is unknown
}

TEST_CASE("D latch follows D while enabled") {
  Bench b("dlatch", 2);
  CHECK(b.set({L1, L0}) == LX);
  CHECK(b.set({L1, L1}) == L1);
  CHECK(b.set({L0, L1}) == L0);
  CHECK(b.set({L1, L1}) == L1);
  CHECK(b.set({L1, L0}) == L1);
  CHECK(b.set({L0, L0}) == L1); // holds
  CHECK(b.set({L1, LX}) == L1); // the same either way
  CHECK(b.set({L0, LX}) == LX);
  CHECK(b.set({LX, L1}) == LX);
}

TEST_CASE("D flip-flop takes D on the rising edge only") {
  Bench b("dff", 4, 2); // set and reset are not connected
  CHECK(b.set({L1, L0}) == LX);
  CHECK(b.set({L1, L1}) == L1);
  CHECK(b.set({L0, L1}) == L1); // the level does nothing
  CHECK(b.set({L0, L0}) == L1); // nor does the falling edge
  CHECK(b.set({L1, L0}) == L1);
  CHECK(b.set({L0, L0}) == L1);
  CHECK(b.set({L0, L1}) == L0);
  CHECK(b.pulse({LX, L0}) == LX);
  CHECK(b.pulse({L1, L0}) == L1);
  CHECK(b.set({L1, LX}) == L1); // perhaps an edge, but D is stored already
  CHECK(b.set({L0, L0}) == L1);
  CHECK(b.set({L0, LX}) == LX);
}

TEST_CASE("a clock that stays unknown can still rise") {
  Bench b("dff", 4, 2);
  CHECK(b.pulse({L1, L0}) == L1);
  CHECK(b.set({L1, LX}) == L1);
  CHECK(b.set({L0, LX}) == LX); // only D changed

  Bench fromHigh("dff", 4, 2);
  CHECK(fromHigh.pulse({L1, L0}) == L1);
  CHECK(fromHigh.set({L0, L0}) == L1);
  CHECK(fromHigh.set({L1, L1}) == L1);
  CHECK(fromHigh.set({L0, L1}) == L1);
  CHECK(fromHigh.set({L0, LX}) == LX); // may fall and rise again
}

TEST_CASE("set and reset of a flip-flop need no clock") {
  for (const auto &[type, inputs] : {std::pair{"dff", 4}, {"tff", 4}, {"jkff", 5}}) {
    CAPTURE(type);
    const auto n = static_cast<std::size_t>(inputs);
    Bench b(type, n);
    const auto with = [&](Logic clock, Logic set, Logic reset) {
      std::vector<Logic> v(n, L0);
      v[1] = clock;
      v[n - 2] = set;
      v[n - 1] = reset;
      return b.set(v);
    };
    CHECK(with(L0, L0, L0) == LX);
    CHECK(with(L0, L1, L0) == L1);
    CHECK(with(L0, L0, L0) == L1);
    CHECK(with(L0, L0, L1) == L0);
    CHECK(with(L0, L1, L0) == L1);
    CHECK(with(L1, L1, L0) == L1); // stronger than an edge
    CHECK(with(L1, LZ, L1) == L0); // not driven: inactive
    CHECK(with(L1, LZ, LZ) == L0);
    CHECK(with(L1, L0, LX) == L0);
    CHECK(with(L1, LX, L0) == LX);
    CHECK(with(L1, L0, L1) == L0);
    CHECK(with(L1, L1, L1) == LX);
    CHECK(with(L1, L0, L0) == LX);
  }
}

TEST_CASE("JK flip-flop") {
  Bench b("jkff", 5, 3);
  CHECK(b.pulse({L1, L0, L1}) == LX); // toggles an unknown value
  CHECK(b.pulse({L0, L0, L1}) == L0);
  CHECK(b.pulse({L0, L0, L0}) == L0);
  CHECK(b.pulse({L1, L0, L0}) == L1);
  CHECK(b.pulse({L0, L0, L0}) == L1);
  CHECK(b.pulse({L1, L0, L1}) == L0);
  CHECK(b.pulse({L1, L0, L1}) == L1);
  CHECK(b.pulse({LX, L0, L0}) == L1); // J does not matter at 1
  CHECK(b.pulse({L1, L0, LX}) == LX);
  CHECK(b.pulse({L1, L0, L0}) == L1); // known again without a reset
}

TEST_CASE("T flip-flop") {
  Bench b("tff", 4);
  CHECK(b.pulse({L1, L0, L0, L0}) == LX);
  CHECK(b.set({L1, L0, L0, L1}) == L0);
  for (int i = 1; i <= 6; ++i) CHECK(b.pulse({L1, L0, L0, L0}) == fromBool(i % 2 == 1));
  CHECK(b.pulse({L0, L0, L0, L0}) == L0);
  CHECK(b.pulse({LX, L0, L0, L0}) == LX);
}

TEST_CASE("the output of a flip-flop changes one delay after the edge") {
  Circuit c;
  const auto d = c.input(L1), clock = c.input(L0), reset = c.input(L1);
  const NetId q = c.net();
  c.add("dff", {d.net, clock.net, kNoNet, reset.net, q, kNoNet}, {.delay = 5});
  Simulator sim = c.simulator();
  settle(sim);
  sim.setInput(reset.id, L0);
  settle(sim);
  CHECK(sim.net(q) == L0);
  const Tick start = sim.now();
  sim.setInput(clock.id, L1); // on the net at start + 1
  sim.runUntil(start + 5, 1000);
  CHECK(sim.net(q) == L0);
  sim.runUntil(start + 6, 1000);
  CHECK(sim.net(q) == L1);
}

TEST_CASE("a chain of flip-flops moves one place per edge") {
  Circuit c;
  const auto data = c.input(), clock = c.input(), reset = c.input(L1);
  std::vector<NetId> q;
  for (int i = 0; i < 5; ++i) {
    q.push_back(c.net());
    c.add("dff", {i == 0 ? data.net : q[static_cast<std::size_t>(i) - 1], clock.net, kNoNet, reset.net, q.back(), kNoNet});
  }
  Simulator sim = c.simulator();
  settle(sim);
  sim.setInput(reset.id, L0);
  settle(sim);
  const std::string bits = "1011001110";
  for (std::size_t step = 0; step < bits.size(); ++step) {
    sim.setInput(data.id, fromBool(bits[step] == '1'));
    settle(sim);
    sim.setInput(clock.id, L1);
    settle(sim);
    sim.setInput(clock.id, L0);
    settle(sim);
    for (std::size_t i = 0; i < q.size(); ++i) CHECK(sim.net(q[i]) == fromBool(step >= i && bits[step - i] == '1'));
  }
}

TEST_CASE("flip-flops divide a clock") {
  Circuit c;
  const NetId one = c.net(), clock = c.net();
  c.add("const1", {one});
  c.add("clock", {clock}, {.halfPeriod = 50});
  const auto reset = c.input(L1);
  std::vector<NetId> q;
  NetId next = clock;
  for (int i = 0; i < 3; ++i) {
    q.push_back(c.net());
    const NetId notQ = c.net();
    c.add("tff", {one, next, kNoNet, reset.net, q.back(), notQ});
    next = notQ;
  }
  Simulator sim = c.simulator();
  sim.runUntil(20, 1000);
  sim.setInput(reset.id, L0);
  for (int count = 0; count < 20; ++count) { // rising edges at 51, 151, ...
    sim.runUntil(static_cast<Tick>(40 + 100 * count), 100'000);
    for (int bit = 0; bit < 3; ++bit) CHECK(sim.net(q[static_cast<std::size_t>(bit)]) == fromBool(count >> bit & 1));
  }
}

// X must stand for every possible value: if the result is known, each way to
// replace the X inputs by 0 and 1 has to give the same result.
TEST_CASE("unknown inputs never give a wrong known value") {
  int known = 0, unknown = 0;
  for (const auto &[type, count] : {std::pair{"srlatch", 2}, {"dlatch", 2}, {"dff", 4}, {"tff", 4}, {"jkff", 5}}) {
    const auto inputs = static_cast<std::size_t>(count);
    int wrong = 0;
    for (std::uint32_t seed = 0; seed < 250; ++seed) {
      std::mt19937 rng(seed);
      constexpr std::size_t kSteps = 8;
      std::vector<std::vector<Logic>> plan(kSteps, std::vector<Logic>(inputs));
      std::vector<std::pair<std::size_t, std::size_t>> open;
      for (std::size_t s = 0; s < kSteps; ++s)
        for (std::size_t i = 0; i < inputs; ++i) {
          // Set and reset of the flip-flops are active less often.
          const bool force = inputs > 2 && i + 2 >= inputs;
          plan[s][i] = fromBool(rng() % (force ? 5 : 2) == 0);
          if (s > 1 && open.size() < 4 && rng() % 10 == 0) {
            plan[s][i] = LX;
            open.emplace_back(s, i);
          }
        }
      const auto run = [&](const std::vector<std::vector<Logic>> &values) {
        Bench b(type, inputs);
        std::vector<Logic> q;
        for (const auto &step : values) q.push_back(b.set(step));
        return q;
      };
      const std::vector<Logic> result = run(plan);
      for (std::uint32_t choice = 0; choice < 1u << open.size(); ++choice) {
        auto values = plan;
        for (std::size_t k = 0; k < open.size(); ++k) values[open[k].first][open[k].second] = fromBool(choice >> k & 1);
        const std::vector<Logic> exact = run(values);
        for (std::size_t s = 0; s < kSteps; ++s) wrong += result[s] != LX && result[s] != exact[s];
      }
      for (const Logic v : result) ++(v == LX ? unknown : known);
    }
    CAPTURE(type);
    CHECK(wrong == 0);
  }
  CHECK(known > 2000);
  CHECK(unknown > 500);
}

TEST_CASE("an unknown clock may rise more than once") {
  Circuit c;
  const auto clock = c.input(), reset = c.input(L1);
  std::vector<NetId> q;
  for (int i = 0; i < 4; ++i) q.push_back(c.net());
  c.add("counter4", {kNoNet, clock.net, reset.net, q[0], q[1], q[2], q[3], kNoNet});
  Simulator sim = c.simulator();
  settle(sim);
  sim.setInput(reset.id, L0);
  settle(sim);
  sim.setInput(clock.id, LX);
  settle(sim);
  for (const NetId net : q) CHECK(sim.net(net) == LX);
}
