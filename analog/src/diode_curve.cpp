// SPDX-License-Identifier: GPL-3.0-or-later
#include "diode_curve.h"

#include <cmath>

namespace analog {
namespace {

constexpr double kThermalVolts = 0.0258520; // k * T / q at 300 K
constexpr double kNoticeable = 1e-6;        // amperes

// The w with w + ln(w) = x. This is Lambert's W of e^x, and works for any x.
double lambert(double x) {
  if (x < -40) return std::exp(x);
  double w = x > 1 ? x - std::log(x) : std::exp(x);
  for (int i = 0; i < 20; ++i) {
    const double next = w * (1 + x - std::log(w)) / (1 + w); // Newton
    const bool done = std::abs(next - w) <= 1e-15 * next;
    w = next;
    if (done) break;
  }
  return w;
}

} // namespace

DiodeCurve::DiodeCurve(const Diode &d) : ohms_(d.ohms), step_(d.emission * kThermalVolts) {
  const double inner = (d.volts - d.amperes * d.ohms) / step_; // without the resistance
  logSaturation_ = std::log(d.amperes) - inner - std::log1p(-std::exp(-inner));
  saturation_ = std::exp(logSaturation_);
  start_ = logSaturation_ + std::log(ohms_ / step_);
  knee_ = voltageFor(kNoticeable);
}

DiodeCurve::Point DiodeCurve::at(double volts) const {
  const double w = lambert(start_ + (volts + saturation_ * ohms_) / step_);
  return {w * step_ / ohms_ - saturation_, w / ((1 + w) * ohms_)};
}

double DiodeCurve::voltageFor(double amperes) const { return amperes * ohms_ + step_ * (std::log(amperes + saturation_) - logSaturation_); }

} // namespace analog
