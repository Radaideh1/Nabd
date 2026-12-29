// SPDX-License-Identifier: GPL-3.0-or-later
// HX711: measures the very small voltage of a load cell, ten times in a second. DT goes
// LOW when a value is there, and shows one bit of it after each pulse at SCK.
#include "kinds.h"

#include <utility>

namespace devices {
namespace {

// Pins: VCC, GND, DT, SCK, E+, E-, A+, A-, B+, B-.
class Hx711 final : public Device {
public:
  Line line(std::uint32_t pin) const override { return pin != 2 ? Line::Released : shown_ ? Line::High : Line::Low; }
  void sense(const World &w) override {
    if (measured_ == kNever) measured_ = w.now + kWakes;
  }
  void setLevel(const World &w, std::uint32_t, bool high) override {
    if (high == clock_) return;
    clock_ = high;
    if (high) {
      sleeps_ = w.now + kPatience;
      if (asleep_ || (pulses_ == 0 && out_)) return; // there is no value yet
      ++pulses_;
      out_ = pulses_ > kBits || (value_ >> (kBits - pulses_) & 1) != 0;
      if (out_ != shown_) shows_ = w.now + 100;
    } else {
      sleeps_ = kNever;
      if (std::exchange(asleep_, false)) measured_ = w.now + kWakes, chosen_ = way_ = 1;
    }
  }
  Nanoseconds next() const override { return std::min({shows_, sleeps_, asleep_ || clock_ ? kNever : measured_}); }
  void proceed(const World &w) override {
    if (w.now >= sleeps_) asleep_ = out_ = true, pulses_ = 0, sleeps_ = kNever, shows_ = w.now;
    if (w.now >= shows_) shown_ = out_, shows_ = kNever;
    if (asleep_ || clock_ || w.now < measured_) return;
    measured_ += kPeriod;
    if (pulses_ > 0 && pulses_ < kBits) return; // somebody reads the last one
    // The number of pulses after the bits chooses what it measures next.
    if (pulses_ > kBits) chosen_ = std::min(pulses_ - kBits, 3);
    pulses_ = 0;
    if (chosen_ != way_) return way_ = chosen_, out_ = shown_ = true, void(measured_ += 3 * kPeriod);
    value_ = static_cast<std::uint32_t>(measure(w)) & 0xFFFFFF;
    out_ = shown_ = false;
  }
  std::string_view trouble(const World &w) const override {
    if (asleep_) return "SCK stays HIGH, so the chip sleeps";
    return !w.volts[6] && !w.volts[7] ? "Nothing is connected to A+ and A\u2212" : "";
  }

private:
  static constexpr int kBits = 24;
  static constexpr Nanoseconds kPeriod = 100 * kMillisecond, kWakes = 400 * kMillisecond, kPatience = 60 * kMicrosecond;
  std::int32_t measure(const World &w) const {
    constexpr double kGains[] = {128, 32, 64}, kHalf = 1 << 23;
    const std::size_t first = way_ == 2 ? 8 : 6;
    if (!w.volts[first] || !w.volts[first + 1]) return 0;
    // Its yardstick is the voltage that the load cell gets, too. So that one does not matter.
    const double whole = 0.5 * w.volts[4].value_or(voltsAt(w, 0)) / kGains[way_ - 1];
    return rounded((*w.volts[first] - *w.volts[first + 1]) / whole * kHalf, -kHalf, kHalf - 1);
  }
  std::uint32_t value_ = 0;
  int pulses_ = 0, way_ = 1, chosen_ = 1; // 1 is A with 128, 2 is B with 32, 3 is A with 64
  bool clock_ = false, asleep_ = false, out_ = true, shown_ = true;
  Nanoseconds measured_ = kNever, shows_ = kNever, sleeps_ = kNever; // when the next of each is due
};

} // namespace

std::unique_ptr<Device> makeHx711(std::uint64_t) { return std::make_unique<Hx711>(); }

} // namespace devices
