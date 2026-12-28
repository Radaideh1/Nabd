// SPDX-License-Identifier: GPL-3.0-or-later
// DHT11 and DHT22. The program pulls the wire LOW for a while, then the sensor
// sends 40 bits: each is HIGH for a short (0) or a long (1) time.
#include "kinds.h"

#include <array>
#include <vector>

namespace devices {
namespace {

template <bool Fine> class Dht final : public Device {
public:
  Line line(std::uint32_t pin) const override { return pin == kData && pulls_ ? Line::Low : Line::Released; }

  void setLevel(const World &w, std::uint32_t, bool high) override {
    if (!times_.empty() || high == level_) return;
    level_ = high;
    if (!high) {
      since_ = w.now;
      return;
    }
    if (w.now - since_ < (Fine ? 800 * kMicrosecond : 15 * kMillisecond)) return;
    measure(w);
    // When it changes the wire: down and up again, one after the other.
    Nanoseconds at = w.now;
    const auto add = [&](int microseconds) { times_.push_back(at += microseconds * kMicrosecond); };
    add(30), add(80), add(80); // here the first bit begins
    for (const std::uint8_t byte : bytes_)
      for (int bit = 7; bit >= 0; --bit) add(50), add((byte >> bit & 1) != 0 ? 70 : 26);
    add(50);
    done_ = 0;
  }
  Nanoseconds next() const override { return done_ < times_.size() ? times_[done_] : kNever; }
  void proceed(const World &) override {
    pulls_ = !pulls_;
    if (++done_ < times_.size()) return;
    times_.clear();
    done_ = 0;
    pulls_ = false;
    level_ = true;
  }

private:
  static constexpr std::uint32_t kData = 1;
  void measure(const World &w) {
    // Sooner than this it tells the old values again.
    if (measured_ && w.now - *measured_ < (Fine ? 2 : 1) * kSecond) return;
    measured_ = w.now;
    if constexpr (Fine) {
      const std::int32_t h = rounded(w.felt[1] * 10, 0, 1000), t = rounded(std::abs(w.felt[0]) * 10, 0, 1250);
      bytes_ = {byteOf(h, 8), byteOf(h, 0), static_cast<std::uint8_t>(byteOf(t, 8) | (w.felt[0] < 0 ? 0x80 : 0)), byteOf(t, 0)};
    } else {
      bytes_ = {byteOf(rounded(w.felt[1], 0, 100), 0), 0, byteOf(rounded(w.felt[0], 0, 60), 0), 0};
    }
    bytes_[4] = static_cast<std::uint8_t>(bytes_[0] + bytes_[1] + bytes_[2] + bytes_[3]);
  }
  bool level_ = true, pulls_ = false;
  Nanoseconds since_ = 0;
  std::optional<Nanoseconds> measured_;
  std::array<std::uint8_t, 5> bytes_{};
  std::vector<Nanoseconds> times_;
  std::size_t done_ = 0;
};

} // namespace

std::unique_ptr<Device> makeDht11(std::uint64_t) { return std::make_unique<Dht<false>>(); }
std::unique_ptr<Device> makeDht22(std::uint64_t) { return std::make_unique<Dht<true>>(); }

} // namespace devices
