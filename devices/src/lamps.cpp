// SPDX-License-Identifier: GPL-3.0-or-later
// Digits, dots and strips made of LEDs: TM1637, MAX7219 and WS2812B.
#include "spi.h"

#include <utility>

namespace devices {
namespace {

// --- TM1637 with four digits and a colon: CLK, DIO, VCC and GND ---

// Two wires that look like I2C, but the lowest bit comes first and nobody has an address.
class Tm1637 final : public Device {
public:
  Line line(std::uint32_t pin) const override { return pin == kData && pulls_ ? Line::Low : Line::Released; }
  Nanoseconds next() const override { return due_; }
  void proceed(const World &) override { pulls_ = wants_, due_ = kNever; }
  void setLevel(const World &w, std::uint32_t pin, bool high) override {
    if (pin == kData) {
      if (high == std::exchange(data_, high) || !clock_ || wants_ || pulls_) return;
      bits_ = -1, count_ = 0;                    // both a start and a stop begin anew
      if (!high) bits_ = 0;                      // LOW while CLK is HIGH: a start
    } else if (pin == kClock && high != std::exchange(clock_, high) && bits_ >= 0) {
      if (high && bits_ < 8) {
        byte_ = static_cast<std::uint8_t>(byte_ >> 1 | (data_ ? 0x80 : 0));
        ++bits_;
      } else if (!high && bits_ == 8) {
        bits_ = 9; // it says that it has them, during the next pulse
        want(w, true);
        take(byte_);
      } else if (!high && bits_ == 9) {
        bits_ = 0;
        want(w, false);
      }
    }
  }
  std::optional<Picture> picture(const World &) const override {
    static constexpr double kDuty[] = {1, 2, 4, 10, 11, 12, 13, 14}; // sixteenths
    Picture p{.width = 4, .height = 1, .dots = std::vector<std::uint8_t>(4), .on = 0.35 + 0.65 * kDuty[level_] / 14, .kind = Picture::Kind::Segments};
    if (on_) std::copy_n(memory_.begin(), 4, p.dots.begin());
    return p;
  }

private:
  static constexpr std::uint32_t kClock = 0, kData = 1;
  void want(const World &w, bool pulls) { wants_ = pulls, due_ = w.now + 100; }
  void take(std::uint8_t byte) {
    if (count_++ > 0) {
      if (!isPlace_) return;
      if (place_ < memory_.size()) memory_[place_] = byte;
      if (!stays_) ++place_;
      return;
    }
    isPlace_ = (byte & 0xC0) == 0xC0;
    if (isPlace_) place_ = byte & 0x0F;
    else if ((byte & 0xC0) == 0x80) on_ = (byte & 8) != 0, level_ = byte & 7;
    else if ((byte & 0xC0) == 0x40) stays_ = (byte & 4) != 0;
  }

