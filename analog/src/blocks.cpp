// SPDX-License-Identifier: GPL-3.0-or-later
#include "blocks.h"

namespace analog {

void addDiode(Builder &b, std::uint32_t anode, std::uint32_t cathode, double volts, double emission, double ohms) {
  b.diode(anode, cathode, {volts, 0.01, emission, ohms});
  b.diode(cathode, anode, {1000, 1e-3, 2, ohms});
}

void addBipolar(Builder &b, std::uint32_t base, std::uint32_t collector, std::uint32_t emitter, double gain, bool pnp) {
  constexpr double kVolts = 0.7, kAmperes = 0.01, kOhms = 0.2, kBackwardShare = 0.5;
  const double share = gain / (gain + 1);
  b.junction(base, emitter, collector, {kVolts, kAmperes, 1, kOhms}, share, pnp);
  // Collector and emitter with changed places. Both halves have the same
  // current between collector and emitter for the same voltage.
  const double backward = kAmperes * share / kBackwardShare;
  b.junction(base, collector, emitter, {kVolts + (backward - kAmperes) * kOhms, backward, 1, kOhms}, kBackwardShare, pnp);
  for (const std::uint32_t end : {collector, emitter}) b.diode(pnp ? base : end, pnp ? end : base, {1000, 1e-3, 2, kOhms}); // breaks through
}

std::uint32_t addAmplified(Builder &b, std::uint32_t plus, std::uint32_t minus, std::uint32_t common, std::uint32_t limit, double aboveCommon, double aboveLimit) {
  // The gain comes from a small current into a large resistor. Beyond the limits
  // two diodes take over that current.
  constexpr double kSiemens = 1e-5, kKnee = 0.6;
  constexpr Diode kStop{kKnee, 1e-5, 1, 1e4};
  const std::uint32_t x = b.innerNode(), low = b.innerNode(), high = b.innerNode();
  b.transfer(plus, minus, common, x, kSiemens);
  b.resistor(x, common, kLoopGain / kSiemens);
  b.voltage(low, common, aboveCommon + kKnee);
  b.voltage(high, limit, aboveLimit - kKnee);
  b.diode(low, x, kStop);
  b.diode(x, high, kStop);
  return x;
}

std::uint32_t addCompare(Builder &b, std::uint32_t plus, std::uint32_t minus, std::uint32_t common, std::uint32_t top) {
  const std::uint32_t x = addAmplified(b, plus, minus, common, top, 1, 0);
  // Far apart inputs would push "no" through the soft stop of the amplifier and
  // below 0 V, where a contact would read it as "yes". A firmer stop holds it.
  const std::uint32_t floor = b.innerNode();
  b.voltage(floor, common, 1.4);
  b.diode(floor, x, {0.6, 1e-4, 1, 10});
  b.capacitor(x, common, 0.1e-12);
  return x;
}

void addRegulator(Builder &b, std::uint32_t in, std::uint32_t common, std::uint32_t out, double volts, double dropout) {
  constexpr double kThreshold = 1, kStrength = 20;
  const std::uint32_t wanted = b.innerNode();
  b.voltage(wanted, common, volts);
  const std::uint32_t gate = addAmplified(b, wanted, out, common, in, 0, kThreshold - dropout);
  b.channel(gate, in, out, {kThreshold, kStrength, 0.002});
}

} // namespace analog
