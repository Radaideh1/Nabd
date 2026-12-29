// SPDX-License-Identifier: GPL-3.0-or-later
// PCA9685: sixteen outputs that switch on and off by themselves, for servos and lamps.
#include "registers.h"

namespace devices {
namespace {

// A counter goes from 0 to 4095 again and again. Each output has two numbers: where it
// goes HIGH and where LOW. Pins: VCC, GND, SCL, SDA, OE and the outputs 0 to 15.
class Pca9685 final : public Registers {
public:
  Pca9685() {
    bytes_[kMode1] = kSleep | 1, bytes_[kMode2] = kDrives, bytes_[kPrescale] = 30;
    for (std::size_t i = 0; i < kOutputs; ++i) bytes_[kFirst + 4 * i + 3] = kWhole;
  }
  int address(const World &w) const override { return 0x40 + static_cast<int>(w.values[0]); }
  void setLevel(const World &w, std::uint32_t, bool high) override {
    if (high != isOff_) isOff_ = high, next_ = w.now + kMicrosecond;
  }
  Nanoseconds next() const override { return next_; }
  void proceed(const World &w) override {
    shown_ = 0, next_ = kNever;
    const bool runs = !isOff_ && (bytes_[kMode1] & kSleep) == 0;
    for (std::uint32_t i = 0; i < kOutputs; ++i)
      if (w.volts[kPins + i] && isOn(i, w.now, runs) != ((bytes_[kMode2] & kInverts) != 0 && !isOff_)) shown_ |= 1u << i;
  }
  Line line(std::uint32_t pin) const override {
    if (pin < kPins) return Line::Released;
    if (shown_ >> (pin - kPins) & 1) return (bytes_[kMode2] & kDrives) != 0 ? Line::High : Line::Released;
    return Line::Low;
  }
  std::string_view trouble(const World &) const override { return isOff_ ? "OE is HIGH, so all outputs are off" : ""; }

private:
  static constexpr std::uint8_t kMode1 = 0x00, kMode2 = 0x01, kFirst = 0x06, kAll = 0xFA, kPrescale = 0xFE;
  static constexpr std::uint8_t kSleep = 0x10, kIncrements = 0x20, kRestart = 0x80, kDrives = 0x04, kInverts = 0x10, kWhole = 0x10;
  static constexpr std::uint32_t kOutputs = 16, kPins = 5;
  static constexpr Nanoseconds kCounts = 4096;

  std::uint8_t after(std::uint8_t at) const override { return static_cast<std::uint8_t>((bytes_[kMode1] & kIncrements) != 0 ? at + 1 : at); }
  void set(const World &w, std::uint8_t at, std::uint8_t value) override {
    if (at == kPrescale) { // only while it sleeps
      if ((bytes_[kMode1] & kSleep) != 0) bytes_[at] = std::max<std::uint8_t>(value, 3);
    } else if (at >= kAll) {
      for (std::size_t i = 0; i < kOutputs; ++i) bytes_[kFirst + 4 * i + (at - kAll)] = value;
    } else if (at == kMode1) {
      if ((bytes_[at] & kSleep) != 0 && (value & kSleep) == 0) begun_ = w.now;
      bytes_[at] = value & static_cast<std::uint8_t>(~kRestart);
    } else {
      bytes_[at] = value;
    }
    next_ = w.now + kMicrosecond; // when the whole message is there
  }
  Nanoseconds tick() const { return (bytes_[kPrescale] + 1) * 40; } // it counts with 25 MHz

  // Also finds out when that changes.
  bool isOn(std::uint32_t i, Nanoseconds now, bool runs) {
    const std::uint8_t *four = &bytes_[kFirst + 4 * i];
    if (!runs || (four[3] & kWhole) != 0) return false;
    if ((four[1] & kWhole) != 0) return true;
    const Nanoseconds on = (four[1] & 0xF) << 8 | four[0], off = (four[3] & 0xF) << 8 | four[2];
    if (on == off) return false;
    const Nanoseconds round = kCounts * tick(), at = (now - begun_) % round, start = now - at;
    for (const Nanoseconds edge : {on * tick(), off * tick()}) next_ = std::min(next_, start + edge + (edge <= at ? round : 0));
    const Nanoseconds count = at / tick();
    return on < off ? count >= on && count < off : count >= on || count < off;
  }

  std::uint32_t shown_ = 0; // a bit for each output that is on
  Nanoseconds begun_ = 0, next_ = kNever;
  bool isOff_ = false;
};

} // namespace

std::unique_ptr<Device> makePca9685(std::uint64_t) { return std::make_unique<Pca9685>(); }

} // namespace devices
