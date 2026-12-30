// SPDX-License-Identifier: GPL-3.0-or-later
#include "net/air.h"

#include <algorithm>
#include <cmath>

namespace net {

void Air::send(std::uint64_t from, Waves waves, Time start) {
  Flight flight{from, std::move(waves), start, 0};
  flight.end = start + flight.waves.airtime;
  for (Flight &other : flying_)
    if (other.end > start && other.from != from && other.waves.spreading == flight.waves.spreading && std::abs(other.waves.hertz - flight.waves.hertz) < flight.waves.bandwidth)
      other.lost = flight.lost = true;
  flying_.push_back(std::move(flight));
}

Time Air::next() const {
  Time first = kNever;
  for (const Flight &f : flying_) first = std::min(first, f.end);
  return first;
}

std::vector<Heard> Air::take(Time now, const std::map<std::uint64_t, double> &places) {
  std::vector<Heard> heard;
  while (next() <= now) {
    const auto it = std::find_if(flying_.begin(), flying_.end(), [end = next()](const Flight &f) { return f.end == end; });
    const Flight flight = std::move(*it);
    flying_.erase(it);
    const auto from = places.find(flight.from);
    if (flight.lost || from == places.end()) continue;
    // Noise of the receiver, and how far below it each spreading factor still reads.
    const double noise = -174 + 10 * std::log10(flight.waves.bandwidth) + 6;
    const double needed = -7.5 - 2.5 * (flight.waves.spreading - 7);
    for (const auto &[to, place] : places) {
      if (to == flight.from) continue;
      const double metres = std::max(1.0, std::abs(place - from->second));
      const double rssi = flight.waves.dbm - (20 * std::log10(flight.waves.hertz / 1e6) - 27.55) - 35 * std::log10(metres);
      const double margin = rssi - noise - needed;
      if (margin < 0) continue;
      if (margin < 3) {
        dice_ = dice_ * 48271 % 2147483647;
        if (dice_ % 3000 > 1000 * margin) continue;
      }
      heard.push_back({to, flight.waves, rssi, std::min(rssi - noise, 10.0)});
    }
  }
  return heard;
}

} // namespace net
