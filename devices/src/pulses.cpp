// SPDX-License-Identifier: GPL-3.0-or-later
// What a program counts: the steps of a rotary encoder, and the pulses of a flow
// sensor, an anemometer and a rain gauge.
#include "kinds.h"

namespace devices {
namespace {

// It closes again and again, for a part of each beat. When the beat changes, the one
// that has begun goes on with the new speed.
class Beats : public Device {
public:
  void sense(const World &w) override {
    const double hertz = beat(w);
    if (hertz == hertz_) return;
    done_ += static_cast<double>(w.now - since_) * 1e-9 * hertz_;
    since_ = w.now, hertz_ = hertz;
    plan();
  }
  Nanoseconds next() const override { return next_; }
  void proceed(const World &) override {
    done_ = closed_ ? share(hertz_) : 0;
    since_ = next_;
    closed_ = !closed_;
    plan();
  }

protected:
  virtual double beat(const World &) const = 0;    // how often in a second
  virtual double share(double /*hertz*/) const { return 0.5; } // of a beat that it is closed
  double hertz() const { return hertz_; }
  bool closed_ = false;

private:
  void plan() {
    const double left = std::max(0.0, (closed_ ? share(hertz_) : 1) - done_);
    next_ = hertz_ <= 0 ? kNever : since_ + 1 + static_cast<Nanoseconds>(left / hertz_ * 1e9);
  }
  double hertz_ = 0, done_ = 0.5; // how much of this beat is over
  Nanoseconds since_ = 0, next_ = kNever;
};

// YF-S201: water turns a small wheel with a magnet. Pins: VCC, OUT and GND.
class Flow final : public Beats {
public:
  Line line(std::uint32_t pin) const override { return pin != 1 ? Line::Released : closed_ ? Line::Low : Line::High; }

private:
  double beat(const World &w) const override { return 7.5 * w.felt[0]; }
};

// The cups close a contact once in each turn.
class Anemometer final : public Beats {
public:
  Line line(std::uint32_t pin) const override { return pin == 0 && closed_ ? Line::Low : Line::Released; }
  std::optional<double> speed(const World &) const override { return 60 * hertz(); }

private:
  double beat(const World &w) const override { return w.felt[0] / 2.4; }
  double share(double) const override { return 0.3; }
};

// A small bucket that tips when it is full, and closes a contact while it does.
class RainGauge final : public Beats {
public:
  Line line(std::uint32_t pin) const override { return pin == 0 && closed_ ? Line::Low : Line::Released; }

private:
  static constexpr double kMillimetres = 0.2794, kTips = 0.05; // for each tip, and its seconds
  double beat(const World &w) const override { return w.felt[0] / 3600 / kMillimetres; }
  double share(double hertz) const override { return std::min(0.5, kTips * hertz); }
};

// KY-040. Two contacts close and open one after the other while the knob goes on by a
// step: to the right CLK is first. Pins: CLK, DT, SW, + and GND.
class Encoder final : public Device {
public:
  void sense(const World &w) override {
    // Its place goes around, 0 is the same as 100: it turns on the shorter way.
    const int chosen = static_cast<int>(std::lround(w.felt[0]));
    if (chosen_ == kNowhere) chosen_ = chosen, place_ = wanted_ = kParts * chosen;
    wanted_ += kParts * static_cast<int>(std::remainder(chosen - chosen_, 100));
    chosen_ = chosen;
    if (place_ != wanted_ && next_ == kNever) next_ = w.now + kPart;
    if (const bool pressed = w.felt[1] >= 0.5; pressed != presses_) presses_ = pressed, pressing_ = w.now + kMicrosecond;
  }
  Nanoseconds next() const override { return std::min(next_, pressing_); }
  void proceed(const World &) override {
    if (pressing_ < next_) return pressed_ = presses_, void(pressing_ = kNever);
    place_ += place_ < wanted_ ? 1 : place_ > wanted_ ? -1 : 0;
    next_ = place_ == wanted_ ? kNever : next_ + kPart;
  }
  Line line(std::uint32_t pin) const override {
    const int part = (place_ % kParts + kParts) % kParts;
    const bool closed = pin == 0 ? part == 1 || part == 2 : pin == 1 ? part == 2 || part == 3 : pin == 2 && pressed_;
    return closed ? Line::Low : Line::Released;
  }
  std::optional<double> turn(const World &) const override { return place_ * 360.0 / kParts / kSteps; }

private:
  static constexpr int kParts = 4, kSteps = 20, kNowhere = -1; // of a step, and for a whole turn
  static constexpr Nanoseconds kPart = 5 * kMillisecond;
  int chosen_ = kNowhere, place_ = 0, wanted_ = 0;
  bool presses_ = false, pressed_ = false;
  Nanoseconds next_ = kNever, pressing_ = kNever;
};

} // namespace

std::unique_ptr<Device> makeFlow(std::uint64_t) { return std::make_unique<Flow>(); }
std::unique_ptr<Device> makeAnemometer(std::uint64_t) { return std::make_unique<Anemometer>(); }
std::unique_ptr<Device> makeRainGauge(std::uint64_t) { return std::make_unique<RainGauge>(); }
std::unique_ptr<Device> makeEncoder(std::uint64_t) { return std::make_unique<Encoder>(); }

} // namespace devices
