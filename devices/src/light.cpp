// SPDX-License-Identifier: GPL-3.0-or-later
// More sensors for light over I2C: VEML7700 and TSL2561 (brightness), TCS34725
// (colours) and APDS-9960 (colours, distance and movements of a hand).
#include "kinds.h"

#include <array>
#include <utility>

namespace devices {
namespace {

// Words with the low byte first.
class Veml7700 final : public Device {
public:
  int address(const World &) const override { return 0x10; }
  bool start(const World &w, bool read) override {
    if (!read) return isPointer_ = true, true;
    low_ = true;
    if (isOn() && w.now >= ready_) {
      // In strong light it counts too little. This is what the equation of the maker corrects.
      const double lux = w.felt[0], seen = inverse(lux * 16, 0, 1 << 22, [](std::int32_t v) { return corrected(v / 16.0) * 16; }) / 16.0;
      const double step = 0.0036 * (800 / time()) * (2 / gain());
      words_[4] = static_cast<std::uint16_t>(rounded(seen / step, 0, 65535));
      words_[5] = static_cast<std::uint16_t>(rounded(seen / step * 1.8, 0, 65535)); // white: a wider range of colours
    }
    return true;
  }
  bool write(const World &w, std::uint8_t value) override {
    if (std::exchange(isPointer_, false)) return pointer_ = value & 7, low_ = true, true;
    if (std::exchange(low_, !low_)) return first_ = value, true;
    if (pointer_ > 3) return true;
    words_[pointer_] = static_cast<std::uint16_t>(value << 8 | first_);
    if (pointer_ == 0) ready_ = w.now + 2500 * kMicrosecond + static_cast<Nanoseconds>(time() * 1e6);
    return true;
  }
  std::uint8_t read(const World &) override { return byteOf(words_[pointer_], std::exchange(low_, !low_) ? 0 : 8); }

private:
  static double corrected(double l) { return (((6.0135e-13 * l - 9.3924e-9) * l + 8.1488e-5) * l + 1.0023) * l; }
  bool isOn() const { return (words_[0] & 1) == 0; }
  double time() const { // milliseconds
    switch (words_[0] >> 6 & 0xF) {
    case 1: return 200;
    case 2: return 400;
    case 3: return 800;
    case 8: return 50;
    case 0xC: return 25;
    default: return 100;
    }
  }
  double gain() const {
    constexpr double kGains[] = {1, 2, 0.125, 0.25};
    return kGains[words_[0] >> 11 & 3];
  }
  std::array<std::uint16_t, 8> words_{1, 0, 0, 0, 0, 0, 0, 0xC481};
  std::size_t pointer_ = 0;
  std::uint8_t first_ = 0;
  bool isPointer_ = true, low_ = true;
  Nanoseconds ready_ = 0;
};

// Two diodes: one for all light and one for infrared.
class Tsl2561 final : public Device {
public:
  int address(const World &w) const override {
    constexpr int kAddresses[] = {0x39, 0x29, 0x49};
    return kAddresses[choice(w, 3)];
  }
  bool start(const World &w, bool read) override {
    if (!read) return isPointer_ = true, true;
    update(w);
    return true;
  }
  bool write(const World &w, std::uint8_t value) override {
    if (std::exchange(isPointer_, false)) return pointer_ = value & 0xF, true;
    if (pointer_ == 0) value &= 3;
    if (pointer_ < 7) registers_[pointer_] = value;
    if (pointer_ <= 1) since_ = w.now;
    pointer_ = (pointer_ + 1) & 0xF;
    return true;
  }
  std::uint8_t read(const World &) override {
    const std::uint8_t value = registers_[pointer_];
    pointer_ = (pointer_ + 1) & 0xF;
    return value;
  }

private:
  void update(const World &w) {
    constexpr double kParts[] = {11.0 / 322, 81.0 / 322, 1, 1};
    constexpr int kMost[] = {5047, 37177, 65535, 65535};
    const std::size_t time = registers_[1] & 3;
    if (registers_[0] != 3) {
      for (std::size_t at = 0xC; at < 0x10; ++at) registers_[at] = 0;
      return;
    }
    if (w.now < since_ + static_cast<Nanoseconds>(402e6 * kParts[time])) return;
    // Daylight: a fifth as much infrared. With this the equation of the maker gives the light again.
    constexpr double kInfrared = 0.2;
    const double all = w.felt[0] / (0.0325 - 0.0440 * kInfrared) * kParts[time] / ((registers_[1] & 0x10) != 0 ? 1 : 16);
    std::size_t at = 0xC;
    for (const double v : {all, all * kInfrared}) {
      const std::int32_t count = rounded(v, 0, kMost[time]);
      registers_[at++] = byteOf(count, 0), registers_[at++] = byteOf(count, 8);
    }
  }
  std::array<std::uint8_t, 16> registers_{0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0x50, 0, 0, 0, 0, 0};
  std::size_t pointer_ = 0;
  bool isPointer_ = true;
  Nanoseconds since_ = 0;
};

// Four counts of colours: clear, red, green and blue, the low byte first.
void putColours(std::span<std::uint8_t> to, double red, double green, double blue, double most) {
  std::size_t at = 0;
  blue *= 0.9; // so that three equal parts look like daylight
  for (const double v : {red + green + blue, red, green, blue}) {
    const std::int32_t count = rounded(v, 0, std::min(most, 65535.0));
    to[at++] = byteOf(count, 0), to[at++] = byteOf(count, 8);
  }
}
constexpr double kGains[] = {1, 4, 16, 60}, kOtherGains[] = {1, 4, 16, 64};
constexpr Nanoseconds kCycle = 2400 * kMicrosecond;

class Tcs34725 final : public Device {
public:
  Tcs34725() { registers_[0x01] = registers_[0x03] = 0xFF, registers_[0x12] = 0x44; }
  int address(const World &) const override { return 0x29; }
  bool start(const World &w, bool read) override {
    if (!read) return isPointer_ = true, true;
    const int cycles = 256 - registers_[1];
    if ((registers_[0] & 3) != 3) return true;
    if (w.now < since_ + cycles * kCycle) return true;
    const double each = 0.5 * cycles * kGains[registers_[0xF] & 3];
    putColours(std::span(registers_).subspan(0x14, 8), w.felt[0] * each, w.felt[1] * each, w.felt[2] * each, 1024.0 * cycles);
    registers_[0x13] = 0x11;
    return true;
  }
  bool write(const World &w, std::uint8_t value) override {
    if (std::exchange(isPointer_, false)) return pointer_ = value & 0x1F, true;
    if (pointer_ < 0x10) registers_[pointer_] = value;
    if (pointer_ == 0 && (value & 3) == 3) since_ = w.now + kCycle, registers_[0x13] = 0;
    if (pointer_ == 0 && (value & 3) != 3) registers_[0x13] = 0;
    pointer_ = (pointer_ + 1) & 0x1F;
    return true;
  }
  std::uint8_t read(const World &) override {
    const std::uint8_t value = registers_[pointer_];
    pointer_ = (pointer_ + 1) & 0x1F;
    return value;
  }

private:
  std::array<std::uint8_t, 32> registers_{};
  std::size_t pointer_ = 0;
  bool isPointer_ = true;
  Nanoseconds since_ = 0;
};

// Four diodes look at a hand. When it is at one side they see different amounts, and
// from the order of that a program finds out where the hand goes.
class Apds9960 final : public Device {
public:
  Apds9960() { registers_[0x81] = 0xFF, registers_[0x92] = 0xAB; }
  int address(const World &) const override { return 0x39; }
  bool start(const World &w, bool read) override {
    if (!read) isPointer_ = true;
    update(w);
    return true;
  }
  bool write(const World &w, std::uint8_t value) override {
    if (std::exchange(isPointer_, false)) return pointer_ = value, true;
    const std::uint8_t at = pointer_++;
    if (at == 0xAB && (value & 4) != 0) sets_ = 0, last_ = w.now; // forget the movements
    if (at == 0x80 && ((value ^ registers_[at]) & 0x43) != 0) since_ = last_ = w.now, sets_ = 0;
    if (at >= 0x80 && at < 0x92) registers_[at] = value;
    if (at >= 0x9D && at <= 0xAB) registers_[at] = at == 0xAB ? value & ~4 : value;
    return true;
  }
  std::uint8_t read(const World &) override {
    if (pointer_ < 0xFC) return registers_[pointer_++];
    const std::uint8_t value = registers_[pointer_];
    if (pointer_ == 0xFF && sets_ > 0) --sets_, tell();
    pointer_ = pointer_ == 0xFF ? 0xFC : pointer_ + 1; // around and around
    return value;
  }

private:
  bool on(int what) const { return (registers_[0x80] & 1) != 0 && (registers_[0x80] & what) != 0; }
  void tell() {
    registers_[0xAE] = static_cast<std::uint8_t>(sets_);
    constexpr int kNeeded[] = {1, 4, 8, 16};
    registers_[0xAF] = sets_ >= kNeeded[registers_[0xA2] >> 6] ? 1 : 0;
  }
  void update(const World &w) {
    const int cycles = 256 - registers_[0x81];
    std::uint8_t status = 0;
    if (on(2) && w.now >= since_ + cycles * kCycle) {
      const double each = 12.0 * cycles * kOtherGains[registers_[0x8F] & 3]; // the light of a room
      putColours(std::span(registers_).subspan(0x94, 8), each, each, each, std::min(1025.0 * cycles, 65535.0));
      status |= 1;
    }
    const double near = 4 / std::max(w.felt[0], 0.1), gain = 1 << (registers_[0x8F] >> 2 & 3);
    const double seen = std::min(255.0, 255 * near * near * gain / 4);
    if (on(4) && w.now >= since_ + 5 * kMillisecond) registers_[0x9C] = byteOf(rounded(seen, 0, 255), 0), status |= 2;
    if (on(0x40)) {
      constexpr Nanoseconds kEach = 6 * kMillisecond;
      const bool there = seen > registers_[0xA0];
      if (there) registers_[0xAB] |= 1;
      else if (seen < registers_[0xA1]) registers_[0xAB] &= 0xFE;
      if ((registers_[0xAB] & 1) != 0 && there) {
        const Nanoseconds more = (w.now - last_) / kEach;
        sets_ = static_cast<int>(std::min<Nanoseconds>(32, sets_ + more));
        last_ += more * kEach;
      } else {
        last_ = w.now;
      }
      const double x = w.felt[1] / 20, y = w.felt[2] / 20; // -0.5 to 0.5
      std::size_t at = 0xFC;
      for (const double part : {1 - y, 1 + y, 1 + x, 1 - x}) registers_[at++] = byteOf(rounded(seen * part, 0, 255), 0); // up, down, left, right
      tell();
    }
    registers_[0x93] = status;
  }

  std::array<std::uint8_t, 256> registers_{};
  std::uint8_t pointer_ = 0;
  bool isPointer_ = true;
  int sets_ = 0; // that wait in its memory
  Nanoseconds since_ = 0, last_ = 0;
};

} // namespace

std::unique_ptr<Device> makeVeml7700(std::uint64_t) { return std::make_unique<Veml7700>(); }
std::unique_ptr<Device> makeTsl2561(std::uint64_t) { return std::make_unique<Tsl2561>(); }
std::unique_ptr<Device> makeTcs34725(std::uint64_t) { return std::make_unique<Tcs34725>(); }
std::unique_ptr<Device> makeApds9960(std::uint64_t) { return std::make_unique<Apds9960>(); }

} // namespace devices
