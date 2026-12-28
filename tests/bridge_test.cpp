// SPDX-License-Identifier: GPL-3.0-or-later
// Digital and analog parts in one circuit.
#include "core/components.h"
#include "io/bridge.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <functional>
#include <limits>
#include <random>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using core::Logic;

namespace {

constexpr std::uint32_t kOpen = io::Circuit::kOpen;

const core::Registry &registry() {
  static const core::Registry all = [] {
    core::Registry r;
    core::registerComponents(r);
    return r;
  }();
  return all;
}

// Digital nets are below `digitalNets`, as in a circuit from a document.
struct Bench {
  io::Circuit circuit;
  std::optional<core::Simulator> digital;
  analog::Simulator analog;
  io::Bridge bridge;
  double longest = 1e-3;
  double ticksPerSecond = 1000;

  explicit Bench(std::uint32_t digitalNets) { circuit.digitalNets = circuit.netCount = digitalNets; }
  core::ComponentId logic(const char *type, std::vector<std::uint32_t> nets, core::Params params = {}) {
    const auto id = static_cast<std::uint32_t>(circuit.parts.size());
    circuit.parts.push_back({id + 1, type, params, std::move(nets)});
    return core::ComponentId{id};
  }
  std::size_t part(const char *type, std::vector<std::uint32_t> nets, std::vector<double> values = {}, double setting = 0) {
    const analog::PartType *found = analog::findPartType(type);
    REQUIRE(found);
    if (values.empty())
      for (const analog::Parameter &p : found->parameters) values.push_back(p.standard);
    for (const std::uint32_t net : nets)
      if (net != kOpen) circuit.netCount = std::max(circuit.netCount, net + 1);
    circuit.analogParts.push_back({found, std::move(values), setting, std::move(nets)});
    circuit.analogItems.push_back(static_cast<io::ItemId>(1000 + circuit.analogItems.size()));
    return circuit.analogParts.size() - 1;
  }
  void start() {
    digital.emplace(io::buildNetlist(circuit, registry()));
    bridge = io::Bridge(circuit, registry());
    std::vector<analog::Part> parts = circuit.analogParts;
    for (analog::Part &p : bridge.parts(*digital)) parts.push_back(std::move(p));
    analog.setLongestStep(longest);
    analog.setCircuit(std::move(parts), circuit.netCount);
    bridge.restart(*digital, analog);
    bridge.takeVoltages(*digital, analog);
  }
  void run(double seconds, const std::function<void(double)> &observe = {}) {
    bridge.run(*digital, analog, seconds, {ticksPerSecond, observe, {}});
    REQUIRE(analog.solution().faults.empty());
  }
  void set(std::size_t contact, double setting) {
    std::vector<analog::Part> parts = analog.parts();
    parts[contact].setting = setting;
    analog.setCircuit(std::move(parts), circuit.netCount);
    bridge.takeVoltages(*digital, analog);
  }
  Logic net(std::uint32_t n) const { return digital->net(core::NetId{n}); }
  double volts(std::uint32_t n) const { return analog.solution().voltages.at(n).value_or(std::numeric_limits<double>::quiet_NaN()); }
  double amps(std::size_t p, std::size_t pin = 0) const { return analog.solution().parts.at(p).currents.at(pin); }
};

} // namespace

TEST_CASE("a gate drives an LED through a transistor") {
  // Switch on net 0, inverter to net 1, which leads to the base resistor.
  Bench b(2);
  const auto lever = b.logic("switch", {0});
  b.logic("not", {0, 1});
  b.part("ground", {2});
  b.part("vsource", {3, 2}, {9});
  b.part("resistor", {1, 4}, {4700});
  const auto t = b.part("npn", {4, 5, 2});
  const auto led = b.part("lightdiode", {6, 5});
  b.part("resistor", {3, 6}, {330});
  b.start();
  b.run(0.1);
  CHECK(b.net(1) == Logic::One);
  // 5 V behind 50 ohms.
  CHECK_THAT(b.amps(t, 0), WithinRel((5 - 0.75) / 4750, 0.02));
  CHECK_THAT(b.amps(led), WithinRel((9 - 2 - 0.1) / 330, 0.02));
  b.digital->setInput(lever, Logic::One);
  b.run(0.1);
  CHECK(b.net(1) == Logic::Zero);
  CHECK(std::abs(b.amps(led)) < 1e-6);
}

