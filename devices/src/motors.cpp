// SPDX-License-Identifier: GPL-3.0-or-later
// What turns: servos, which follow the length of a pulse, and stepper motors,
// whose shaft follows the magnetic field of their coils.
#include "kinds.h"

#include <numbers>

namespace devices {
namespace {

// The length of the pulses that come 50 times in a second. Shorter or longer ones are
// something else.
class Pulse {
public:
  // Seconds, when one is over.
  std::optional<double> level(Nanoseconds now, bool high) {
    if (high == level_) return std::nullopt;
    level_ = high;
    if (high) return since_ = now, std::nullopt;
    const Nanoseconds length = now - since_;
    if (since_ == kNever || length < 300 * kMicrosecond || length > 3 * kMillisecond) return std::nullopt;
    heard_ = now;
    return static_cast<double>(length) * 1e-9;
  }
  bool isLost(Nanoseconds now) const { return heard_ == kNever || now - heard_ > kPatience; }
  Nanoseconds lost() const { return heard_ == kNever ? kNever : heard_ + kPatience + 1; } // when it will be, if no other one comes
  static constexpr const char *kLost = "No pulses arrive at the signal pin";

private:
  static constexpr Nanoseconds kPatience = 200 * kMillisecond;
  bool level_ = false;
  Nanoseconds since_ = kNever, heard_ = kNever;
};

// Goes to an angle at a steady speed.
template <int DegreesPerSecond, int Milliamperes> class Servo final : public Device {
public:
  void setLevel(const World &w, std::uint32_t, bool high) override {
    const auto length = pulse_.level(w.now, high);
    if (!length) return;
    const double zero = w.values[0], full = w.values[1];
    const double wanted = std::clamp((*length - zero) / (full - zero), 0.0, 1.0) * kRange;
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
    return pulse_.isLost(w.now) ? Pulse::kLost : "";
  }

private:
  static constexpr double kRange = 180, kSlack = 0.1; // degrees
  double place(Nanoseconds now) const {
    const double way = static_cast<double>(now - start_) * 1e-9 * speed_;
    return from_ < to_ ? std::min(to_, from_ + way) : std::max(to_, from_ - way);
  }
  Pulse pulse_;
  bool moves_ = false;
  Nanoseconds next_ = kNever, start_ = 0;
  double from_ = 0, to_ = 0, wanted_ = 0, speed_ = DegreesPerSecond;
};

// FS90R: a servo without an end. The pulse is its speed, 1.5 ms is standstill, and a
// longer one turns it against the clock.
class Endless final : public Device {
public:
  void setLevel(const World &w, std::uint32_t, bool high) override {
    const auto length = pulse_.level(w.now, high);
    if (!length) return;
    const double off = (*length - 1.5e-3) / 0.5e-3; // 1 is the full speed
    const double wanted = std::abs(off) < kStill ? 0 : std::clamp(off, -1.0, 1.0);
    if (std::abs(wanted - wanted_) > 1e-3) wanted_ = wanted, next_ = w.now + kMicrosecond;
    else if (next_ > w.now + kMillisecond) next_ = wanted_ != 0 ? pulse_.lost() : kNever;
  }
  Nanoseconds next() const override { return next_; }
  void proceed(const World &w) override {
    if (pulse_.isLost(w.now)) wanted_ = 0;
    part_ = wanted_;
    next_ = part_ != 0 ? pulse_.lost() : kNever;
  }
  double amperes(std::uint32_t pin) const override { return pin == 0 ? 0.12 * std::abs(part_) : 0; }
  std::optional<double> speed(const World &w) const override {
    return part_ * std::max(0.0, 80 + (w.volts[0].value_or(0) - 4.8) / 1.2 * 50); // 80 in a minute with 4.8 V, 130 with 6 V
  }
  std::string_view trouble(const World &w) const override { return pulse_.isLost(w.now) ? Pulse::kLost : ""; }

private:
  static constexpr double kStill = 0.09; // so much beside 1.5 ms it still stands
  Pulse pulse_;
  double wanted_ = 0, part_ = 0; // of the full speed
  Nanoseconds next_ = kNever;
};

// A motor without brushes and the controller that it needs, with a propeller. It starts
// only after it has seen the pulse for standstill for two seconds, so that nobody gets hurt.
class Brushless final : public Device {
public:
  void setLevel(const World &w, std::uint32_t, bool high) override {
    const auto length = pulse_.level(w.now, high);
    if (!length) return;
    const double wanted = *length < kOff ? 0 : std::min((*length - 1e-3) / 1e-3, 1.0);
    if (wanted > 0) still_ = kNever;
    else if (still_ == kNever) still_ = w.now;
    if (still_ != kNever && w.now - still_ >= 2 * kSecond) armed_ = true;
    if (std::abs(wanted - wanted_) > 1e-3) wanted_ = wanted;
    if (armed_ && next_ == kNever) next_ = w.now + kMicrosecond;
  }
  Nanoseconds next() const override { return next_; }
  void proceed(const World &w) override {
    if (pulse_.isLost(w.now)) armed_ = false, still_ = kNever, wanted_ = 0;
    from_ = turns(w.now), since_ = w.now;
    to_ = armed_ ? wanted_ * w.values[0] * w.volts[0].value_or(0) : 0;
    amperes_ = armed_ || from_ > 1 ? kIdle + w.values[1] * std::pow(from_ / (w.values[0] * kRated), 3) : 0;
    next_ = armed_ || from_ > 1 ? w.now + kStep : kNever;
    if (!armed_ && from_ <= 1) from_ = 0;
  }
  double amperes(std::uint32_t pin) const override { return pin == 0 ? amperes_ : 0; }
  std::optional<double> speed(const World &w) const override { return turns(w.now); }
  std::string_view trouble(const World &w) const override {
    if (pulse_.isLost(w.now)) return Pulse::kLost;
    return !armed_ && wanted_ > 0 ? "It waits for the pulse of standstill: writeMicroseconds(1000) for two seconds" : "";
  }

private:
  static constexpr double kOff = 1.06e-3, kIdle = 0.1, kRated = 11.1, kSlow = 0.15; // seconds, A, V, and seconds to get faster
  static constexpr Nanoseconds kStep = 20 * kMillisecond;
  double turns(Nanoseconds now) const { return to_ + (from_ - to_) * std::exp(-static_cast<double>(now - since_) * 1e-9 / kSlow); }
  Pulse pulse_;
  bool armed_ = false;
  double wanted_ = 0, from_ = 0, to_ = 0, amperes_ = 0;
  Nanoseconds still_ = kNever, since_ = 0, next_ = kNever;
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
std::unique_ptr<Device> makeEndless(std::uint64_t) { return std::make_unique<Endless>(); }
std::unique_ptr<Device> makeBrushless(std::uint64_t) { return std::make_unique<Brushless>(); }
std::unique_ptr<Device> makeGeared(std::uint64_t) { return std::make_unique<Geared>(); }
std::unique_ptr<Device> makeBipolar(std::uint64_t) { return std::make_unique<Bipolar>(); }

} // namespace devices
