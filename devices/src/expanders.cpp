// SPDX-License-Identifier: GPL-3.0-or-later
// More pins and more buses over I2C: PCF8574 and MCP23017 (pins), TCA9548A (a switch
// for I2C) and MPR121 (keys that feel a finger).
#include "kinds.h"

#include <array>
#include <utility>

namespace devices {
namespace {

constexpr std::string_view kHeld = "Its RESET pin is LOW, so the chip does nothing. Leave it open or connect it to HIGH.";

// Each of its pins is LOW, or HIGH so weakly that anything can pull it LOW. So a pin
// that is to be an input has to be set to HIGH.
class Pcf8574 final : public Device {
public:
  static constexpr std::uint32_t kInterrupt = 4, kFirst = 5;
  int address(const World &w) const override { return 0x20 + choice(w, 8); }
  bool write(const World &, std::uint8_t value) override {
    out_ = value;
    seen_ = levels();
    due_ = 0;
    return true;
  }
  std::uint8_t read(const World &) override {
    seen_ = levels();
    due_ = 0;
    return seen_;
  }
  void setLevel(const World &, std::uint32_t pin, bool high) override {
    const auto bit = static_cast<std::uint8_t>(1u << (pin - kFirst));
    in_ = static_cast<std::uint8_t>(high ? in_ | bit : in_ & ~bit);
    due_ = 0;
  }
  Line line(std::uint32_t pin) const override {
    if (pin == kInterrupt) return tells_ ? Line::Low : Line::Released;
    if (pin < kFirst) return Line::Released;
    return (shown_ >> (pin - kFirst) & 1) != 0 ? Line::PulledUp : Line::Low;
  }
  Nanoseconds next() const override { return due_; }
  void proceed(const World &) override {
    shown_ = out_;
    tells_ = levels() != seen_;
    due_ = kNever;
  }

private:
  std::uint8_t levels() const { return static_cast<std::uint8_t>(in_ & out_); } // a pin that it pulls LOW is LOW
  std::uint8_t out_ = 0xFF, shown_ = 0xFF, in_ = 0xFF, seen_ = 0xFF;
  bool tells_ = false;
  Nanoseconds due_ = 0;
};

// Two times eight pins, A and B, with real outputs, inputs with or without a
// resistor, and two pins that tell about changes.
class Mcp23017 final : public Device {
public:
  static constexpr std::uint32_t kReset = 4, kInterrupt = 5, kFirst = 7;
  Mcp23017() { restart(); }
  int address(const World &w) const override { return 0x20 + choice(w, 8); }
  bool start(const World &, bool read) override {
    if (!read) isPointer_ = true;
    return !held_;
  }
  bool write(const World &, std::uint8_t value) override {
    if (std::exchange(isPointer_, false)) return pointer_ = value, true;
    const auto [kind, port] = place();
    if (kind == kSettings) registers_[kSettings][0] = registers_[kSettings][1] = value;
    else if (kind == kPins || kind == kLatch) registers_[kLatch][port] = value;
    else if (kind < kFlags) registers_[kind][port] = value;
    advance();
    due_ = 0;
    return true;
  }
  std::uint8_t read(const World &) override {
    const auto [kind, port] = place();
    if (kind >= kCount) return 0;
    const std::uint8_t value = kind == kPins ? levels(port) : registers_[kind][port];
    if (kind == kPins || kind == kCaught) before_[port] = levels(port), registers_[kFlags][port] = 0, due_ = 0;
    advance();
    return value;
  }
  void setLevel(const World &, std::uint32_t pin, bool high) override {
    if (pin == kReset) {
      held_ = !high;
      if (held_) restart();
    } else {
      const std::size_t port = (pin - kFirst) / 8;
      const auto bit = static_cast<std::uint8_t>(1u << (pin - kFirst) % 8);
      in_[port] = static_cast<std::uint8_t>(high ? in_[port] | bit : in_[port] & ~bit);
      known_[port] |= bit;
    }
    due_ = 0;
  }
  std::string_view trouble(const World &) const override { return held_ ? kHeld : std::string_view(); }
  Line line(std::uint32_t pin) const override {
    if (pin == kInterrupt || pin == kInterrupt + 1) return interrupts_[pin - kInterrupt];
    return pin < kFirst ? Line::Released : lines_[pin - kFirst];
  }
  Nanoseconds next() const override { return due_; }
  void proceed(const World &) override {
    due_ = kNever;
    for (std::size_t port = 0; port < 2; ++port) {
      for (std::size_t i = 0; i < 8; ++i) {
        const auto on = [&](std::size_t kind) { return (registers_[kind][port] >> i & 1) != 0; };
        lines_[8 * port + i] = !on(kInputs) ? on(kLatch) ? Line::High : Line::Low : on(kPulls) ? Line::PulledUp : Line::Released;
      }
      const auto now = levels(port), wanted = registers_[kFixed][port];
      const auto other = static_cast<std::uint8_t>((now ^ registers_[kDefault][port]) & wanted) | static_cast<std::uint8_t>((now ^ before_[port]) & ~wanted);
      const auto flags = static_cast<std::uint8_t>(other & registers_[kWatches][port]);
      if (flags != 0 && registers_[kFlags][port] == 0) registers_[kFlags][port] = flags, registers_[kCaught][port] = now;
      if (registers_[kFlags][port] == 0) before_[port] = now;
    }
    const std::uint8_t settings = registers_[kSettings][0];
    const bool mirror = (settings & 0x40) != 0, open = (settings & 4) != 0, high = (settings & 2) != 0;
    for (std::size_t port = 0; port < 2; ++port) {
      const bool tells = registers_[kFlags][port] != 0 || (mirror && registers_[kFlags][1 - port] != 0);
      interrupts_[port] = open ? tells ? Line::Low : Line::Released : tells == high ? Line::High : Line::Low;
    }
  }

private:
  enum : std::size_t { kInputs, kTurned, kWatches, kDefault, kFixed, kSettings, kPulls, kFlags, kCaught, kPins, kLatch, kCount };
  std::pair<std::size_t, std::size_t> place() const { // the registers of A and B take turns, or stand in two blocks
    const bool blocks = (registers_[kSettings][0] & 0x80) != 0;
    return blocks ? std::pair<std::size_t, std::size_t>(pointer_ & 0xF, pointer_ >> 4 & 1) : std::pair<std::size_t, std::size_t>(pointer_ >> 1, pointer_ & 1);
  }
  void advance() {
    if ((registers_[kSettings][0] & 0x20) == 0) pointer_ = static_cast<std::uint8_t>((pointer_ + 1) % (2 * kCount));
    else if ((registers_[kSettings][0] & 0x80) == 0) pointer_ ^= 1;
  }
  std::uint8_t levels(std::size_t port) const {
    const std::uint8_t inputs = registers_[kInputs][port];
    const auto in = static_cast<std::uint8_t>((in_[port] & known_[port]) | (registers_[kPulls][port] & ~known_[port]));
    return static_cast<std::uint8_t>(((in ^ registers_[kTurned][port]) & inputs) | (registers_[kLatch][port] & ~inputs));
  }
  void restart() {
    registers_ = {};
    registers_[kInputs] = {0xFF, 0xFF};
    isPointer_ = true;
    pointer_ = 0;
    before_ = in_;
    due_ = 0;
  }

