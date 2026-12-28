// SPDX-License-Identifier: GPL-3.0-or-later
#include "signal_log.h"

#include <algorithm>

namespace app {

void SignalLog::setNets(const std::set<std::uint32_t> &nets, const core::Simulator &sim) {
  std::erase_if(tracks_, [&](const auto &entry) { return !nets.contains(entry.first); });
  for (const std::uint32_t net : nets)
    if (Track &track = tracks_[net]; track.empty()) track.push_back({sim.now(), sim.net(core::NetId{net})});
}

void SignalLog::add(const std::vector<core::NetChange> &changes) {
  for (const core::NetChange &change : changes) {
    const auto it = tracks_.find(static_cast<std::uint32_t>(change.net));
    if (it == tracks_.end()) continue;
    Track &track = it->second;
    if (track.back().time == change.time) track.back().value = change.value; // was recorded from this very moment on
    else track.push_back({change.time, change.value});
    if (track.size() > kMaxChanges) track.erase(track.begin(), track.begin() + kMaxChanges / 2);
  }
}

void SignalLog::restart(const core::Simulator &sim) {
  for (auto &[net, track] : tracks_) track = {{sim.now(), sim.net(core::NetId{net})}};
}

const SignalLog::Track *SignalLog::track(std::uint32_t net) const {
  const auto it = tracks_.find(net);
  return it == tracks_.end() ? nullptr : &it->second;
}

SignalLog::Track::const_iterator changeAt(const SignalLog::Track &track, core::Tick time) {
  const auto next = std::upper_bound(track.begin(), track.end(), time, [](core::Tick t, const SignalLog::Change &c) { return t < c.time; });
  return next == track.begin() ? track.end() : next - 1;
}

} // namespace app
