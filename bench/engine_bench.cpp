// SPDX-License-Identifier: GPL-3.0-or-later
// Measures engine throughput and checks that running does not allocate memory.
// Usage: engine_bench [seconds per circuit]
#include "core/basic_components.h"
#include "core/simulator.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <random>
#include <vector>

// The debug containers of MSVC allocate a helper object for every std::vector,
// even an empty one, so the count only means something without them.
#if defined(_ITERATOR_DEBUG_LEVEL) && _ITERATOR_DEBUG_LEVEL > 0
constexpr bool kCheckAllocations = false;
#else
constexpr bool kCheckAllocations = true;
#endif

static std::uint64_t allocations = 0;
static std::uint64_t rounds = 0;

void *operator new(std::size_t size) {
  ++allocations;
  if (void *p = std::malloc(size ? size : 1)) return p;
  throw std::bad_alloc();
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }

namespace {

using namespace core;

constexpr std::uint32_t kGates = 10'000;

struct Bench {
  Registry registry;
  NetlistBuilder builder;
  std::vector<ComponentId> switches;

  Bench() { registerBasicComponents(registry); }

  NetId input() {
    const NetId n = builder.addNet();
    switches.push_back(builder.addComponent(registry.get("switch"), {}, {n}));
    return n;
  }

  // Flips all switches, waits until the circuit is quiet, and repeats.
  bool run(const char *name, double seconds) {
    using Clock = std::chrono::steady_clock;
    Simulator sim(builder.build());
    sim.settle(~std::uint64_t{0});
    bool level = false;
    const auto round = [&] {
      level = !level;
      ++rounds;
      for (std::size_t i = 0; i < switches.size(); ++i)
        sim.setInput(switches[i], (i % 2 == 0) == level ? Logic::One : Logic::Zero);
      return sim.settle(~std::uint64_t{0}).events;
    };
    round();
    round();

    double best = 0;
    const std::uint64_t allocationsBefore = allocations, roundsBefore = rounds;
    for (int repeat = 0; repeat < 5; ++repeat) {
      std::uint64_t events = 0;
      const auto start = Clock::now();
      double elapsed = 0;
      do {
        events += round();
        elapsed = std::chrono::duration<double>(Clock::now() - start).count();
      } while (elapsed < seconds / 5);
      best = std::max(best, static_cast<double>(events) / elapsed);
    }
    const std::uint64_t allocated = allocations - allocationsBefore;
    std::printf("%-34s %7.1f million events/s   %llu allocations in %llu runs\n", name,
                best / 1e6, static_cast<unsigned long long>(allocated),
                static_cast<unsigned long long>(rounds - roundsBefore));
    return !kCheckAllocations || allocated == 0;
  }
};

} // namespace

int main(int argc, char **argv) {
  const double seconds = argc > 1 ? std::atof(argv[1]) : 2.0;
  bool ok = true;

  // One event at a time travels through the whole chain.
  Bench chain;
  NetId last = chain.input();
  for (std::uint32_t i = 0; i < kGates; ++i) {
    const NetId out = chain.builder.addNet();
    chain.builder.addComponent(chain.registry.get("not"), {}, {last, out});
    last = out;
  }
  ok &= chain.run("chain of 10,000 NOT gates", seconds);

  // Many events at the same time, spread over memory.
  Bench wide;
  std::mt19937 rng(1);
  std::vector<NetId> nets;
  for (int i = 0; i < 64; ++i) nets.push_back(wide.input());
  const char *const types[] = {"and", "or", "nand", "nor", "xor", "xnor"};
  for (std::uint32_t i = 0; i < kGates; ++i) {
    const std::size_t window = std::min<std::size_t>(nets.size(), 1000);
    const auto source = [&] { return nets[nets.size() - 1 - rng() % window]; };
    const NetId a = source(), b = source(), out = wide.builder.addNet();
    wide.builder.addComponent(wide.registry.get(types[rng() % 6]), {}, {a, b, out});
    nets.push_back(out);
  }
  ok &= wide.run("random circuit of 10,000 gates", seconds);

  if (!ok) std::puts("FAILED: the engine allocated memory while running");
  return ok ? 0 : 1;
}
