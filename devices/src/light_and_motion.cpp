// SPDX-License-Identifier: GPL-3.0-or-later
// BH1750 (light) and MPU6050 (acceleration and rotation), both over I2C.
#include "kinds.h"

#include <array>
#include <numbers>
#include <utility>

namespace devices {
namespace {

class Bh1750 final : public Device {
public:
  int address(const World &w) const override { return choice(w, 2) == 0 ? 0x23 : 0x5C; }
  bool start(const World &w, bool read) override {
    if (!read) return true;
    if (mode_ != 0 && w.now >= ready_) {
      // 1.2 counts for a lux; the finest mode and a longer time give more.
      const double counts = w.felt[0] * 1.2 * (fine() ? 2 : 1) * time_ / 69;
      result_ = low() ? rounded(std::floor(counts / 4) * 4, 0, 65535) : rounded(counts, 0, 65535);
      if (mode_ >= 0x20) mode_ = 0; // once
    }
    high_ = true;
    return true;
  }
  bool write(const World &w, std::uint8_t value) override {
    if (value == 0x00) mode_ = 0;
    if (value == 0x07) result_ = 0;
    if (value >> 3 == 0x08) time_ = (time_ & 0x1F) | (value & 7) << 5;
    if (value >> 5 == 0x03) time_ = (time_ & 0xE0) | (value & 0x1F);
    if ((value >> 4 == 1 || value >> 4 == 2) && (value & 0xF) <= 3) {
      mode_ = value;
      ready_ = w.now + (low() ? 16 : 120) * kMillisecond * time_ / 69;
    }
    return true;
  }
  std::uint8_t read(const World &) override { return byteOf(result_, std::exchange(high_, !high_) ? 8 : 0); }

private:
  bool fine() const { return (mode_ & 3) == 1; }
  bool low() const { return (mode_ & 3) == 3; }
  int mode_ = 0, time_ = 69;
  std::int32_t result_ = 0;
  Nanoseconds ready_ = 0;
  bool high_ = true;
};

class Mpu6050 final : public Device {
public:
  Mpu6050() { reset(); }
  int address(const World &w) const override { return 0x68 + choice(w, 2); }
  bool start(const World &w, bool read) override {
    if (!read) return isPointer_ = true, true;
    if ((registers_[0x6B] & 0x40) != 0) return true; // sleeps
    // It stands still: only gravity pulls. Roll turns around x, pitch around y.
    const double roll = w.felt[0] * std::numbers::pi / 180, pitch = w.felt[1] * std::numbers::pi / 180;
    const double perG = 16384 >> (registers_[0x1C] >> 3 & 3), perDegree = 131.0 / (1 << (registers_[0x1B] >> 3 & 3));
    const double values[] = {-std::sin(pitch) * perG, std::sin(roll) * std::cos(pitch) * perG, std::cos(roll) * std::cos(pitch) * perG, (25 - 36.53) * 340, 0, 0, w.felt[2] * perDegree};
    std::size_t at = 0x3B;
    for (const double v : values) {
      const std::int32_t raw = rounded(v, -32768, 32767);
      registers_[at++] = byteOf(raw, 8), registers_[at++] = byteOf(raw, 0);
    }
    return true;
  }
  bool write(const World &, std::uint8_t value) override {
    if (std::exchange(isPointer_, false)) return pointer_ = value & 0x7F, true;
    const std::size_t at = pointer_;
    pointer_ = (pointer_ + 1) & 0x7F;
    if (at == 0x6B && (value & 0x80) != 0) return reset(), true;
    if ((at >= 0x3A && at <= 0x48) || at == 0x75) return true; // only to read
    registers_[at] = value;
    return true;
  }
  std::uint8_t read(const World &) override {
    const std::uint8_t value = registers_[pointer_];
    pointer_ = (pointer_ + 1) & 0x7F;
    return value;
  }

private:
  void reset() {
    registers_.fill(0);
    registers_[0x6B] = 0x40;
    registers_[0x75] = 0x68;
    registers_[0x3A] = 1; // new data
  }
  std::array<std::uint8_t, 128> registers_{};
  std::size_t pointer_ = 0;
  bool isPointer_ = true;
};

} // namespace

std::unique_ptr<Device> makeBh1750(std::uint64_t) { return std::make_unique<Bh1750>(); }
std::unique_ptr<Device> makeMpu6050(std::uint64_t) { return std::make_unique<Mpu6050>(); }

} // namespace devices
