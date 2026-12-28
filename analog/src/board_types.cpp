// SPDX-License-Identifier: GPL-3.0-or-later
// Boards with a processor, seen from the circuit around them. What their pins do
// comes from outside, see Drive.
#include "blocks.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace analog {
namespace {

using Kind = Drive::Kind;

// A board with 30 pins, supplied over USB. Its pins stand 3.3 V only.
constexpr std::uint32_t kEsp32Pins = 30, kGround = 13, kGround2 = 28, kIn = 14, kSupply = 29;
constexpr double kVolts = 3.3, kUsbVolts = 5;
constexpr double kPinOhms = 30, kPullOhms = 45e3, kEnableOhms = 10e3, kSupplyOhms = 0.1;
constexpr double kMostPin = 0.04, kMostSupply = 0.5; // amperes
constexpr double kMostVolts = 3.6, kLeastVolts = -0.3;

void buildEsp32(const Part &p, Builder &b) {
  const std::uint32_t ground = b.innerNode();
  b.ground(ground);
  b.ground(kGround), b.ground(kGround2);
  const auto source = [&](std::uint32_t pin, double volts, double ohms) {
    const std::uint32_t level = b.innerNode();
    b.voltage(level, ground, volts);
    b.resistor(pin, level, ohms);
  };
  for (std::uint32_t pin = 0; pin < kEsp32Pins; ++pin) {
    if (p.nets[pin] == Part::kOpen || pin == kGround || pin == kGround2) continue;
    if (pin == kIn) {
      const std::uint32_t usb = b.innerNode();
      b.voltage(usb, ground, kUsbVolts);
      addDiode(b, usb, pin, 0.3, 1, 0.2);
      continue;
    }
    if (pin == kSupply) {
      source(pin, kVolts, kSupplyOhms);
      continue;
    }
    if (pin == 0) source(pin, kVolts, kEnableOhms); // EN
    if (pin >= p.drives.size()) continue;
    const Drive &d = p.drives[pin];
    if (d.kind == Kind::Volts) source(pin, d.volts, kPinOhms);
    if (d.kind == Kind::PullUp) source(pin, kVolts, kPullOhms);
    if (d.kind == Kind::PullDown) b.resistor(pin, ground, kPullOhms);
    if (d.kind == Kind::Pulses) {
      const std::uint32_t level = b.innerNode();
      b.voltage(level, ground, Wave{Wave::Shape::Square, d.volts / 2, d.volts / 2, d.frequency, d.duty, 8});
      b.resistor(pin, level, kPinOhms);
    }
  }
}

double esp32Load(const Part &p, const PartResult &r) {
  if (r.currents.empty()) return 0;
  double most = 0;
  for (std::uint32_t pin = 0; pin < kEsp32Pins; ++pin) {
    if (p.nets[pin] == Part::kOpen || pin == kGround || pin == kGround2) continue;
    const bool supply = pin == kSupply || pin == kIn;
    most = std::max(most, std::abs(r.currents[pin]) / (supply ? kMostSupply : kMostPin));
    if (pin == kIn || !r.voltages[pin]) continue;
    const double volts = *r.voltages[pin];
    if (volts > kMostVolts) most = std::max(most, volts / kMostVolts);
    if (volts < kLeastVolts) most = std::max(most, volts / kLeastVolts);
  }
  return most;
}

constexpr PartType kTypes[] = {
    {"esp32", kEsp32Pins, {}, buildEsp32, Setting::None, nullptr, "", esp32Load},
};

} // namespace

std::span<const PartType> boardTypes() { return kTypes; }

} // namespace analog
