// SPDX-License-Identifier: GPL-3.0-or-later
// They measure the circuit itself: ADS1115 (voltages) and INA219 (a current).
#include "kinds.h"

#include <array>
#include <utility>

namespace devices {
namespace {

// Registers of 16 bits, the high byte first.
class Words : public Device {
public:
  bool start(const World &w, bool read) override {
    if (!read) return isPointer_ = true, true;
    high_ = true;
    update(w);
    return true;
  }
  bool write(const World &w, std::uint8_t value) override {
    if (std::exchange(isPointer_, false)) return pointer_ = value & 7, high_ = true, true;
    if (std::exchange(high_, !high_)) return first_ = value, true;
    update(w);
    set(w, pointer_, static_cast<std::uint16_t>(first_ << 8 | value));
    return true;
  }
  std::uint8_t read(const World &) override { return byteOf(words_[pointer_], std::exchange(high_, !high_) ? 8 : 0); }

protected:
  virtual void update(const World &) = 0; // before somebody reads
  virtual void set(const World &, std::size_t, std::uint16_t) = 0;
  std::array<std::uint16_t, 8> words_{};

private:
  std::size_t pointer_ = 0;
  std::uint8_t first_ = 0;
  bool isPointer_ = true, high_ = true;
};

double voltsAt(const World &w, std::size_t pin) { return pin < w.volts.size() ? w.volts[pin].value_or(0) : 0; }

// Pins 4 to 7 are its inputs.
class Ads1115 final : public Words {
public:
  Ads1115() { words_[1] = 0x8583, words_[2] = 0x8000, words_[3] = 0x7FFF; }
  int address(const World &w) const override { return 0x48 + choice(w, 4); }

private:
  bool once() const { return (words_[1] & 0x0100) != 0; }
  Nanoseconds duration() const {
    constexpr int kRates[] = {8, 16, 32, 64, 128, 250, 475, 860};
    return kSecond / kRates[words_[1] >> 5 & 7] + 25 * kMicrosecond;
  }
  void update(const World &w) override {
    if (ready_ == kNever || w.now < ready_) return;
    constexpr double kRanges[] = {6.144, 4.096, 2.048, 1.024, 0.512, 0.256, 0.256, 0.256};
    constexpr std::pair<std::size_t, std::size_t> kPairs[] = {{4, 5}, {4, 7}, {5, 7}, {6, 7}};
    const int input = words_[1] >> 12 & 7;
    const double volts = input < 4 ? voltsAt(w, kPairs[input].first) - voltsAt(w, kPairs[input].second) : voltsAt(w, static_cast<std::size_t>(input));
    words_[0] = static_cast<std::uint16_t>(rounded(volts / kRanges[words_[1] >> 9 & 7] * 32768, -32768, 32767));
    if (once()) ready_ = kNever, words_[1] |= 0x8000;
  }
  void set(const World &w, std::size_t number, std::uint16_t value) override {
    if (number == 2 || number == 3) words_[number] = value;
    if (number != 1) return;
    const bool begins = (value & 0x8000) != 0 || (value & 0x0100) == 0;
    words_[1] = value;
    if (begins) ready_ = w.now + duration(), words_[1] &= 0x7FFF;
    else words_[1] |= 0x8000;
  }
  Nanoseconds ready_ = kNever;
};

// The current goes from pin 4 (V+) over 0.1 ohms to pin 5 (V-).
class Ina219 final : public Words {
public:
  Ina219() { words_[0] = 0x399F; }
  int address(const World &w) const override {
    constexpr int kAddresses[] = {0x40, 0x41, 0x44, 0x45};
    return kAddresses[choice(w, 4)];
  }

private:
  void update(const World &w) override {
    if ((words_[0] & 7) == 0) return; // switched off
    const double most = 4000 << (words_[0] >> 11 & 3); // steps of 10 uV
    const std::int32_t shunt = rounded((voltsAt(w, 4) - voltsAt(w, 5)) / 10e-6, -most, most);
    const std::int32_t bus = rounded(voltsAt(w, 5) / 4e-3, 0, (words_[0] & 0x2000) != 0 ? 8000 : 4000);
    const std::int32_t current = rounded(static_cast<double>(shunt) * words_[5] / 4096, -32768, 32767);
    words_[1] = static_cast<std::uint16_t>(shunt);
    words_[2] = static_cast<std::uint16_t>(bus << 3 | 2);
    words_[4] = static_cast<std::uint16_t>(current);
    words_[3] = static_cast<std::uint16_t>(rounded(std::abs(static_cast<double>(current)) * bus / 5000, 0, 65535));
  }
  void set(const World &, std::size_t number, std::uint16_t value) override {
    if (number == 0) words_[0] = (value & 0x8000) != 0 ? 0x399F : value;
    if (number == 0 && (value & 0x8000) != 0) words_[5] = 0;
    if (number == 5) words_[5] = value & 0xFFFE;
  }
};

} // namespace

std::unique_ptr<Device> makeAds1115(std::uint64_t) { return std::make_unique<Ads1115>(); }
std::unique_ptr<Device> makeIna219(std::uint64_t) { return std::make_unique<Ina219>(); }

} // namespace devices
