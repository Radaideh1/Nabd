// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/simulator.h"

#include <map>
#include <set>
#include <vector>

namespace app {

// What some nets did over time, for the timing diagram.
class SignalLog {
public:
  struct Change {
    core::Tick time;
    core::Logic value; // from this time on
  };
  using Track = std::vector<Change>; // in order of time, never empty

  // Old changes are dropped when a track gets longer than this.
  static constexpr std::size_t kMaxChanges = 40'000;

  // Nets that were recorded before keep their past. The others start now.
  void setNets(const std::set<std::uint32_t> &nets, const core::Simulator &sim);
  void add(const std::vector<core::NetChange> &changes);
  // Forgets the past of every net.
  void restart(const core::Simulator &sim);
  void clear() { tracks_.clear(); }

  const Track *track(std::uint32_t net) const; // null if not recorded

private:
  std::map<std::uint32_t, Track> tracks_;
};

// The change that gives the value at a time, or end() before the first one.
SignalLog::Track::const_iterator changeAt(const SignalLog::Track &track, core::Tick time);

} // namespace app
