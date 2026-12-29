// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "analog/part_type.h"

namespace analog {

// Current of a field-effect transistor from drain to source: the square law of
// Shichman and Hodges.
class ChannelCurve {
public:
  explicit ChannelCurve(const Channel &channel) : channel_(channel) {}

  struct Point {
    double current;
    double overGate, overDrain; // slopes: amperes for each volt from gate and from drain to source
  };
  Point at(double gateVolts, double drainVolts) const;
  bool operator==(const ChannelCurve &) const = default;

private:
  Channel channel_;
};

} // namespace analog
