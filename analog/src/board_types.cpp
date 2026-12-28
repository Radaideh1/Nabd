// SPDX-License-Identifier: GPL-3.0-or-later
// Boards with a processor, seen from the circuit around them. What their pins do
// comes from outside, see Drive.
#include "blocks.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <span>

namespace analog {
namespace {

using Kind = Drive::Kind;

// Which pins of a board belong to its supply. All others do what its Drives say.
struct Shape {
  std::uint32_t pins;
  std::uint32_t grounds[10]; // unused places are kNone, also below
  std::uint32_t inputs[2];  // where 5 V go in, or come out while it runs from USB
  std::uint32_t supplies[2]; // 3.3 V, out of its regulator
  std::uint32_t enable;
};
constexpr std::uint32_t kNone = UINT32_MAX;
constexpr Shape kEsp32{30, {13, 28, kNone, kNone, kNone, kNone, kNone, kNone, kNone, kNone}, {14, kNone}, {29, kNone}, 0};
constexpr Shape kEsp32S3{44, {21, 22, 42, 43, kNone, kNone, kNone, kNone, kNone, kNone}, {20, kNone}, {0, 1}, 2};
constexpr Shape kEsp32C3{30, {0, 5, 7, 11, 14, 15, 18, 21, 26, 29}, {12, 13}, {1, 2}, 6};
constexpr Shape kEsp32C3Mini{16, {6, kNone, kNone, kNone, kNone, kNone, kNone, kNone, kNone, kNone}, {7, kNone}, {5, kNone}, kNone};
constexpr Shape kEsp32C6{32, {14, 16, 27, 30, kNone, kNone, kNone, kNone, kNone, kNone}, {13, kNone}, {0, kNone}, 1};
constexpr Shape kEsp32S2{42, {20, 21, kNone, kNone, kNone, kNone, kNone, kNone, kNone, kNone}, {19, kNone}, {0, kNone}, 22};

constexpr double kVolts = 3.3, kUsbVolts = 5;
constexpr double kPinOhms = 30, kPullOhms = 45e3, kEnableOhms = 10e3, kSupplyOhms = 0.1, kCopperOhms = 0.01;
constexpr double kMostPin = 0.04, kMostSupply = 0.5; // amperes
constexpr double kMostVolts = 3.6, kLeastVolts = -0.3;

constexpr bool isOneOf(std::uint32_t pin, std::span<const std::uint32_t> list) { return std::find(list.begin(), list.end(), pin) != list.end(); }

template <const Shape &S> void buildBoard(const Part &p, Builder &b) {
  const std::uint32_t ground = b.innerNode();
  b.ground(ground);
  for (const std::uint32_t pin : S.grounds)
    if (pin != kNone) b.ground(pin);
  const auto source = [&](std::uint32_t pin, double volts, double ohms) {
    const std::uint32_t level = b.innerNode();
    b.voltage(level, ground, volts);
    b.resistor(pin, level, ohms);
  };
  std::uint32_t firstInput = kNone, firstSupply = kNone;
  for (std::uint32_t pin = 0; pin < S.pins; ++pin) {
    if (p.nets[pin] == Part::kOpen || isOneOf(pin, S.grounds)) continue;
    if (isOneOf(pin, S.inputs)) { // supplied over USB
      if (firstInput != kNone) {
        b.resistor(pin, firstInput, kCopperOhms);
        continue;
      }
      firstInput = pin;
      const std::uint32_t usb = b.innerNode();
      b.voltage(usb, ground, kUsbVolts);
      addDiode(b, usb, pin, 0.3, 1, 0.2);
      continue;
    }
    if (isOneOf(pin, S.supplies)) {
      if (firstSupply == kNone) source(pin, kVolts, kSupplyOhms);
      else b.resistor(pin, firstSupply, kCopperOhms);
      if (firstSupply == kNone) firstSupply = pin;
      continue;
    }
    if (pin == S.enable) source(pin, kVolts, kEnableOhms);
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

// The pins stand 3.3 V only.
template <const Shape &S> double boardLoad(const Part &p, const PartResult &r) {
  if (r.currents.empty()) return 0;
  double most = 0;
  for (std::uint32_t pin = 0; pin < S.pins; ++pin) {
    if (p.nets[pin] == Part::kOpen || isOneOf(pin, S.grounds)) continue;
    const bool input = isOneOf(pin, S.inputs), supply = input || isOneOf(pin, S.supplies);
    most = std::max(most, std::abs(r.currents[pin]) / (supply ? kMostSupply : kMostPin));
    if (input || !r.voltages[pin]) continue;
    const double volts = *r.voltages[pin];
    if (volts > kMostVolts) most = std::max(most, volts / kMostVolts);
    if (volts < kLeastVolts) most = std::max(most, volts / kLeastVolts);
  }
  return most;
}

template <const Shape &S> constexpr PartType board(std::string_view id) { return {id, S.pins, {}, buildBoard<S>, Setting::None, nullptr, "", boardLoad<S>}; }

constexpr PartType kTypes[] = {
    board<kEsp32>("esp32"),   board<kEsp32S3>("esp32s3"), board<kEsp32C3>("esp32c3"),
    board<kEsp32C3Mini>("esp32c3mini"), board<kEsp32C6>("esp32c6"), board<kEsp32S2>("esp32s2"),
};

} // namespace

std::span<const PartType> boardTypes() { return kTypes; }

} // namespace analog
