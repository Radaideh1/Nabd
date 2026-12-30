// SPDX-License-Identifier: GPL-3.0-or-later
// Radio waves between modules: how far they carry, and what gets lost.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "net/network.h"

namespace net {

// One transmission. Times are in nanoseconds.
struct Waves {
  double hertz = 0, bandwidth = 0;
  int spreading = 7, sync = 0x12;
  double dbm = 0; // at the antenna of the sender
  std::int64_t airtime = 0;
  std::string bytes = {};
};
struct Heard {
  std::uint64_t to = 0;
  Waves waves = {};
  double rssi = 0, snr = 0;
};

// Modules stand along a line; a place is in metres. The loss is that of a town:
// free space for one metre, then 35 dB for ten times the distance. Near the limit
// some packets are lost, taken from a fixed series.
class Air {
public:
  void send(std::uint64_t from, Waves waves, Time start);
  Time next() const; // when the next transmission ends
  // Those that reach someone up to `now`. `places` holds everyone who can hear.
  std::vector<Heard> take(Time now, const std::map<std::uint64_t, double> &places);
  void clear() { flying_.clear(), dice_ = 1; }

private:
  struct Flight {
    std::uint64_t from;
    Waves waves;
    Time start, end;
    bool lost = false; // another one was in the air at the same time
  };
  std::vector<Flight> flying_;
  std::uint32_t dice_ = 1;
};

} // namespace net
