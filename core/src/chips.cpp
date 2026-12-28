// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/chips.h"

#include "chips/package.h"

#include <vector>

namespace core {
namespace {

template <class F> void eachChip(F f) {
  for (const auto family : {chip::gateChips(), chip::memoryChips(), chip::counterChips(), chip::selectorChips(), chip::arithmeticChips()})
    for (const chip::Definition &definition : family) f(definition);
}

} // namespace

std::span<const Chip> chips() {
  static const std::vector<Chip> all = [] {
    std::vector<Chip> list;
    eachChip([&](const chip::Definition &d) { list.push_back(d.chip); });
    return list;
  }();
  return all;
}

void registerChips(Registry &r) {
  eachChip([&](const chip::Definition &d) {
    r.add({.id = d.chip.id, .pins = d.pins, .evaluate = d.evaluate, .stateWords = d.stateWords, .sharesNet = d.canFloat});
  });
}

} // namespace core
