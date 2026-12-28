// SPDX-License-Identifier: GPL-3.0-or-later
// HC-SR04: after a pulse at TRIG it sends sound, and ECHO is HIGH for as long as
// the sound needs to an obstacle and back.
#include "kinds.h"

namespace devices {
namespace {

class Ultrasonic final : public Device {
public:
  Line line(std::uint32_t pin) const override { return pin != kEcho ? Line::Released : echoes_ ? Line::High : Line::Low; }
  void setLevel(const World &w, std::uint32_t, bool high) override {
    if (high == level_) return;
    level_ = high;
    if (high) since_ = w.now;
    else if (next_ == kNever && w.now - since_ >= 9 * kMicrosecond) next_ = w.now + 250 * kMicrosecond;
  }
  Nanoseconds next() const override { return next_; }
  void proceed(const World &w) override {
    echoes_ = !echoes_;
    if (!echoes_) return void(next_ = kNever);
    constexpr double kSpeed = 34300; // cm/s at 20 degrees
    next_ = w.now + (w.felt[0] > 400 ? 38 * kMillisecond : static_cast<Nanoseconds>(2 * w.felt[0] / kSpeed * 1e9));
  }

private:
  static constexpr std::uint32_t kEcho = 2;
  bool level_ = false, echoes_ = false;
  Nanoseconds since_ = 0, next_ = kNever;
};

} // namespace

std::unique_ptr<Device> makeUltrasonic(std::uint64_t) { return std::make_unique<Ultrasonic>(); }

} // namespace devices
