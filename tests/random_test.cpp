// SPDX-License-Identifier: GPL-3.0-or-later
// Random circuits with feedback, shared nets and mixed delays. They check that
// the order of construction does not matter, and compare the engine with a
// slow model that scans the whole circuit on every tick.
#include "circuit.h"

#include <algorithm>
#include <numeric>
#include <optional>
#include <random>

using namespace test;

namespace {

struct Part {
  std::string type;
  std::vector<std::uint32_t> in;
  std::uint32_t out;
  Tick delay;
  Logic value; // switches
};

struct Plan {
  std::uint32_t nets;
  std::vector<Part> parts; // the first kSwitches parts are switches
};

constexpr std::uint32_t kSwitches = 6;
constexpr Tick kTicks = 160;

// Not std::uniform_int_distribution: its results differ between libraries.
std::uint32_t pick(std::mt19937 &rng, std::uint32_t n) { return static_cast<std::uint32_t>(rng() % n); }

Plan randomPlan(std::mt19937 &rng) {
  static const char *const types[] = {"and", "or",  "nand",   "nor",     "xor",
                                      "xnor", "not", "buffer", "tristate"};
  Plan plan{kSwitches + 40, {}};
  for (std::uint32_t i = 0; i < kSwitches; ++i)
    plan.parts.push_back({"switch", {}, i, 1, kAll[pick(rng, 2)]});
  for (std::uint32_t i = 0; i < 40; ++i) {
    // Most parts have a net of their own. Too many shared nets would drown the
    // circuit in conflicts, where everything stays X and nothing is tested.
    const std::uint32_t out = kSwitches + (pick(rng, 10) == 0 ? pick(rng, 40) : i);
    Part p{types[pick(rng, 9)], {}, out, 1 + pick(rng, 6), L0};
    const bool single = p.type == "not" || p.type == "buffer";
    const std::uint32_t inputs = single ? 1 : p.type == "tristate" ? 2 : 2 + pick(rng, 3);
    // Mostly earlier nets, so that known values spread; sometimes feedback.
    for (std::uint32_t k = 0; k < inputs; ++k)
      p.in.push_back(pick(rng, 10) == 0 ? pick(rng, plan.nets) : pick(rng, kSwitches + i));
    plan.parts.push_back(std::move(p));
  }
  return plan;
}

// Which switch changes to which value at which tick.
struct Stimulus {
  Tick time;
  std::uint32_t part;
  Logic value;
};

std::vector<Stimulus> randomStimuli(std::mt19937 &rng) {
  std::vector<Stimulus> s;
  for (Tick t = 5; t < kTicks; t += 1 + pick(rng, 5))
    s.push_back({t, pick(rng, kSwitches), kAll[pick(rng, 8) == 0 ? 2 + pick(rng, 2) : pick(rng, 2)]});
  return s;
}

using History = std::vector<std::vector<Logic>>; // [tick][net]

History runEngine(const Plan &plan, const std::vector<Stimulus> &stimuli,
                  const std::vector<std::uint32_t> &partOrder, const std::vector<std::uint32_t> &netOrder) {
  Circuit c;
  std::vector<NetId> net(plan.nets);
  for (const std::uint32_t n : netOrder) net[n] = c.net();
  std::vector<ComponentId> id(plan.parts.size());
  for (const std::uint32_t i : partOrder) {
    const Part &p = plan.parts[i];
    std::vector<NetId> pins;
    for (const std::uint32_t n : p.in) pins.push_back(net[n]);
    pins.push_back(net[p.out]);
    id[i] = c.add(p.type, pins,
                  {.inputs = static_cast<std::uint32_t>(p.in.size()), .delay = p.delay, .initial = p.value});
  }
  Simulator sim = c.simulator();
  History history;
  auto next = stimuli.begin();
  for (Tick t = 0; t < kTicks; ++t) {
    if (!sim.runUntil(t, 1'000'000).reachedTime) FAIL("event budget used up at tick " << t);
    for (; next != stimuli.end() && next->time == t; ++next) sim.setInput(id[next->part], next->value);
    auto &row = history.emplace_back();
    for (const NetId n : net) row.push_back(sim.net(n));
  }
  return history;
}

Logic modelGate(const Part &p, const std::vector<Logic> &nets) {
  if (p.type == "switch") return p.value;
  int zeros = 0, ones = 0, unknown = 0;
  for (const std::uint32_t n : p.in) ++(nets[n] == L0 ? zeros : nets[n] == L1 ? ones : unknown);
  const auto maybeInverted = [&](Logic v, const char *inverted) {
    return p.type != inverted ? v : v == L0 ? L1 : v == L1 ? L0 : LX;
  };
  if (p.type == "and" || p.type == "nand") return maybeInverted(zeros ? L0 : unknown ? LX : L1, "nand");
  if (p.type == "or" || p.type == "nor") return maybeInverted(ones ? L1 : unknown ? LX : L0, "nor");
  if (p.type == "xor" || p.type == "xnor") return maybeInverted(unknown ? LX : fromBool(ones % 2), "xnor");
  if (p.type == "not" || p.type == "buffer") return maybeInverted(unknown ? LX : fromBool(ones), "not");
  const Logic data = nets[p.in[0]], enable = nets[p.in[1]];
  if (enable == L0) return LZ;
  return enable == L1 && data != LZ ? data : LX;
}

History runModel(Plan plan, const std::vector<Stimulus> &stimuli) {
  struct Output {
    Logic value = LX;
    std::optional<std::pair<Tick, Logic>> pending;
  };
  std::vector<Output> out(plan.parts.size());
  std::vector<Logic> nets(plan.nets, LZ);
  std::vector<bool> evaluate(plan.parts.size(), true);
  History history;
  auto next = stimuli.begin();
  for (Tick t = 0; t < kTicks; ++t) {
    for (Output &o : out)
      if (o.pending && o.pending->first == t) {
        o.value = o.pending->second;
        o.pending.reset();
      }
    std::vector<Logic> now(plan.nets, LZ);
    for (std::uint32_t n = 0; n < plan.nets; ++n) {
      bool zero = false, one = false, unknown = false;
      for (std::size_t i = 0; i < out.size(); ++i)
        if (plan.parts[i].out == n) {
          zero |= out[i].value == L0;
          one |= out[i].value == L1;
          unknown |= out[i].value == LX;
        }
      now[n] = unknown || (zero && one) ? LX : zero ? L0 : one ? L1 : LZ;
    }
    for (std::size_t i = 0; i < out.size(); ++i)
      for (const std::uint32_t n : plan.parts[i].in)
        if (now[n] != nets[n]) evaluate[i] = true;
    nets = now;
    for (; next != stimuli.end() && next->time == t; ++next) {
      plan.parts[next->part].value = next->value;
      evaluate[next->part] = true;
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
      if (!evaluate[i]) continue;
      evaluate[i] = false;
      const Logic v = modelGate(plan.parts[i], nets);
      if (out[i].pending && out[i].pending->second == v) continue;
      out[i].pending.reset();
      if (v != out[i].value) out[i].pending = {t + plan.parts[i].delay, v};
    }
    history.push_back(nets);
  }
  return history;
}

void checkSeeds(std::uint32_t first, std::uint32_t last) {
  std::size_t changes = 0;
  for (std::uint32_t seed = first; seed < last; ++seed) {
    CAPTURE(seed);
    std::mt19937 rng(seed);
    const Plan plan = randomPlan(rng);
    const std::vector<Stimulus> stimuli = randomStimuli(rng);
    std::vector<std::uint32_t> parts(plan.parts.size()), nets(plan.nets);
    std::iota(parts.begin(), parts.end(), 0u);
    std::iota(nets.begin(), nets.end(), 0u);

    const History expected = runEngine(plan, stimuli, parts, nets);
    REQUIRE((runModel(plan, stimuli) == expected));
    for (int i = 0; i < 3; ++i) {
      std::shuffle(parts.begin(), parts.end(), rng);
      std::shuffle(nets.begin(), nets.end(), rng);
      REQUIRE((runEngine(plan, stimuli, parts, nets) == expected));
    }
    for (std::size_t t = 1; t < expected.size(); ++t)
      for (std::size_t n = 0; n < nets.size(); ++n) changes += expected[t][n] != expected[t - 1][n];
  }
  CHECK(changes > 12'500); // the circuits are really active
}

} // namespace

// Any order of construction gives the same result, equal to the simple model.
// Split in four so that ctest can run the parts side by side.
TEST_CASE("random circuits, part 1") { checkSeeds(0, 75); }
TEST_CASE("random circuits, part 2") { checkSeeds(75, 150); }
TEST_CASE("random circuits, part 3") { checkSeeds(150, 225); }
TEST_CASE("random circuits, part 4") { checkSeeds(225, 300); }
