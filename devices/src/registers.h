// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kinds.h"

#include <array>
#include <utility>

namespace devices {

// A chip on I2C with registers of one byte. The first byte of a message chooses one of
// them; what follows is written there and behind it, or read from there.
class Registers : public Device {
public:
  bool start(const World &w, bool read) override {
    if (!read) return isPlace_ = true, true;
    update(w);
    return true;
  }
  bool write(const World &w, std::uint8_t value) override {
    if (std::exchange(isPlace_, false)) return place_ = value, true;
    const std::uint8_t at = place_;
    place_ = after(at);
    set(w, at, value);
    return true;
  }
  std::uint8_t read(const World &) override { return bytes_[std::exchange(place_, after(place_))]; }

protected:
  virtual void update(const World &) {} // before somebody reads
  virtual void set(const World &, std::uint8_t at, std::uint8_t value) { bytes_[at] = value; }
  virtual std::uint8_t after(std::uint8_t at) const { return static_cast<std::uint8_t>(at + 1); }
  // Two of them hold a number with a sign, one that does not fit stays at its limit.
  void putHighFirst(std::size_t at, double v) {
    const std::int32_t raw = rounded(v, -32768, 32767);
    bytes_[at] = byteOf(raw, 8), bytes_[at + 1] = byteOf(raw, 0);
  }
  void putLowFirst(std::size_t at, double v) {
    const std::int32_t raw = rounded(v, -32768, 32767);
    bytes_[at] = byteOf(raw, 0), bytes_[at + 1] = byteOf(raw, 8);
  }
  std::array<std::uint8_t, 256> bytes_{};

private:
  std::uint8_t place_ = 0;
  bool isPlace_ = true;
};

} // namespace devices