TEST_CASE("a voltage becomes a level with a gap in between") {
  Bench b(2);
  b.logic("not", {0, 1});
  b.part("ground", {2});
  const auto source = b.part("vsource", {0, 2}, {0});
  b.start();
  const auto level = [&](double volts) {
    std::vector<analog::Part> parts = b.analog.parts();
    parts[source].values[0] = volts;
    b.analog.setCircuit(std::move(parts), b.circuit.netCount);
    b.bridge.takeVoltages(*b.digital, b.analog);
    b.run(0.01);
    CHECK(b.net(1) == core::invert(b.net(0)));
    return b.net(0);
  };
  CHECK(level(0) == Logic::Zero);
  CHECK(level(2.9) == Logic::Zero);
  CHECK(level(3.1) == Logic::One);
  CHECK(level(2.1) == Logic::One);
  CHECK(level(1.9) == Logic::Zero);
  CHECK(level(-4) == Logic::Zero);

  Bench middle(2); // never anything else: not known
  middle.logic("not", {0, 1});
  middle.part("ground", {2});
  middle.part("vsource", {0, 2}, {2.5});
  middle.start();
  middle.run(0.01);
  CHECK(middle.net(0) == Logic::X);
}

TEST_CASE("a switch and a pull resistor give a level") {
  Bench b(2);
  b.logic("not", {0, 1});
  b.part("ground", {2});
  b.part("vsource", {3, 2}, {5});
  b.part("resistor", {3, 0}, {10'000});
  const auto contact = b.part("contact", {0, 2});
  b.start();
  b.run(0.01);
  CHECK(b.net(1) == Logic::Zero);
  b.set(contact, 1);
  b.run(0.01);
  CHECK(b.net(1) == Logic::One);

  Bench open(2); // nothing holds the input
  open.logic("not", {0, 1});
  open.part("contact", {0, 2});
  open.part("vsource", {2, 3}, {5});
  open.part("ground", {3});
  open.start();
  open.run(0.01);
  CHECK(open.net(0) == Logic::Z);
  CHECK(open.net(1) == Logic::X);
}

TEST_CASE("open collectors, digital pull resistors and outputs that let go") {
  Bench b(3);
  const auto lever = b.logic("switch", {0});
  b.logic("notoc", {0, 1});
  b.logic("pullup", {1});
  b.logic("not", {1, 2});
  b.part("ground", {3});
  const auto load = b.part("resistor", {1, 3}, {40'000});
  b.start();
  b.run(0.1);
  CHECK_THAT(b.volts(1), WithinRel(4.0, 1e-6)); // 10 kohm to 5 V
  CHECK(b.net(2) == Logic::Zero);
  b.digital->setInput(lever, Logic::One);
  b.run(0.1);
  CHECK_THAT(b.volts(1), WithinRel(5 * 50.0 / 10050, 0.01));
  CHECK(b.net(2) == Logic::One);
  CHECK(b.amps(load) > 0);
  CHECK(b.bridge.items() == std::vector<io::ItemId>{2, 3});
}

TEST_CASE("an oscillator of an inverter, a resistor and a capacitor") {
  Bench b(2);
  b.ticksPerSecond = 1e5;
  b.logic("not", {0, 1});
  b.part("ground", {2});
  b.part("resistor", {1, 0}, {10'000});
  b.part("capacitor", {0, 2}, {1e-6});
  b.start();
  std::vector<double> rises;
  Logic last = Logic::X;
  b.run(0.1, [&](double) {
    const Logic now = b.volts(1) > 2.5 ? Logic::One : Logic::Zero;
    if (last == Logic::Zero && now == Logic::One) rises.push_back(b.analog.time());
    last = now;
  });
  REQUIRE(rises.size() > 8);
  // From 2 V to 3 V and back, each with ln(1.5).
  CHECK_THAT((rises[7] - rises[1]) / 6, WithinRel(2 * 10'050 * 1e-6 * std::log(1.5), 0.02));
}

TEST_CASE("a counter counts the periods of a sine") {
  Bench b(7);
  b.part("ground", {7});
  b.part("sine", {0, 7}, {5, 50, 0});
  b.logic("counter4", {5, 0, 6, 1, 2, 3, 4, kOpen});
  const auto enable = b.logic("switch", {5}, {.initial = Logic::One}), clear = b.logic("switch", {6}, {.initial = Logic::One});
  b.start();
  b.run(0.03);
  b.digital->setInput(clear, Logic::Zero);
  const auto count = [&] {
    int value = 0;
    for (std::uint32_t bit = 0; bit < 4; ++bit) {
      REQUIRE(b.net(1 + bit) != Logic::X);
      value += (b.net(1 + bit) == Logic::One) << bit;
    }
    return value;
  };
  b.run(0.001);
  CHECK(count() == 0);
  b.run(0.22); // to 0.251 s; rising edges at 0.04, 0.06 ... 0.24 and a little
  CHECK(count() == 11);
  b.digital->setInput(enable, Logic::Zero);
  b.run(0.1);
  CHECK(count() == 11);
}

TEST_CASE("a clock behind a filter, for every length of the slices") {
  const auto result = [](int slices) {
    Bench b(2);
    b.logic("clock", {0});
    b.logic("not", {0, 1});
    b.part("ground", {2});
    b.part("resistor", {0, 3}, {1000});
    b.part("capacitor", {3, 2}, {1e-4});
    b.start();
    std::vector<double> peaks;
    double sum = 0;
    for (int i = 0; i < slices; ++i) b.run(4.0 / slices, [&](double length) { sum += length * b.volts(3); });
    return std::tuple(b.volts(3), sum, b.net(1), b.digital->now());
  };
  const auto [volts, sum, level, now] = result(1);
  // Half of the time 5 V, whatever the filter does. The clock begins at 0.
  CHECK_THAT(sum / 4, WithinAbs(2.5, 0.15));
  for (const int slices : {7, 100, 1003}) {
    CAPTURE(slices);
    const auto [v, s, l, n] = result(slices);
    CHECK_THAT(v, WithinAbs(volts, 1e-6));
    CHECK_THAT(s, WithinRel(sum, 1e-3));
    CHECK(l == level);
    CHECK(n + 2 >= now);
  }
}

TEST_CASE("a held net ignores its outputs") {
  core::NetlistBuilder builder;
  const core::NetId a = builder.addNet(), y = builder.addNet();
  const auto lever = builder.addComponent(registry().get("switch"), {}, {a});
  const auto inverter = builder.addComponent(registry().get("not"), {}, {a, y});
  core::Simulator s(builder.build());
  CHECK(s.nextEvent() == core::Tick{0});
  s.runUntil(10, 1000);
  CHECK(s.net(y) == Logic::One);
  CHECK_FALSE(s.nextEvent());
  s.watch({a});
  s.takeChanges();
  s.hold(a, Logic::One);
  CHECK(s.nextEvent() == core::Tick{10});
  s.runUntil(20, 1000);
  CHECK(s.net(y) == Logic::Zero);
  CHECK(s.driven(lever, 0) == Logic::Zero);
  CHECK(s.driven(inverter, 0) == Logic::Zero);
  CHECK(s.takeChanges() == std::vector<core::NetChange>{{10, a, Logic::One}});
  s.setInput(lever, Logic::One);
  s.setInput(lever, Logic::Zero);
  s.runUntil(30, 1000);
  CHECK(s.net(a) == Logic::One);
  s.reset();
  s.runUntil(5, 1000);
  CHECK(s.net(y) == Logic::Zero);
  CHECK_THROWS(s.hold(core::NetId{9}, Logic::One));
  CHECK_THROWS(s.driven(lever, 1));
}

TEST_CASE("random circuits of both sorts run and keep their levels") {
  std::mt19937 random(7);
  const auto pick = [&random](std::uint32_t count) { return static_cast<std::uint32_t>(random() % count); };
  int solved = 0;
  for (int round = 0; round < 150; ++round) {
    CAPTURE(round);
    constexpr std::uint32_t kDigital = 6, kNets = 9; // net 9 is ground
    Bench b(kDigital);
    b.logic("clock", {0}, {.halfPeriod = 5 + pick(20)});
    for (std::uint32_t net = 1; net < kDigital; ++net) {
      const char *const types[] = {"nand", "xor", "nandoc", "tristate"};
      b.logic(types[pick(4)], {pick(kDigital), pick(kDigital), net});
    }
    b.part("ground", {kNets});
    for (int i = 0; i < 8; ++i) {
      const std::uint32_t from = pick(kNets + 1), to = pick(kNets + 1);
      if (from == to) continue;
      switch (pick(4)) {
      case 0: b.part("capacitor", {from, to}, {1e-7 * (1 + pick(100))}); break;
      case 1: b.part("diode", {from, to}); break;
      default: b.part("resistor", {from, to}, {100.0 * (1 + pick(1000))});
      }
    }
    b.start();
    bool allSolved = true;
    for (int slice = 0; slice < 5; ++slice) {
      b.bridge.run(*b.digital, b.analog, 0.03, {b.ticksPerSecond, {}, {}});
      allSolved = allSolved && b.analog.solution().faults.empty();
      CHECK_THAT(b.analog.time(), WithinAbs(0.03 * (slice + 1), 1.1e-3)); // the last step may wait
      for (const std::uint32_t net : b.bridge.nets()) {
        const auto volts = b.analog.solution().voltages.at(net);
        CAPTURE(net, volts.value_or(-99));
        if (b.net(net) == Logic::One) CHECK((volts && *volts >= 2));
        if (b.net(net) == Logic::Zero) CHECK((volts && *volts <= 3));
        if (b.net(net) == Logic::Z) CHECK_FALSE(volts);
      }
    }
    solved += allSolved;
  }
  CHECK(solved > 140);
}
