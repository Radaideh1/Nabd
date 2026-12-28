// SPDX-License-Identifier: GPL-3.0-or-later
#include "channel_curve.h"

namespace analog {

ChannelCurve::Point ChannelCurve::at(double gateVolts, double drainVolts) const {
  if (channel_.threshold < 0) { // a p-channel is an n-channel with all signs turned around
    const Point p = ChannelCurve({-channel_.threshold, channel_.strength, channel_.lengthening}).at(-gateVolts, -drainVolts);
    return {-p.current, p.overGate, p.overDrain};
  }
  if (drainVolts < 0) { // drain and source change places
    const Point p = at(gateVolts - drainVolts, -drainVolts);
    return {-p.current, -p.overGate, p.overGate + p.overDrain};
  }
  const double open = gateVolts - channel_.threshold;
  if (open <= 0) return {0, 0, 0};
  const double longer = 1 + channel_.lengthening * drainVolts;
  if (drainVolts < open) {
    const double shape = (open - drainVolts / 2) * drainVolts;
    return {channel_.strength * shape * longer, channel_.strength * drainVolts * longer, channel_.strength * ((open - drainVolts) * longer + shape * channel_.lengthening)};
  }
  const double full = channel_.strength / 2 * open * open;
  return {full * longer, channel_.strength * open * longer, full * channel_.lengthening};
}

} // namespace analog