  std::array<std::uint8_t, 6> memory_{};
  bool clock_ = true, data_ = true, wants_ = false, pulls_ = false, isPlace_ = false, stays_ = false, on_ = false;
  int bits_ = -1, count_ = 0; // of this byte, -1 before a start; bytes since then
  std::uint8_t byte_ = 0, level_ = 0;
  std::size_t place_ = 0;
  Nanoseconds due_ = kNever;
};

// --- MAX7219 with 8 x 8 dots or eight digits, also several in a row: VCC, GND, DIN, CS and CLK ---

enum class Shows { Dots, Digits };
template <int Chips, Shows What> class Max7219 final : public SpiBytes {
public:
  Max7219() : SpiBytes({4, 2, kNoPin, 3}) {}
  double fastest(const World &) const override { return 10e6; }

  std::optional<Picture> picture(const World &) const override {
    const Chip &first = chips_[0];
    const double clear = 0.35 + 0.65 * (first.registers[kLevel] & 15) / 15;
    if constexpr (What == Shows::Digits) {
      Picture p{.width = 8, .height = 1, .dots = std::vector<std::uint8_t>(8), .on = clear, .kind = Picture::Kind::Segments};
      for (int digit = 0; digit < 8; ++digit) p.dots[static_cast<std::size_t>(7 - digit)] = segments(first, digit); // the first one is on the right
      return p;
    } else {
      Picture p{.width = 8 * Chips, .height = 8, .dots = std::vector<std::uint8_t>(static_cast<std::size_t>(64 * Chips)), .on = clear};
      for (int chip = 0; chip < Chips; ++chip) // the one next to the wires is on the right
        for (int row = 0; row < 8; ++row)
          for (int x = 0; x < 8; ++x) p.dots[static_cast<std::size_t>(row * 8 * Chips + (Chips - 1 - chip) * 8 + x)] = raw(chips_[static_cast<std::size_t>(chip)], row) >> (7 - x) & 1;
      return p;
    }
  }

private:
  static constexpr std::size_t kDecode = 9, kLevel = 10, kLast = 11, kOn = 12, kTest = 15;
  struct Chip {
    std::array<std::uint8_t, 16> registers{}; // it starts switched off
  };
  // What one of its eight rows gives out, with DP, A, B ... G from the highest bit on.
  static std::uint8_t raw(const Chip &c, int row) {
    if ((c.registers[kTest] & 1) != 0) return 0xFF;
    if ((c.registers[kOn] & 1) == 0 || row > (c.registers[kLast] & 7)) return 0;
    const std::uint8_t value = c.registers[static_cast<std::size_t>(row + 1)];
    if ((c.registers[kDecode] >> row & 1) == 0) return value;
    static constexpr std::uint8_t kCodes[] = {0x7E, 0x30, 0x6D, 0x79, 0x33, 0x5B, 0x5F, 0x70, 0x7F, 0x7B, 0x01, 0x4F, 0x37, 0x0E, 0x67, 0x00}; // 0 to 9 - E H L P
    return static_cast<std::uint8_t>(kCodes[value & 15] | (value & 0x80));
  }
  static std::uint8_t segments(const Chip &c, int digit) {
    const std::uint8_t value = raw(c, digit);
    std::uint8_t turned = value & 0x80;
    for (int i = 0; i < 7; ++i) turned = static_cast<std::uint8_t>(turned | (value >> (6 - i) & 1) << i);
    return turned;
  }

  void begin(const World &) override {}
  std::uint8_t take(const World &, std::uint8_t byte) override {
    std::copy_backward(shifted_.begin(), shifted_.end() - 1, shifted_.end());
    shifted_[0] = byte;
    return 0xFF;
  }
  // CS goes HIGH: each chip takes the two bytes that it has now.
  void release(const World &) override {
    for (std::size_t i = 0; i < chips_.size(); ++i) {
      const std::size_t place = shifted_[2 * i + 1] & 15;
      if (place != 0) chips_[i].registers[place] = shifted_[2 * i];
    }
  }
  std::array<Chip, Chips> chips_{};
  std::array<std::uint8_t, 2 * Chips> shifted_{}; // the last byte first
};

// --- WS2812B behind each other: 5V, GND, DIN and DOUT ---

template <std::size_t Count> class Ws2812 final : public Device {
public:
  Line line(std::uint32_t pin) const override { return pin == 3 ? Line::Low : Line::Released; }
  // A LED takes the first three bytes: green, red, blue. Those without new ones stay.
  std::size_t lights(const World &, std::span<const std::uint8_t> bytes) override {
    const std::size_t taken = std::min(bytes.size(), 3 * Count);
    for (std::size_t i = 0; i + 2 < taken; i += 3) colours_[i / 3] = static_cast<std::uint32_t>(bytes[i + 1]) << 16 | static_cast<std::uint32_t>(bytes[i]) << 8 | bytes[i + 2];
    isTold_ = isTold_ || taken >= 3;
    return taken;
  }
  std::optional<Picture> picture(const World &) const override {
    return Picture{.width = static_cast<int>(Count), .height = 1, .lit = true, .kind = Picture::Kind::Colours, .colours = {colours_.begin(), colours_.end()}};
  }
  // 1 mA for each chip, and 20 mA for each colour that is fully on.
  double amperes(std::uint32_t pin) const override {
    if (pin != 0) return 0;
    std::uint32_t sum = 0;
    for (const std::uint32_t c : colours_) sum += (c >> 16) + (c >> 8 & 0xFF) + (c & 0xFF);
    return 0.001 * static_cast<double>(Count) + 0.02 * sum / 255;
  }
  std::string_view trouble(const World &) const override { return isTold_ ? "" : "No colours have come to DIN yet."; }

private:
  std::array<std::uint32_t, Count> colours_{}; // dark after the supply came
  bool isTold_ = false;
};

} // namespace

std::unique_ptr<Device> makeStrip(std::uint64_t) { return std::make_unique<Ws2812<8>>(); }
std::unique_ptr<Device> makeRing(std::uint64_t) { return std::make_unique<Ws2812<16>>(); }
std::unique_ptr<Device> makeTm1637(std::uint64_t) { return std::make_unique<Tm1637>(); }
std::unique_ptr<Device> makeMatrix(std::uint64_t) { return std::make_unique<Max7219<1, Shows::Dots>>(); }
std::unique_ptr<Device> makeFourMatrices(std::uint64_t) { return std::make_unique<Max7219<4, Shows::Dots>>(); }
std::unique_ptr<Device> makeEightDigits(std::uint64_t) { return std::make_unique<Max7219<1, Shows::Digits>>(); }

} // namespace devices
