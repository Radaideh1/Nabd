// SPDX-License-Identifier: GPL-3.0-or-later
// What turns: servos, which follow the length of a pulse, and stepper motors,
// whose shaft follows the magnetic field of their coils.
#include "kinds.h"

#include <numbers>

namespace devices {
namespace {

// Goes to an angle at a steady speed.
template <int DegreesPerSecond, int Milliamperes> class Servo final : public Device {
public:
  void setLevel(const World &w, std::uint32_t, bool high) override {
    if (high == level_) return;
    level_ = high;
    if (high) return void(since_ = w.now);
    const Nanoseconds length = w.now - since_;
    if (since_ == kNever || length < 300 * kMicrosecond || length > 3 * kMillisecond) return;
    heard_ = w.now;
    const double zero = w.values[0], full = w.values[1];
    const double wanted = std::clamp((static_cast<double>(length) * 1e-9 - zero) / (full - zero), 0.0, 1.0) * kRange;
    if (std::abs(wanted - to_) < kSlack) return;
    next_ = w.now + kMicrosecond;
    wanted_ = wanted;
  }
  Nanoseconds next() const override { return next_; }
  void proceed(const World &w) override {
    const double at = place(w.now);
    from_ = at, start_ = w.now, to_ = wanted_;
    speed_ = DegreesPerSecond * w.volts[0].value_or(5) / 5;
    moves_ = from_ != to_;
    next_ = moves_ ? w.now + static_cast<Nanoseconds>(std::abs(to_ - from_) / speed_ * 1e9) + 1 : kNever;
  }
  double amperes(std::uint32_t pin) const override { return pin == 0 && moves_ ? Milliamperes / 1000.0 : 0; }
  std::optional<double> turn(const World &w) const override { return place(w.now); }
  void resume(double degrees) override { from_ = to_ = wanted_ = degrees; }
  std::string_view trouble(const World &w) const override {
    return heard_ == kNever || w.now - heard_ > 200 * kMillisecond ? "No pulses arrive at the signal pin" : "";
  }

private:
  static constexpr double kRange = 180, kSlack = 0.1; // degrees
  double place(Nanoseconds now) const {
    const double way = static_cast<double>(now - start_) * 1e-9 * speed_;
    return from_ < to_ ? std::min(to_, from_ + way) : std::max(to_, from_ - way);
  }
  bool level_ = false, moves_ = false;
  Nanoseconds since_ = kNever, heard_ = kNever, next_ = kNever, start_ = 0;
  double from_ = 0, to_ = 0, wanted_ = 0, speed_ = DegreesPerSecond;
};

// The field of two coils has a direction. The shaft goes there on the shorter way,
// the faster the stronger the field is. So it loses steps when they come too fast,
// and trembles when the wires of the coils are in the wrong order. As the field
// stays the same between two moments, the way does not depend on their number.
class Stepper : public Device {
public:
  // `steps` of the motor for each turn of its shaft, and the most in a second.
  Stepper(double steps, double fastest) : shaft_(1 / steps), fastest_(fastest) {}
  void sense(const World &w) override {
    angle_ = place(w.now);
    since_ = w.now;
    const auto [a, b] = field(w);
    const double strength = std::hypot(a, b), force = strength - kFriction - w.felt[0] / 100 * (1 - kFriction);
    speed_ = std::max(0.0, force) / (1 - kFriction) * fastest_ * 90;
    if (strength > 0) direction_ = std::atan2(b, a) * 180 / std::numbers::pi;
  }
  std::optional<double> turn(const World &w) const override { return place(w.now) / 90 * 360 * shaft_; }

protected:
  // Of both pairs of coils. The two together have the length 1 at the rated current.
  virtual std::pair<double, double> field(const World &w) const = 0;

private:
  static constexpr double kFriction = 0.15;
  double place(Nanoseconds now) const { // four steps are 360 degrees
    const double away = std::remainder(direction_ - angle_, 360);
    if (std::abs(away) > 179.9) return angle_; // it is pulled to both sides
    const double way = std::min(std::abs(away), static_cast<double>(now - since_) * 1e-9 * speed_);
    return angle_ + (away < 0 ? -way : way);
  }
  double shaft_, fastest_;
  double angle_ = 0, direction_ = 0, speed_ = 0;
  Nanoseconds since_ = 0;
};

// 28BYJ-48: 32 steps in the motor and a gear of 1:64. Each coil leads to the red wire.
class Geared final : public Stepper {
public:
  Geared() : Stepper(32 * 64, 650) {}

private:
  std::pair<double, double> field(const World &w) const override {
    const auto coil = [&](std::size_t pin) { return -w.volts[pin].value_or(0) / w.values[0] / std::numbers::sqrt2; };
    return {coil(0) - coil(2), coil(1) - coil(3)};
  }
};

// NEMA 17 with two coils: A+, A-, B+, B-.
class Bipolar final : public Stepper {
public:
  Bipolar() : Stepper(200, 1800) {}

private:
  std::pair<double, double> field(const World &w) const override {
    const auto coil = [&](std::size_t pin) { return w.volts[pin] && w.volts[pin + 1] ? (*w.volts[pin] - *w.volts[pin + 1]) / (w.values[0] * w.values[1]) : 0; };
    return {coil(0), coil(2)};
  }
};

} // namespace

std::unique_ptr<Device> makeSg90(std::uint64_t) { return std::make_unique<Servo<500, 220>>(); }
std::unique_ptr<Device> makeMg996r(std::uint64_t) { return std::make_unique<Servo<360, 700>>(); }
std::unique_ptr<Device> makeGeared(std::uint64_t) { return std::make_unique<Geared>(); }
std::unique_ptr<Device> makeBipolar(std::uint64_t) { return std::make_unique<Bipolar>(); }

} // namespace devices
