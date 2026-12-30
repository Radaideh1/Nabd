// SPDX-License-Identifier: GPL-3.0-or-later
// What each part takes on average, and how long a battery lasts with that.
#pragma once

#include "io/boards.h"

#include <map>
#include <string>
#include <vector>

namespace io {

class PowerMeter {
public:
  struct Use {
    ItemId item = 0;
    std::string type;
    double amperes = 0; // on average
  };
  struct Battery {
    ItemId item = 0;
    double amperes = 0; // on average, out of its plus; below 0 it is charged
    double capacity = 0; // ampere hours
    double charge = 0;   // percent, now
    // Hours from full and from now. 0 if nothing is taken from it.
    double hoursFull = 0, hoursLeft = 0;
  };

  void restart() { sums_.clear(), seconds_ = 0, last_ = 0; }
  // Counts what the parts take now for so long. An earlier time than the last one
  // means that the circuit started again.
  void observe(const Circuit &circuit, const analog::Simulator &analog, const Boards &boards, double seconds);

  double seconds() const { return seconds_; }
  std::vector<Use> uses() const; // the largest first
  std::vector<Battery> batteries() const;

private:
  struct Sum {
    std::string type;
    double charge = 0; // ampere seconds
    double capacity = 0, level = 0;
  };
  std::map<ItemId, Sum> sums_;
  double seconds_ = 0, last_ = 0;
};

} // namespace io