  std::array<std::array<std::uint8_t, 2>, kCount> registers_{};
  std::array<std::uint8_t, 2> in_{}, known_{}, before_{}; // known: the pins with a wire
  std::array<Line, 16> lines_{};
  std::array<Line, 2> interrupts_{};
  std::uint8_t pointer_ = 0;
  bool isPointer_ = true, held_ = false;
  Nanoseconds due_ = 0;
};

// The bus goes on to those of its eight ways that a program opens.
class Tca9548a final : public Device {
public:
  int address(const World &w) const override { return 0x70 + choice(w, 8); }
  bool start(const World &, bool) override { return !held_; }
  bool write(const World &, std::uint8_t value) override { return ways_ = value, true; }
  std::uint8_t read(const World &) override { return ways_; }
  void setLevel(const World &, std::uint32_t, bool high) override { // RST
    held_ = !high;
    if (held_) ways_ = 0;
  }
  std::uint32_t openWays() const override { return ways_; }
  std::string_view trouble(const World &) const override { return held_ ? kHeld : std::string_view(); }

private:
  std::uint8_t ways_ = 0;
  bool held_ = false;
};

// Twelve plates. A finger makes the capacity larger, so the number falls.
class Mpr121 final : public Device {
public:
  static constexpr std::uint32_t kInterrupt = 4;
  Mpr121() { restart(); }
  int address(const World &w) const override { return 0x5A + choice(w, 4); }
  bool start(const World &w, bool read) override {
    if (!read) isPointer_ = true;
    look(w);
    return true;
  }
  bool write(const World &w, std::uint8_t value) override {
    if (std::exchange(isPointer_, false)) return pointer_ = value, true;
    if (pointer_ == 0x80 && value == 0x63) restart();
    // While it runs, only the register that stops it can be changed.
    else if (pointer_ >= 0x2B && pointer_ < 0x80 && (electrodes() == 0 || pointer_ == 0x5E)) registers_[pointer_] = value;
    ++pointer_;
    look(w);
    return true;
  }
  std::uint8_t read(const World &) override {
    if (pointer_ <= 1 && tells_) told_ = touched_, due_ = 0;
    return registers_[pointer_++ & 0x7F];
  }
  void sense(const World &w) override { look(w); }
  Line line(std::uint32_t pin) const override { return pin == kInterrupt && tells_ ? Line::Low : Line::Released; }
  Nanoseconds next() const override { return due_; }
  void proceed(const World &) override { tells_ = touched_ != told_, due_ = kNever; }

private:
  static constexpr int kFree = 0xB4, kPressed = 0x78; // its ten bits without the lowest two
  int electrodes() const { return std::min(registers_[0x5E] & 0xF, 12); }
  void restart() {
    registers_ = {};
    registers_[0x5C] = 0x10, registers_[0x5D] = 0x24;
    isPointer_ = true;
  }
  void look(const World &w) {
    const int finger = w.felt.empty() ? 0 : rounded(w.felt[0], 0, 12); // 1 for the first plate
    int touched = 0;
    for (int i = 0; i < 12; ++i) {
      const auto at = static_cast<std::size_t>(i);
      const bool runs = i < electrodes();
      const int number = !runs ? 0 : finger == i + 1 ? kPressed : kFree;
      registers_[4 + 2 * at] = byteOf(number << 2, 0), registers_[5 + 2 * at] = byteOf(number << 2, 8);
      registers_[0x1E + at] = static_cast<std::uint8_t>(runs ? kFree : 0);
      const int border = registers_[0x41 + 2 * at];
      if (runs && kFree - number > border) touched |= 1 << i;
    }
    registers_[0] = byteOf(touched, 0), registers_[1] = byteOf(touched, 8);
    if (touched != std::exchange(touched_, touched)) due_ = 0;
  }

  std::array<std::uint8_t, 128> registers_{};
  std::uint8_t pointer_ = 0;
  bool isPointer_ = true, tells_ = false;
  int touched_ = 0, told_ = 0;
  Nanoseconds due_ = kNever;
};

} // namespace

std::unique_ptr<Device> makePcf8574(std::uint64_t) { return std::make_unique<Pcf8574>(); }
std::unique_ptr<Device> makeMcp23017(std::uint64_t) { return std::make_unique<Mcp23017>(); }
std::unique_ptr<Device> makeTca9548a(std::uint64_t) { return std::make_unique<Tca9548a>(); }
std::unique_ptr<Device> makeMpr121(std::uint64_t) { return std::make_unique<Mpr121>(); }

} // namespace devices
