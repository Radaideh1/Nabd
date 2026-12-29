// SPDX-License-Identifier: GPL-3.0-or-later
// How something stands in space, over I2C: ADXL345 (acceleration), HMC5883L (compass)
// and BNO055, which makes angles out of both by itself.
#include "registers.h"

#include <numbers>

namespace devices {
namespace {

constexpr double kRadians = std::numbers::pi / 180, kGravity = 9.80665;

// What was level and is now turned around its long axis (roll) and its short one (pitch).
Vector tilted(Vector v, double roll, double pitch) {
  const double sr = std::sin(roll * kRadians), cr = std::cos(roll * kRadians), sp = std::sin(pitch * kRadians), cp = std::cos(pitch * kRadians);
  const double x = v[0] * cp - v[2] * sp, z = v[0] * sp + v[2] * cp;
  return {x, v[1] * cr + z * sr, z * cr - v[1] * sr};
}
// The magnetic field of the earth in microtesla. It points to the north and into the
// ground. x looks in this direction, counted with the clock from the north, y to the left.
Vector field(double direction) {
  constexpr double kLevel = 30, kDown = 40;
  return {kLevel * std::cos(direction * kRadians), kLevel * std::sin(direction * kRadians), -kDown};
}

class Adxl345 final : public Registers {
public:
  Adxl345() { bytes_[0x00] = 0xE5, bytes_[0x2C] = 0x0A; }
  int address(const World &w) const override { return choice(w, 2) == 0 ? 0x53 : 0x1D; }

private:
  void update(const World &w) override {
    if ((bytes_[0x2D] & 0x08) == 0) return; // it does not measure
    const int range = bytes_[0x31] & 3;
    const bool full = (bytes_[0x31] & 0x08) != 0; // as fine in every range
    const double perG = full ? 256 : 256 >> range, most = full ? 512 << range : 512;
    const Vector g = tilted({0, 0, 1}, w.felt[0], w.felt[1]);
    for (std::size_t i = 0; i < 3; ++i) putLowFirst(0x32 + 2 * i, std::clamp(g[i] * perG, -most, most - 1));
    bytes_[0x30] |= 0x80; // there are new values
  }
  void set(const World &, std::uint8_t at, std::uint8_t value) override {
    if (at != 0x00 && (at < 0x30 || at > 0x37 || at == 0x31)) bytes_[at] = value;
  }
};

class Hmc5883l final : public Registers {
public:
  Hmc5883l() { bytes_[0] = 0x10, bytes_[1] = 0x20, bytes_[2] = 0x03, bytes_[10] = 'H', bytes_[11] = '4', bytes_[12] = '3'; }
  int address(const World &) const override { return 0x1E; }

private:
  void update(const World &w) override {
    if ((bytes_[2] & 2) != 0) return; // it does not measure
    if ((bytes_[2] & 1) != 0) bytes_[2] |= 2; // once
    constexpr double kPerGauss[] = {1370, 1090, 820, 660, 440, 390, 330, 230};
    const double perMicrotesla = kPerGauss[bytes_[1] >> 5] / 100;
    const Vector b = field(w.felt[0]);
    putHighFirst(3, b[0] * perMicrotesla), putHighFirst(5, b[2] * perMicrotesla), putHighFirst(7, b[1] * perMicrotesla); // x, z, y
    bytes_[9] = 1;
  }
  void set(const World &, std::uint8_t at, std::uint8_t value) override {
    if (at <= 2) bytes_[at] = value;
  }
  std::uint8_t after(std::uint8_t at) const override { return static_cast<std::uint8_t>(at == 8 ? 3 : at + 1); }
};

class Bno055 final : public Registers {
public:
  Bno055() { reset(); }
  int address(const World &w) const override { return 0x28 + choice(w, 2); }
  void sense(const World &w) override {
    if (ready_ == kNever) ready_ = w.now + kStart; // it just got its supply
  }
  bool start(const World &w, bool read) override { return w.now >= ready_ && Registers::start(w, read); }

private:
  static constexpr Nanoseconds kStart = 400 * kMillisecond, kRestart = 650 * kMillisecond;
  void reset() {
    bytes_.fill(0);
    bytes_[0x00] = 0xA0, bytes_[0x01] = 0xFB, bytes_[0x02] = 0x32, bytes_[0x03] = 0x0F, bytes_[0x04] = 0x11, bytes_[0x05] = 0x03, bytes_[0x06] = 0x15;
    bytes_[0x34] = 25, bytes_[0x36] = 0x0F, bytes_[0x3B] = 0x80;
  }
  void update(const World &w) override {
    const int mode = bytes_[0x3D] & 0xF;
    if (mode == 0) return; // it only takes settings
    const double heading = std::fmod(w.felt[0], 360), roll = w.felt[1], pitch = w.felt[2];
    const Vector up = tilted({0, 0, kGravity}, roll, pitch), magnet = tilted(field(heading), roll, pitch);
    for (std::size_t i = 0; i < 3; ++i) putLowFirst(0x08 + 2 * i, up[i] * 100), putLowFirst(0x0E + 2 * i, magnet[i] * 16);
    // It finds the errors of its sensors by itself, one after the other.
    const double seconds = static_cast<double>(w.now - since_) * 1e-9;
    const auto level = [seconds](double full) { return static_cast<int>(std::min(3.0, 3 * seconds / full)); };
    bytes_[0x35] = static_cast<std::uint8_t>(level(3) << 6 | level(1) << 4 | level(3) << 2 | level(2));
    if (mode < 8) return; // only the bare sensors
    bytes_[0x39] = 5;
    putLowFirst(0x1A, std::fmod(std::round(heading * 16), 360 * 16)), putLowFirst(0x1C, roll * 16), putLowFirst(0x1E, pitch * 16);
    const double y = -heading * kRadians / 2, r = roll * kRadians / 2, p = pitch * kRadians / 2; // half of each
    const double sy = std::sin(y), cy = std::cos(y), sr = std::sin(r), cr = std::cos(r), sp = std::sin(p), cp = std::cos(p);
    const double quaternion[] = {cr * cp * cy + sr * sp * sy, sr * cp * cy - cr * sp * sy, cr * sp * cy + sr * cp * sy, cr * cp * sy - sr * sp * cy};
    for (std::size_t i = 0; i < 4; ++i) putLowFirst(0x20 + 2 * i, quaternion[i] * 16384);
    for (std::size_t i = 0; i < 3; ++i) putLowFirst(0x2E + 2 * i, up[i] * 100);
  }
  void set(const World &w, std::uint8_t at, std::uint8_t value) override {
    if (at == 0x3F && (value & 0x20) != 0) return reset(), since_ = kNever, void(ready_ = w.now + kRestart);
    if (at == 0x3D && (bytes_[at] & 0xF) == 0 && (value & 0xF) != 0 && since_ == kNever) since_ = w.now;
    if (at == 0x07 || at >= 0x3B) bytes_[at] = value;
  }
  Nanoseconds since_ = kNever, ready_ = kNever; // since when it measures, and when it answers again
};

} // namespace

std::unique_ptr<Device> makeAdxl345(std::uint64_t) { return std::make_unique<Adxl345>(); }
std::unique_ptr<Device> makeHmc5883l(std::uint64_t) { return std::make_unique<Hmc5883l>(); }
std::unique_ptr<Device> makeBno055(std::uint64_t) { return std::make_unique<Bno055>(); }

} // namespace devices
