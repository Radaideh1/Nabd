// SPDX-License-Identifier: GPL-3.0-or-later
#include "circuit.h"

#include <stdexcept>

using namespace test;

TEST_CASE("registry rejects bad types") {
  Registry r;
  registerBasicComponents(r);
  CHECK(r.find("and") != nullptr);
  CHECK(r.find("nothing") == nullptr);
  CHECK_THROWS_AS(r.get("nothing"), std::invalid_argument);
  CHECK_THROWS_AS(registerBasicComponents(r), std::invalid_argument);
  CHECK_THROWS_AS(r.add({.id = "empty"}), std::invalid_argument);
  ComponentType noDelay = r.get("and");
  noDelay.id = "zero-delay";
  noDelay.defaultDelay = 0;
  CHECK_THROWS_AS(r.add(noDelay), std::invalid_argument);
}

TEST_CASE("builder rejects bad components and stays usable") {
  Circuit c;
  const NetId n = c.net();
  CHECK_THROWS_AS(c.add("and", {n, n}), std::invalid_argument);
  CHECK_THROWS_AS(c.add("and", {n, n}, {.inputs = 1}), std::invalid_argument);
  CHECK_THROWS_AS(c.add("and", std::vector<NetId>(10, n), {.inputs = 9}), std::invalid_argument);
  CHECK_THROWS_AS(c.add("not", {n, NetId{7}}), std::invalid_argument);
  CHECK_THROWS_AS(c.add("not", {n, n}, {.delay = kMaxDelay + 1}), std::invalid_argument);
  CHECK_THROWS_AS(c.add("clock", {n}, {.halfPeriod = 0}), std::invalid_argument);
  CHECK_THROWS_AS(c.add("clock", {n}, {.delay = 5, .halfPeriod = 4}), std::invalid_argument);
  c.add("const1", {n});
  Simulator sim = c.simulator();
  settle(sim);
  CHECK(sim.net(n) == L1);
}

TEST_CASE("only components with an external input accept setInput") {
  Circuit c;
  const NetId n = c.net();
  const ComponentId constant = c.add("const1", {n});
  Simulator sim = c.simulator();
  CHECK_THROWS_AS(sim.setInput(constant, L0), std::invalid_argument);
  CHECK_THROWS_AS(sim.setInput(ComponentId{99}, L0), std::invalid_argument);
}

TEST_CASE("an empty circuit runs") {
  Simulator sim = Circuit{}.simulator();
  settle(sim);
  CHECK(sim.runUntil(50, 0).reachedTime);
  CHECK(sim.now() == 50);
}

TEST_CASE("a new stateful component needs no change in the engine") {
  // Toggles its output on each rising edge of its input.
  Registry r;
  registerBasicComponents(r);
  r.add({.id = "toggle",
         .pins = [](const Params &) { return PinLayout{1, 1}; },
         .evaluate =
             [](EvalContext &c) {
               const bool high = c.in(0) == Logic::One;
               if (high && !c.state()[0]) c.state()[1] ^= 1;
               c.state()[0] = high;
               c.out(0, c.state()[1] ? Logic::One : Logic::Zero);
             },
         .stateWords = 2});
  Circuit c;
  const auto in = c.input(L0);
  const NetId q = c.net();
  c.builder.addComponent(r.get("toggle"), {}, {in.net, q});
  Simulator sim = c.simulator();
  settle(sim);
  for (int i = 1; i <= 4; ++i) {
    sim.setInput(in.id, L1);
    settle(sim);
    sim.setInput(in.id, L0);
    settle(sim);
    CHECK(sim.net(q) == fromBool(i % 2 == 1));
  }
}
