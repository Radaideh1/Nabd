// SPDX-License-Identifier: GPL-3.0-or-later
// DS18B20: a thermometer on a 1-Wire bus. The program begins every bit by pulling
// the wire LOW; how long it stays LOW is the bit. Several of them can share a wire,
// because each has a number of its own.
#include "kinds.h"

#include <array>
#include <utility>
#include <vector>

namespace devices {
namespace {

std::uint8_t checksum(std::span<const std::uint8_t> bytes) {
  std::uint8_t crc = 0;
  for (std::uint8_t b : bytes)
    for (int i = 0; i < 8; ++i, b = static_cast<std::uint8_t>(b >> 1)) crc = static_cast<std::uint8_t>(((crc ^ b) & 1) != 0 ? crc >> 1 ^ 0x8C : crc >> 1);
  return crc;
}

class Ds18b20 final : public Device {
public:
  explicit Ds18b20(std::uint64_t serial) {
    number_[0] = 0x28;
    for (int i = 0; i < 6; ++i) number_[static_cast<std::size_t>(i) + 1] = static_cast<std::uint8_t>(serial >> 8 * i & 0xFF);
    number_[7] = checksum(std::span(number_).first(7));
  }

  Line line(std::uint32_t pin) const override { return pin == kData && pulls_ ? Line::Low : Line::Released; }
  Nanoseconds next() const override { return next_; }

  void setLevel(const World &w, std::uint32_t, bool high) override {
    if (high == level_) return;
    level_ = high;
    if (high) {
      if (!pulls_ && w.now - since_ >= 400 * kMicrosecond) { // a reset: it says that it is there
        state_ = State::Rom;
        clearInput();
        plan(Action::Pull, w.now + 30 * kMicrosecond, 120 * kMicrosecond);
      }
      return;
    }
    since_ = w.now;
    if (pulls_ || action_ != Action::None || state_ == State::Idle) return;
    if (!sends()) return plan(Action::Sample, w.now + 30 * kMicrosecond, 0);
    if (!nextBit(w)) plan(Action::Pull, w.now + kMicrosecond, 30 * kMicrosecond);
  }

  void proceed(const World &w) override {
    const Action action = std::exchange(action_, Action::None);
    next_ = kNever;
    if (action == Action::Pull) {
      pulls_ = true;
      plan(Action::Release, w.now + length_, 0);
    } else if (action == Action::Release) {
      pulls_ = false;
    } else {
      take(w, level_);
    }
  }

private:
  static constexpr std::uint32_t kData = 1;
  enum class Action : std::uint8_t { None, Pull, Release, Sample };
  enum class State : std::uint8_t { Idle, Rom, Match, Search, Function, Settings, Send, Converts };

  void plan(Action action, Nanoseconds at, Nanoseconds length) { action_ = action, next_ = at, length_ = length; }
  void clearInput() { input_ = 0, bits_ = 0; }
  bool sends() const { return state_ == State::Send || state_ == State::Converts || (state_ == State::Search && bits_ % 3 != 2); }
  bool bitOfNumber(int i) const { return (number_[static_cast<std::size_t>(i) / 8] >> i % 8 & 1) != 0; }

  bool nextBit(const World &w) {
    if (state_ == State::Converts) return w.now >= ready_;
    if (state_ == State::Search) {
      const bool bit = bitOfNumber(bits_ / 3);
      return bits_++ % 3 == 0 ? bit : !bit;
    }
    const auto at = static_cast<std::size_t>(sent_);
    if (at >= 8 * answer_.size()) return true;
    ++sent_;
    return (answer_[at / 8] >> at % 8 & 1) != 0;
  }

  void take(const World &w, bool bit) {
    if (state_ == State::Search) { // the program chose a bit: those with another one drop out
      if (bit != bitOfNumber(bits_ / 3)) state_ = State::Idle;
      else if (++bits_ == 3 * 64) state_ = State::Function, clearInput();
      return;
    }
    if (state_ == State::Match) {
      if (bit != bitOfNumber(bits_)) state_ = State::Idle;
      else if (++bits_ == 64) state_ = State::Function, clearInput();
      return;
    }
    if (bit) input_ |= 1u << bits_;
    if (++bits_ % 8 != 0) return;
    if (state_ == State::Settings) {
      if (bits_ < 24) return;
      high_ = static_cast<std::uint8_t>(input_ & 0xFF), low_ = static_cast<std::uint8_t>(input_ >> 8 & 0xFF);
      settings_ = static_cast<std::uint8_t>((input_ >> 16 & 0x60) | 0x1F);
      state_ = State::Idle;
      return;
    }
    const std::uint32_t command = input_;
    clearInput();
    if (state_ == State::Rom) {
      state_ = command == 0xCC ? State::Function : command == 0x55 ? State::Match : command == 0xF0 ? State::Search : State::Idle;
      if (command == 0x33) send({number_.begin(), number_.end()});
    } else if (command == 0x44) {
      const int left = 3 - (settings_ >> 5 & 3); // bits that are left out
      temperature_ = rounded(w.felt[0] * 16, -880, 2000) / (1 << left) * (1 << left);
      ready_ = w.now + (750 * kMillisecond >> left);
      isReady_ = false;
      state_ = State::Converts;
    } else if (command == 0xBE) {
      if (!isReady_ && w.now >= ready_) isReady_ = true, shown_ = temperature_;
      std::vector<std::uint8_t> all{byteOf(shown_, 0), byteOf(shown_, 8), high_, low_, settings_, 0xFF, 0x0C, 0x10};
      all.push_back(checksum(all));
      send(std::move(all));
    } else if (command == 0x4E) {
      state_ = State::Settings;
    } else if (command == 0xB4) {
      send({0xFF}); // it has a supply of its own
    } else {
      state_ = State::Idle;
    }
  }
  void send(std::vector<std::uint8_t> bytes) { state_ = State::Send, answer_ = std::move(bytes), sent_ = 0; }

  std::array<std::uint8_t, 8> number_{};
  bool level_ = true, pulls_ = false;
  Nanoseconds since_ = 0, next_ = kNever, length_ = 0;
  Action action_ = Action::None;
  State state_ = State::Idle;
  std::uint32_t input_ = 0;
  int bits_ = 0, sent_ = 0;
  std::vector<std::uint8_t> answer_;

  std::int32_t temperature_ = 0, shown_ = 0x0550; // 85 degrees until the first measurement
  Nanoseconds ready_ = 0;
  bool isReady_ = true;
  std::uint8_t high_ = 0x4B, low_ = 0x46, settings_ = 0x7F;
};

} // namespace

std::unique_ptr<Device> makeDs18b20(std::uint64_t serial) { return std::make_unique<Ds18b20>(serial); }

} // namespace devices
