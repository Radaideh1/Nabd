// SPDX-License-Identifier: GPL-3.0-or-later
// BME680: temperature, humidity, pressure, and a small heater whose resistance falls
// when there is something in the air. The equations are those of Bosch.
#include "kinds.h"

#include <array>
#include <utility>

namespace devices {
namespace {

// Calibration numbers as a sensor of this kind has them.
constexpr int kT1 = 26041, kT2 = 26469, kT3 = 3;
constexpr int kP1 = 36673, kP2 = -10474, kP3 = 88, kP4 = 6853, kP5 = -99, kP6 = 30, kP7 = 47, kP8 = -1156, kP9 = -2843, kP10 = 30;
constexpr int kH1 = 789, kH2 = 1015, kH3 = 0, kH4 = 45, kH5 = 20, kH6 = 120, kH7 = -100;
constexpr int kG1 = -30, kG2 = -5969, kG3 = 18, kHeatRange = 1, kHeatValue = 46;

double fine(double raw) {
  const double a = (raw / 16384 - kT1 / 1024.0) * kT2, b = raw / 131072 - kT1 / 8192.0;
  return a + b * b * kT3 * 16;
}
double pascal(double raw, double fine) {
  const double t = fine / 2 - 64000;
  const double offset = (t * t * kP6 / 131072 + t * kP5 * 2) / 4 + kP4 * 65536.0;
  const double scale = (1 + (kP3 * t * t / 16384 + kP2 * t) / 524288 / 32768) * kP1;
  const double p = (1048576 - raw - offset / 4096) * 6250 / scale;
  const double q = p / 256;
  return p + (kP9 * p * p / 2147483648.0 + p * kP8 / 32768 + q * q * q * kP10 / 131072 + kP7 * 128) / 16;
}
double humidity(double raw, double fine) {
  const double t = fine / 5120;
  const double a = raw - (kH1 * 16 + kH3 / 2.0 * t);
  const double b = a * (kH2 / 262144.0 * (1 + kH4 / 16384.0 * t + kH5 / 1048576.0 * t * t));
  return b + (kH6 / 16384.0 + kH7 / 2097152.0 * t) * b * b;
}
double ohms(int raw, int range) {
  constexpr double kFirst[] = {0, 0, 0, 0, 0, -1, 0, -0.8, 0, 0, -0.2, -0.5, 0, -1, 0, 0}, kSecond2[] = {0, 0, 0, 0, 0.1, 0.7, 0, -0.8, -0.1, 0, 0, 0, 0, 0, 0, 0};
  const double a = 1340 * (1 + kFirst[range] / 100), b = 1 + kSecond2[range] / 100;
  return 1 / (b * 0.000000125 * (1 << range) * ((raw - 512) / a + 1));
}

class Bme680 final : public Device {
public:
  Bme680() {
    const auto two = [this](std::size_t at, int v) { registers_[at] = byteOf(v, 0), registers_[at + 1] = byteOf(v, 8); };
    const auto one = [this](std::size_t at, int v) { registers_[at] = byteOf(v, 0); };
    two(0xE9, kT1), two(0x8A, kT2), one(0x8C, kT3);
    two(0x8E, kP1), two(0x90, kP2), one(0x92, kP3), two(0x94, kP4), two(0x96, kP5), one(0x99, kP6), one(0x98, kP7), two(0x9C, kP8), two(0x9E, kP9), one(0xA0, kP10);
    one(0xE1, kH2 >> 4), one(0xE2, (kH2 & 0xF) << 4 | (kH1 & 0xF)), one(0xE3, kH1 >> 4);
    one(0xE4, kH3), one(0xE5, kH4), one(0xE6, kH5), one(0xE7, kH6), one(0xE8, kH7);
    two(0xEB, kG2), one(0xED, kG1), one(0xEE, kG3);
    one(0x00, kHeatValue), one(0x02, kHeatRange << 4);
    one(0xD0, 0x61);
    restart();
  }
  int address(const World &w) const override { return 0x77 - choice(w, 2); }
  bool start(const World &w, bool read) override {
    if (!read) isPointer_ = true;
    update(w);
    return true;
  }
  bool write(const World &w, std::uint8_t value) override { // pairs of a register and its value
    if (std::exchange(isPointer_, !isPointer_)) return pointer_ = value, true;
    if (pointer_ == 0xE0 && value == 0xB6) return restart(), true;
    if (pointer_ < 0x50 || pointer_ > 0x75) return true;
    registers_[pointer_] = value;
    if (pointer_ == 0x74 && (value & 3) == 1) {
      registers_[0x1D] = heats() ? 0x60 : 0x20;
      ready_ = w.now + duration();
    }
    return true;
  }
  std::uint8_t read(const World &) override { return registers_[pointer_++]; }

private:
  int cycles(std::size_t at, int shift) const {
    const int setting = registers_[at] >> shift & 7;
    return setting == 0 ? 0 : 1 << std::min(setting - 1, 4);
  }
  bool heats() const { return (registers_[0x71] & 0x10) != 0; }
  Nanoseconds heating() const { return static_cast<Nanoseconds>((registers_[0x64] & 0x3F) << 2 * (registers_[0x64] >> 6)) * kMillisecond; }
  Nanoseconds duration() const {
    const int all = cycles(0x74, 5) + cycles(0x74, 2) + cycles(0x72, 0);
    return (all * 1963 + 477 * 4 + 477 * 5 + 1000) * kMicrosecond + (heats() ? heating() : 0);
  }
  void restart() {
    for (std::size_t at = 0x1D; at <= 0x75; ++at) registers_[at] = 0;
    registers_[0x1F] = registers_[0x22] = registers_[0x25] = 0x80;
    ready_ = kNever;
  }
  void update(const World &w) {
    if (w.now < ready_) return;
    ready_ = kNever;
    const std::int32_t t = cycles(0x74, 5) > 0 ? inverse(w.felt[0], 0, 0xFFFFF, [](std::int32_t raw) { return fine(raw) / 5120; }) : 0x80000;
    const double f = fine(t);
    const std::int32_t p = cycles(0x74, 2) > 0 ? 0xFFFFF - inverse(w.felt[2] * 100, 0, 0xFFFFF, [f](std::int32_t raw) { return pascal(0xFFFFF - raw, f); }) : 0x80000;
    const std::int32_t h = cycles(0x72, 0) > 0 ? inverse(w.felt[1], kH1 * 16, 0xFFFF, [f](std::int32_t raw) { return humidity(raw, f); }) : 0x8000;
    std::size_t at = 0x1F;
    for (const std::int32_t v : {p, t}) registers_[at++] = byteOf(v, 12), registers_[at++] = byteOf(v, 4), registers_[at++] = static_cast<std::uint8_t>((v & 0xF) << 4);
    registers_[0x25] = byteOf(h, 8), registers_[0x26] = byteOf(h, 0);
    if (heats()) {
      const bool hot = (registers_[0x70] & 8) == 0 && registers_[0x5A] > 0 && heating() >= 20 * kMillisecond;
      const double wanted = w.felt[3] * 1e3;
      int range = 0;
      while (range < 15 && ohms(512, range) / wanted > std::sqrt(2)) ++range;
      const std::int32_t raw = 1023 - inverse(wanted, 0, 1023, [range](std::int32_t v) { return ohms(1023 - v, range); });
      registers_[0x2A] = byteOf(raw, 2), registers_[0x2B] = static_cast<std::uint8_t>((raw & 3) << 6 | 0x20 | (hot ? 0x10 : 0) | range);
    } else {
      registers_[0x2A] = registers_[0x2B] = 0;
    }
    registers_[0x1D] = 0x80;
    registers_[0x74] &= 0xFC;
  }

  std::array<std::uint8_t, 256> registers_{};
  std::uint8_t pointer_ = 0;
  bool isPointer_ = true;
  Nanoseconds ready_ = kNever;
};

} // namespace

std::unique_ptr<Device> makeBme680(std::uint64_t) { return std::make_unique<Bme680>(); }

} // namespace devices
