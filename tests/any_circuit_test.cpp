// SPDX-License-Identifier: GPL-3.0-or-later
// Circuits of any parts, wired and used at random: nothing may break or hang, and
// what the program shows has to be a number.
#include "analog/part_type.h"
#include "edit.h"
#include "examples.h"
#include "io/project_file.h"
#include "simulation.h"
#include "symbols.h"

#include <catch2/catch_test_macros.hpp>

#include <QElapsedTimer>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using namespace app;
using io::ItemId;
using io::WireEnd;

namespace {

// By hand: ANY_CIRCUITS=5000 for more of them, ANY_FIRST=300 to begin later and
// ANY_SHOW=1 to print them and the slowest.
int number(const char *name, int otherwise) { return qEnvironmentVariableIsSet(name) ? qEnvironmentVariableIntValue(name) : otherwise; }

struct Any {
  std::mt19937 random;
  std::vector<std::string> types = {}, sources = {};
  std::vector<io::Component> programs = {}; // of the examples

  explicit Any(unsigned seed) : random(seed) {
    for (const Symbol &symbol : symbols()) types.push_back(symbol.type);
    sources = {"battery", "square", "sine", "vsource", "isource", "clock", "switch"};
    for (const Example &example : examples())
      for (const auto &[id, c] : example.build().components)
        if (!c.code.empty()) programs.push_back(c);
  }
  std::size_t below(std::size_t n) { return std::uniform_int_distribution<std::size_t>(0, n - 1)(random); }
  bool once(std::size_t in) { return below(in) == 0; }

  io::Document circuit(const core::Registry &registry) {
    io::Document doc;
    std::vector<WireEnd> pins, grounds;
    const auto add = [&](const std::string &type) {
      const int n = static_cast<int>(doc.components.size());
      const ItemId id = edit::addComponent(doc, type, {(n % 6) * 30, (n / 6) * 40});
      io::Component &c = doc.components.at(id);
      if (const analog::PartType *part = analog::findPartType(type))
        for (std::size_t i = 0; i < c.values.size(); ++i)
          if (const analog::Parameter &p = part->parameters[i]; once(4)) // the ends, or anything between
            c.values[i] = once(4) ? p.low : once(3) ? p.high : p.low + (p.high - p.low) * std::pow(std::uniform_real_distribution<double>(0, 1)(random), 6);
      if (io::findBoard(type) && !programs.empty()) {
        const io::Component &from = programs[below(programs.size())];
        c.code = from.code, c.moreCode = from.moreCode;
      }
      for (std::uint32_t pin = 0; pin < io::pinCount(c, registry); ++pin) (type == "ground" ? grounds : pins).push_back(WireEnd::ofPin(id, pin));
      return id;
    };
    if (!once(6)) add("ground");
    for (std::size_t n = 1 + below(3); n > 0; --n) add(sources[below(sources.size())]);
    for (std::size_t n = 1 + below(9); n > 0; --n) add(types[below(types.size())]);
    for (std::size_t n = pins.size() + below(pins.size() + 1); n > 0 && pins.size() > 1; --n) {
      const WireEnd a = pins[below(pins.size())], b = !grounds.empty() && once(4) ? grounds[below(grounds.size())] : pins[below(pins.size())];
      if (a != b) doc.wires[doc.nextId++] = {.a = a, .b = b, .bends = {}};
    }
    return doc;
  }
};

} // namespace

TEST_CASE("any circuit of any parts runs without breaking", "[any]") {
#ifdef NDEBUG
  constexpr int kUsual = 300;
#else
  constexpr int kUsual = 40; // a Debug build is about ten times as slow
#endif
  const int first = number("ANY_FIRST", 0), count = number("ANY_CIRCUITS", kUsual), show = number("ANY_SHOW", 0);
  double longest = 0;
  int slowest = -1, unsolvable = 0;
  for (int round = first; round < first + count; ++round) {
    Any any(static_cast<unsigned>(round));
    Simulation sim;
    sim.setRunning(false);
    const io::Document doc = any.circuit(sim.registry());
    CAPTURE(round);
    INFO(io::toJson(doc));
    if (show) std::printf("%d: %s\n", round, io::toJson(doc).c_str()), std::fflush(stdout);
    REQUIRE(io::fromJson(io::toJson(doc), sim.registry()) == doc);
    sim.setDocument(doc);
    std::vector<ItemId> ids;
    std::vector<Probe> probes;
    for (const auto &[id, c] : doc.components) {
      ids.push_back(id);
      probes.push_back({.item = id, .quantity = any.once(2) ? Probe::Quantity::Voltage : Probe::Quantity::Current});
    }
    probes.resize(std::min<std::size_t>(probes.size(), 4));
    sim.setProbes(probes);
    bool failed = false;
    if (any.once(2)) sim.setAnalogSpeed(std::pow(10.0, -static_cast<double>(any.below(7))));
    for (int frame = 0; frame < 12; ++frame) {
      const ItemId id = ids[any.below(ids.size())];
      switch (any.below(8)) {
      case 0: sim.toggle(id); break;
      case 1: sim.pressButton(id); break;
      case 2: sim.releaseButton(id); break;
      case 3: sim.chooseNumber(id, static_cast<unsigned>(any.below(101))); break;
      case 4: sim.nextNumber(id); break;
      case 5:
        if (sim.hasKeys(id)) sim.pressKey(id, 1 + static_cast<unsigned>(any.below(16)));
        break;
      case 6:
        if (any.once(4)) sim.reset();
        break;
      default: break;
      }
      QElapsedTimer timer;
      timer.start();
      sim.advance(0.016);
      if (const double ms = static_cast<double>(timer.nsecsElapsed()) / 1e6; ms > longest) longest = ms, slowest = round;
      failed = failed || sim.problem() == Simulation::Problem::Unsolvable;
      for (const auto &[wire, ends] : doc.wires)
        if (const auto volts = sim.wireVoltage(wire)) REQUIRE(std::isfinite(*volts));
      for (const ItemId c : ids) {
        const std::string shown = sim.reading(c) + sim.details(c).toStdString();
        CAPTURE(c, shown);
        REQUIRE(std::isfinite(sim.load(c)));
        REQUIRE(shown.find("nan") == std::string::npos);
        REQUIRE(shown.find("inf") == std::string::npos);
      }
    }
    unsolvable += failed;
    if (failed && show) std::printf("round %d cannot be solved\n", round);
  }
  if (qEnvironmentVariableIsSet("ANY_CIRCUITS")) std::printf("longest frame %.1f ms, in round %d; %d could not be solved\n", longest, slowest, unsolvable);
}
