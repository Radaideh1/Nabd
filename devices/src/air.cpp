// SPDX-License-Identifier: GPL-3.0-or-later
// What is in the air: MH-Z19B (carbon dioxide) and PMS5003 (dust) with a serial port.
#include "serial.h"

#include <array>
#include <numeric>
#include <vector>

namespace devices {
namespace {

// It answers questions of nine bytes. Its pin PWM says the same: once in about a
// second it is HIGH, and longer with more gas.
class Mhz19 final : public SerialDevice {
public:
  static constexpr std::uint32_t kPwm = 4;
  static constexpr DeviceType::Uart kPins{2, 3};
  Mhz19() : SerialDevice(kPins) { timer_ = 0; }

  Line line(std::uint32_t pin) const override { return pin != kPwm ? SerialDevice::line(pin) : pwm_ ? Line::High : Line::Low; }

private:
  static std::uint8_t sum(std::span<const std::uint8_t> message) { return static_cast<std::uint8_t>(-std::accumulate(message.begin() + 1, message.begin() + 8, 0)); }

  void ring(const World &w, Nanoseconds) override {
    constexpr Nanoseconds kCycle = 1004 * kMillisecond;
    pwm_ = !pwm_;
    if (pwm_) length_ = 2 * kMillisecond + static_cast<Nanoseconds>(gas(w) / range_ * 1e9);
    timer_ = w.now + (pwm_ ? length_ : kCycle - length_);
  }
  double gas(const World &w) const { return std::clamp(std::round(w.felt[0]), 0.0, static_cast<double>(range_)); }

  void take(const World &w, std::uint8_t byte) override {
    if (count_ == 0 && byte != 0xFF) return;
    message_[count_++] = byte;
    if (count_ < message_.size()) return;
    count_ = 0;
    if (sum(message_) != message_[8]) return;
    const int gas_ = static_cast<int>(gas(w)), warmth = rounded(w.felt[1], -40, 85), more = rounded(w.felt[1] * 100, -4000, 8500);
    std::array<std::uint8_t, 9> a{0xFF, message_[2]};
    const auto put = [&a](std::size_t at, int value) { a[at] = byteOf(value, 8), a[at + 1] = byteOf(value, 0); };
    switch (message_[2]) {
    case 0x79: corrects_ = message_[3] == 0xA0; break;
    case 0x7D: a[7] = corrects_ ? 1 : 0; break;
    case 0x84: put(2, gas_), put(4, 32000); break;
    case 0x85: put(2, more), put(4, gas_); break;
    case 0x86: put(2, gas_), a[4] = static_cast<std::uint8_t>(warmth + 40); break;
    case 0x99:
      if (const int range = message_[6] << 8 | message_[7]; range >= 1000 && range <= 10000) range_ = range;
      else if (const int other = message_[3] << 8 | message_[4]; other >= 1000 && other <= 10000) range_ = other; // some libraries put it here
      break;
    case 0x9B: put(4, range_); break;
    case 0x9C: put(4, 400); break;
    case 0xA0: a[2] = '0', a[3] = '5', a[4] = '0', a[5] = '2'; break;
    case 0x78:
    case 0x87:
    case 0x88: return; // a new start and both ways to calibrate it: there is no answer
    default: break;
    }
    a[8] = sum(a);
    say(w, a);
  }

  std::array<std::uint8_t, 9> message_{};
  std::size_t count_ = 0;
  bool corrects_ = true, pwm_ = false;
  int range_ = 5000;
  Nanoseconds length_ = 0;
};

// It tells what it finds about once in a second, or when the program asks.
class Pms5003 final : public SerialDevice {
public:
  static constexpr std::uint32_t kSet = 2, kReset = 5;
  static constexpr DeviceType::Uart kPins{3, 4};
  Pms5003() : SerialDevice(kPins) { timer_ = 0; }

  void setLevel(const World &w, std::uint32_t pin, bool high) override {
    if (pin == kSet) sleeps(w, !high);
    else if (pin == kReset && high && !on_) on_ = true, tells_ = true, sleeps_ = false, timer_ = w.now + kPause;
    else if (pin == kReset && !high) on_ = false, timer_ = kNever, hush();
    else SerialDevice::setLevel(w, pin, high);
  }
  std::string_view trouble(const World &) const override {
    return !on_ ? "RESET is LOW, so the sensor does nothing. Leave it open or connect it to HIGH." : sleeps_ ? "The sensor sleeps. SET must be HIGH or open, and a program can wake it up." : "";
  }

private:
  static constexpr Nanoseconds kPause = kSecond;

  void sleeps(const World &w, bool now) {
    if (now == sleeps_) return;
    sleeps_ = now;
    timer_ = now || !tells_ || !on_ ? kNever : w.now + kPause;
  }
  void ring(const World &w, Nanoseconds at) override {
    if (begins_) return begins_ = false, void(timer_ = w.now + kPause);
    tell(w);
    timer_ = std::max(at, w.now - kPause) + kPause;
  }
  void tell(const World &w) {
    // One slider for the usual number; the others keep the usual relation to it.
    const double fine = w.felt[0];
    const int dust[] = {rounded(fine * 0.65, 0, 999), rounded(fine, 0, 999), rounded(fine * 1.15, 0, 999)};
    std::array<std::uint8_t, 32> frame{0x42, 0x4D, 0, 28};
    std::size_t at = 4;
    const auto put = [&](int value) { frame[at++] = byteOf(value, 8), frame[at++] = byteOf(value, 0); };
    for (int twice = 0; twice < 2; ++twice)
      for (const int v : dust) put(v);
    for (const double count : {180.0, 53.0, 9.0, 0.9, 0.35, 0.15}) put(rounded(fine * count, 0, 65535)); // particles in 0.1 l
    put(0x9700);
    put(std::accumulate(frame.begin(), frame.begin() + 30, 0));
    say(w, frame);
  }
  void take(const World &w, std::uint8_t byte) override {
    if (!on_) return;
    if ((count_ == 0 && byte != 0x42) || (count_ == 1 && byte != 0x4D)) return void(count_ = 0);
    message_[count_++] = byte;
    if (count_ < message_.size()) return;
    count_ = 0;
    if (std::accumulate(message_.begin(), message_.begin() + 5, 0) != (message_[5] << 8 | message_[6])) return;
    if (message_[2] == 0xE4) return sleeps(w, message_[4] == 0);
    if (sleeps_) return;
    if (message_[2] == 0xE1) tells_ = message_[4] != 0, timer_ = tells_ ? w.now + kPause : kNever;
    if (message_[2] == 0xE2 && !tells_) tell(w);
  }

  std::array<std::uint8_t, 7> message_{};
  std::size_t count_ = 0;
  bool on_ = true, sleeps_ = false, tells_ = true, begins_ = true;
};

} // namespace

std::unique_ptr<Device> makeMhz19(std::uint64_t) { return std::make_unique<Mhz19>(); }
std::unique_ptr<Device> makePms5003(std::uint64_t) { return std::make_unique<Pms5003>(); }

} // namespace devices
