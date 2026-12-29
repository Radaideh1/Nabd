// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "analog/part_type.h"

namespace analog {

// Current of a diode over its voltage: Shockley's equation with a resistance
// in line. It is solved for the whole diode at once, so the slope stays below
// 1 / ohms and no voltage is too large to be calculated.
class DiodeCurve {
public:
  explicit DiodeCurve(const Diode &diode);

  struct Point {
    double current, slope; // amperes, and amperes for each volt
  };
  Point at(double volts) const;
  double voltageFor(double amperes) const; // for a current above 0
  double knee() const { return knee_; }    // where a noticeable current begins
  bool operator==(const DiodeCurve &) const = default;

private:
  double ohms_, step_;     // step_: volts for e times the current
  double logSaturation_, saturation_; // very small, so the logarithm counts
  double start_;      // of the equation, without the voltage
  double knee_ = 0;
};

} // namespace analog
