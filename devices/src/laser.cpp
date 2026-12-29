// SPDX-License-Identifier: GPL-3.0-or-later
// VL53L0X: it measures how long a flash of its laser needs to an obstacle and back.
#include "registers.h"

namespace devices {
namespace {

class Vl53l0x final : public Registers {
public:
  Vl53l0x() { reset(); }
  int address(const World &) const override { return address_; }
  bool start(const World &w, bool read) override { return awake_ && w.now >= ready_ && Registers::start(w, read); }
  void setLevel(const World &w, std::uint32_t, bool high) override {
    if (high == awake_) return;
    awake_ = high;
    if (high) ready_ = w.now + 1200 * kMicrosecond;
    else reset(); // also its address
  }
  std::string_view trouble(const World &) const override { return awake_ ? "" : "XSHUT is LOW, so the sensor sleeps. Leave it open or make it HIGH."; }

private:
  static constexpr std::uint8_t kStart = 0x00, kPeriod = 0x04, kClear = 0x0B, kReady = 0x13, kStatus = 0x14, kRange = 0x1E, kLimit = 0x44, kTime = 0x71, kAddress = 0x8A;
  void reset() {
    bytes_.fill(0);
    bytes_[0xC0] = 0xEE, bytes_[0xC1] = 0xAA, bytes_[0xC2] = 0x10;
    putHighFirst(kLimit, 0.25 * 128), putHighFirst(kTime, 33);
    address_ = 0x29;
    done_ = kNever;
  }
  // From one distance to the next: as fast as it can, or in the rhythm that the program chose.
  Nanoseconds period() const { return std::max(duration(), (bytes_[kStart] & 4) != 0 ? (bytes_[kPeriod] << 8 | bytes_[kPeriod + 1]) * kMillisecond : 0); }
  Nanoseconds duration() const { return std::max(1, bytes_[kTime] << 8 | bytes_[kTime + 1]) * kMillisecond; }
  void update(const World &w) override {
    if (w.now < done_) return;
    // With a lower limit for the light that comes back it sees farther, but also what is not there.
    const bool wide = (bytes_[kLimit] << 8 | bytes_[kLimit + 1]) <= 13;
    const double millimetres = std::round(w.felt[0] * 10);
    const bool sees = millimetres <= (wide ? 2000 : 1200);
    bytes_[kReady] = 4;
    bytes_[kStatus] = static_cast<std::uint8_t>((sees ? 11 : 9) << 3);
    putHighFirst(kRange, sees ? millimetres : 8190);
    if (!repeats_) done_ = kNever;
    else done_ += ((w.now - done_) / period() + 1) * period();
  }
  void set(const World &w, std::uint8_t at, std::uint8_t value) override {
    if (at == kReady || (at >= kStatus && at <= kRange + 1) || at >= 0xC0) return; // only to read
    if (at == kAddress) address_ = value & 0x7F;
    if (at == kClear) bytes_[kReady] = 0;
    if (at == kStart) repeats_ = (value & 6) != 0, done_ = (value & 7) != 0 ? w.now + duration() : kNever;
    bytes_[at] = value;
  }
  int address_ = 0x29;
  bool awake_ = true, repeats_ = false;
  Nanoseconds ready_ = 0, done_ = kNever; // when it can listen, and when it knows the distance
};

} // namespace

std::unique_ptr<Device> makeVl53l0x(std::uint64_t) { return std::make_unique<Vl53l0x>(); }

} // namespace devices
