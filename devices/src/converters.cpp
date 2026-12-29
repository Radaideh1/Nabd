// SPDX-License-Identifier: GPL-3.0-or-later
// Between voltages and numbers: MCP3008 (eight inputs, SPI), MAX6675 (a
// thermocouple, SPI) and MCP4725 (an output, I2C).
#include "spi.h"

#include <array>
#include <vector>

namespace devices {
namespace {

// CH0 to CH7 at pins 0 to 7, the other side from top to bottom: VDD, VREF, AGND,
// CLK, DOUT, DIN, CS, DGND.
class Mcp3008 final : public SpiDevice {
public:
  static constexpr std::uint32_t kSupply = 8, kReference = 9;
  static constexpr DeviceType::Spi kPins{11, 13, 12, 14};
  Mcp3008() : SpiDevice(kPins) {}

  double fastest(const World &w) const override { // 1.35 MHz with 2.7 V, 3.6 MHz with 5 V
    return std::clamp(1.35e6 + (voltsAt(w, kSupply) - 2.7) / 2.3 * 2.25e6, 1.35e6, 3.6e6);
  }
  std::string_view trouble(const World &w) const override {
    return voltsAt(w, kReference) < 0.25 ? "VREF has no voltage. It is the highest one that the chip can measure: connect it to its supply." : "";
  }

private:
  void select(const World &) override { clocks_ = -1, input_ = 0, out_ = false; }
  // A 1 begins. Then come the kind and the number of the input, and one clock to measure.
  void rise(const World &w, bool in) override {
    if (clocks_ < 0 && !in) return;
    ++clocks_;
    if (clocks_ >= 1 && clocks_ <= 4) input_ = input_ << 1 | (in ? 1 : 0);
    if (clocks_ == 5) value_ = measured(w);
  }
  void fall(const World &) override { // 0, the ten bits, and the same bits again from the lowest one on
    if (clocks_ < 5) return;
    const int bit = clocks_ <= 15 ? 15 - clocks_ : clocks_ - 15;
    out_ = clocks_ != 5 && bit < 10 && (value_ >> bit & 1) != 0;
  }
  int measured(const World &w) const {
    const auto number = static_cast<std::size_t>(input_ & 7);
    const double reference = voltsAt(w, kReference);
    if (reference < 0.25) return 0;
    const double volts = (input_ & 8) != 0 ? voltsAt(w, number) : voltsAt(w, number) - voltsAt(w, number ^ 1);
    return rounded(volts / reference * 1024, 0, 1023);
  }

  int clocks_ = -1; // since the 1
  int input_ = 0, value_ = 0;
};

// It measures all the time while CS is HIGH. That takes 0.22 seconds; a program that
// asks more often always gets the old number.
class Max6675 final : public SpiDevice {
public:
  static constexpr DeviceType::Spi kPins{2, DeviceType::kNone, 4, 3, 0b0011};
  Max6675() : SpiDevice(kPins) {}
  double fastest(const World &) const override { return 4.3e6; }

private:
  void select(const World &w) override {
    if (w.now - since_ >= 220 * kMillisecond) value_ = rounded(w.felt[0] / 0.25, 0, 4095);
    word_ = static_cast<std::uint32_t>(value_) << 3;
    left_ = 15, isTaken_ = false;
    out_ = false;
  }
  void release(const World &w) override { since_ = w.now; }
  void rise(const World &, bool) override { isTaken_ = true; }
  void fall(const World &) override { // the first one does not count if the clock rested at HIGH
    if (!isTaken_) return;
    if (left_ > 0) --left_;
    out_ = (word_ >> left_ & 1) != 0;
  }

  int value_ = 0, left_ = 0;
  bool isTaken_ = false; // the bit that it shows
  std::uint32_t word_ = 0;
  Nanoseconds since_ = 0;
};

// 4096 steps between 0 V and its supply. It can keep one of them for the next start.
class Mcp4725 final : public Device {
public:
  static constexpr std::uint32_t kOut = 4;
  int address(const World &w) const override { return 0x60 + choice(w, 8); }
  bool start(const World &, bool) override { return at_ = 0, true; }
  bool write(const World &w, std::uint8_t byte) override {
    if (at_ == 0) command_ = byte;
    const int kind = command_ >> 5;
    if (kind <= 1) { // the short form: two bytes
      if (at_ == 1) set(command_ >> 4 & 3, (command_ & 0xF) << 8 | byte);
      at_ = at_ == 1 ? 0 : 1;
      return true;
    }
    if (at_ == 1) high_ = byte;
    if (at_ == 2) {
      set(command_ >> 1 & 3, high_ << 4 | byte >> 4);
      if (kind == 3) stored_ = value_, busy_ = w.now + 25 * kMillisecond;
    }
    at_ = at_ == 2 ? 1 : at_ + 1;
    return true;
  }
  std::uint8_t read(const World &w) override {
    const std::array<std::uint8_t, 5> all{static_cast<std::uint8_t>((w.now >= busy_ ? 0x80 : 0) | 0x40 | off_ << 1), byteOf(value_, 4), static_cast<std::uint8_t>(value_ << 4 & 0xF0), byteOf(stored_, 8), byteOf(stored_, 0)};
    return at_ < all.size() ? all[at_++] : 0xFF;
  }
  void sense(const World &w) override { supply_ = voltsAt(w, 0); }
  std::optional<double> output(std::uint32_t pin) const override { return pin == kOut && shownOff_ == 0 ? std::optional(shown_) : std::nullopt; }
  Nanoseconds next() const override { return due_; }
  void proceed(const World &) override {
    shown_ = supply_ * value_ / 4096, shownOff_ = off_;
    due_ = kNever;
  }

private:
  void set(int off, int value) { off_ = off, value_ = value, due_ = 0; }
  std::size_t at_ = 0;
  int command_ = 0, high_ = 0, value_ = 2048, stored_ = 2048, off_ = 0; // in the middle, as it leaves the factory
  double supply_ = 0, shown_ = 0;
  int shownOff_ = 0;
  Nanoseconds due_ = 0, busy_ = 0;
};

} // namespace

std::unique_ptr<Device> makeMcp3008(std::uint64_t) { return std::make_unique<Mcp3008>(); }
std::unique_ptr<Device> makeMax6675(std::uint64_t) { return std::make_unique<Max6675>(); }
std::unique_ptr<Device> makeMcp4725(std::uint64_t) { return std::make_unique<Mcp4725>(); }

} // namespace devices
