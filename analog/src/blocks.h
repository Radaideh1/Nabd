// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "analog/part_type.h"

// What several parts have in common, made of ideal elements.
namespace analog {

// Typical values for teaching, not those of a certain product. In the other
// direction every diode breaks through at 1000 V.
void addDiode(Builder &b, std::uint32_t anode, std::uint32_t cathode, double volts, double emission, double ohms);

// Bipolar transistor of Ebers and Moll.
void addBipolar(Builder &b, std::uint32_t base, std::uint32_t collector, std::uint32_t emitter, double gain, bool pnp);

inline constexpr double kLoopGain = 1e6;

// Returns a node that follows kLoopGain times the voltage from `minus` to `plus`,
// counted from `common`. It stays between the voltages of `common` and `limit`,
// with these distances above both.
std::uint32_t addAmplified(Builder &b, std::uint32_t plus, std::uint32_t minus, std::uint32_t common, std::uint32_t limit, double aboveCommon, double aboveLimit);

// Whether `plus` is above `minus`, as a voltage of about 1 V for no and 3 V for
// yes counted from `common`, on a small capacitor so that it does not jump.
// Contacts see only the size of a voltage, so "no" stays well above 0 V.
// `top` is a node 3 V above `common`.
std::uint32_t addCompare(Builder &b, std::uint32_t plus, std::uint32_t minus, std::uint32_t common, std::uint32_t top);

// Holds `out` at `volts` above `common`, as long as `in` is higher than that by
// `dropout`. It only lets current out, never in.
void addRegulator(Builder &b, std::uint32_t in, std::uint32_t common, std::uint32_t out, double volts, double dropout);

// For PartType::load: the largest current of any pin, where 1 is kMilli mA.
template <int Milli> double mostCurrent(const Part &, const PartResult &r) {
  double most = 0;
  for (const double current : r.currents) most = current > most ? current : -current > most ? -current : most;
  return most * 1000 / Milli;
}

std::span<const PartType> sensorTypes();
std::span<const PartType> outputTypes(); // and switches, relay and fuse
std::span<const PartType> powerTypes();  // batteries, chargers, converters, protection
std::span<const PartType> analogChipTypes();
std::span<const PartType> thyristorTypes(); // SCR, triac, diac, IGBT, unijunction
std::span<const PartType> boardTypes();
std::span<const PartType> deviceTypes(); // sensors that talk to a program
std::span<const PartType> motorTypes();  // servos, stepper motors and drivers
std::span<const PartType> networkTypes(); // without pins: router, servers, dashboard

} // namespace analog
