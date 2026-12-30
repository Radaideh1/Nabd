// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kinds.h"

#include <string>
#include <utility>

namespace devices {

// A sensor with a serial port: 8 bits, no parity, one stop bit.
class SerialDevice : public Device {
public:
  explicit SerialDevice(DeviceType::Uart pins) : pins_(pins), bit_(1e9 / pins.baud) {}

  Line line(std::uint32_t pin) const override { return pin != pins_.tx ? Line::Released : high_ ? Line::High : Line::Low; }
  void setLevel(const World &w, std::uint32_t pin, bool high) override {
    if (pin != pins_.rx || high == level_) return;
    listen(w, w.now);
    level_ = high;
    if (!high && taken_ < 0) taken_ = 0, got_ = 0, start_ = w.now;
    takeAt_ = taken_ < 0 ? kNever : start_ + time(9.6);
  }
  Nanoseconds next() const override { return std::min({sendAt_, takeAt_, timer_}); }
  void proceed(const World &w) override {
    if (takeAt_ <= w.now) listen(w, std::exchange(takeAt_, kNever));
    if (sendAt_ <= w.now) step();
    if (timer_ <= w.now) ring(w, std::exchange(timer_, kNever));
  }

protected:
  virtual void take(const World &, std::uint8_t) = 0;    // a byte came
  virtual void ring(const World &, Nanoseconds /*at*/) {} // timer_ is over
  template <typename Bytes> void say(const World &w, const Bytes &bytes) {
    for (const std::uint8_t b : bytes) waiting_ += static_cast<char>(b);
    if (sendAt_ == kNever) sent_ = 10, begun_ = w.now - time(10), sendAt_ = w.now;
  }
  void hush() { waiting_.clear(); }
  bool busy() const { return sendAt_ != kNever; } // it sends
  Nanoseconds timer_ = kNever;

private:
  Nanoseconds time(double bits) const { return static_cast<Nanoseconds>(std::llround(bits * bit_)); }
  bool levelOf(int bit) const { return (frame_ >> bit & 1) != 0; }
  void step() {
    if (sent_ == 10) {
      if (waiting_.empty()) return void(sendAt_ = kNever);
      frame_ = 0x200u | static_cast<std::uint32_t>(static_cast<std::uint8_t>(waiting_[0])) << 1;
      waiting_.erase(0, 1);
      begun_ += time(10);
      sent_ = 0;
    }
    high_ = levelOf(sent_);
    do ++sent_;
    while (sent_ < 10 && levelOf(sent_) == high_);
    sendAt_ = begun_ + time(sent_);
  }
  void listen(const World &w, Nanoseconds to) {
    while (taken_ >= 0 && start_ + time(taken_ + 0.5) < to) {
      if (taken_ == 0 && level_) return void(taken_ = -1);
      if (taken_ == 9) {
        taken_ = -1;
        if (level_) take(w, static_cast<std::uint8_t>(got_));
        return;
      }
      if (level_ && taken_ > 0) got_ |= 1u << (taken_ - 1);
      ++taken_;
    }
  }

  DeviceType::Uart pins_;
  double bit_; // nanoseconds
  std::string waiting_;
  std::uint32_t frame_ = 0, got_ = 0;
  int sent_ = 10, taken_ = -1;
  bool high_ = true, level_ = true;
  Nanoseconds begun_ = 0, sendAt_ = kNever, start_ = 0, takeAt_ = kNever;
};

} // namespace devices
