// SPDX-License-Identifier: GPL-3.0-or-later
// They measure the circuit itself: ADS1115 (voltages), INA219 and INA226 (a current).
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
    if (std::exchange(isPointer_, false)) return pointer_ = place(value), high_ = true, true;
    if (std::exchange(high_, !high_)) return first_ = value, true;
    update(w);
    set(w, pointer_, static_cast<std::uint16_t>(first_ << 8 | value));
    return true;
  }
  std::uint8_t read(const World &) override { return byteOf(words_[pointer_], std::exchange(high_, !high_) ? 8 : 0); }

protected:
  virtual std::size_t place(std::uint8_t number) const { return number & 7; }
  virtual void update(const World &) = 0; // before somebody reads
  virtual void set(const World &, std::size_t, std::uint16_t) = 0;
  std::array<std::uint16_t, 11> words_{};

private:
  std::size_t pointer_ = 0;
  std::uint8_t first_ = 0;
  bool isPointer_ = true, high_ = true;
};

// The gauge of a lithium cell. Pin 0 is the cell, which also supplies it.
class Max17048 final : public Words {
public:
  int address(const World &) const override { return 0x36; }

private:
  std::size_t place(std::uint8_t number) const override { return number == 0x08 ? 8 : number & 7; }
  void update(const World &w) override {
    const double cell = voltsAt(w, 0) - voltsAt(w, 1);
    words_[2] = static_cast<std::uint16_t>(rounded(cell / 78.125e-6, 0, 65535));
    words_[4] = static_cast<std::uint16_t>(rounded(std::clamp((cell - 3.0) / 1.2 * 100, 0.0, 100.0) * 256, 0, 65535));
    words_[8] = 0x0012;
  }
  void set(const World &, std::size_t, std::uint16_t) override {}
};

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

// As the INA219, but finer, and with a wire of its own for the voltage: pin 6 (VBUS).
class Ina226 final : public Words {
public:
  Ina226() { restart(); }
  int address(const World &w) const override { return 0x40 + choice(w, 16); }
  std::string_view trouble(const World &w) const override { return w.volts.size() > 6 && !w.volts[6] ? "VBUS is not connected, so the voltage is always 0. Connect it to the wire whose voltage counts." : ""; }

private:
  static constexpr std::size_t kNobody = 10; // reads as 0
  std::size_t place(std::uint8_t number) const override { return number < 8 ? number : number == 0xFE ? 8 : number == 0xFF ? 9 : kNobody; }
  void restart() {
    words_ = {0x4127, 0, 0, 0, 0, 0, 0, 0, 0x5449, 0x2260, 0};
    due_ = 0;
  }
  bool measures(int what) const { return (words_[0] & what) != 0; } // 1 the shunt, 2 the bus
  Nanoseconds duration() const {
    constexpr int kTimes[] = {140, 204, 332, 588, 1100, 2116, 4156, 8244}, kMeans[] = {1, 4, 16, 64, 128, 256, 512, 1024};
    const auto time = [&](int shift) { return static_cast<Nanoseconds>(kTimes[words_[0] >> shift & 7]) * kMicrosecond; };
    return kMeans[words_[0] >> 9 & 7] * ((measures(1) ? time(3) : 0) + (measures(2) ? time(6) : 0));
  }
  void update(const World &w) override {
    if ((words_[0] & 3) == 0) return;
    if (due_ == 0) due_ = w.now + duration();
    if (w.now < due_) return;
    if (measures(1)) words_[1] = static_cast<std::uint16_t>(rounded((voltsAt(w, 4) - voltsAt(w, 5)) / 2.5e-6, -32768, 32767));
    if (measures(2)) words_[2] = static_cast<std::uint16_t>(rounded(voltsAt(w, 6) / 1.25e-3, 0, 32767));
    const std::int32_t current = rounded(static_cast<double>(static_cast<std::int16_t>(words_[1])) * words_[5] / 2048, -32768, 32767);
    words_[4] = static_cast<std::uint16_t>(current);
    words_[3] = static_cast<std::uint16_t>(rounded(std::abs(static_cast<double>(current)) * words_[2] / 20000, 0, 65535));
    words_[6] |= 8; // ready
    due_ = (words_[0] & 4) != 0 ? due_ + ((w.now - due_) / duration() + 1) * duration() : kNever; // always, or once
  }
  void set(const World &w, std::size_t number, std::uint16_t value) override {
    if (number == 0 && (value & 0x8000) != 0) return restart();
    if (number == 0) words_[0] = value, due_ = w.now + duration(), words_[6] = static_cast<std::uint16_t>(words_[6] & ~8);
    if (number >= 5 && number <= 7) words_[number] = value;
  }
  Nanoseconds due_ = 0;
};

} // namespace

std::unique_ptr<Device> makeIna226(std::uint64_t) { return std::make_unique<Ina226>(); }
std::unique_ptr<Device> makeAds1115(std::uint64_t) { return std::make_unique<Ads1115>(); }
std::unique_ptr<Device> makeMax17048(std::uint64_t) { return std::make_unique<Max17048>(); }
std::unique_ptr<Device> makeIna219(std::uint64_t) { return std::make_unique<Ina219>(); }

} // namespace devices
