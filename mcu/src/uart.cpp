// SPDX-License-Identifier: GPL-3.0-or-later
#include "uart.h"

#include <bit>
#include <cmath>
#include <utility>

namespace mcu {
namespace {

// Another board can be a little behind in time, and its last level would come too
// late. So a byte counts as received only some time after its last bit.
constexpr Nanoseconds kPatience = 6'000;

} // namespace

void Uart::open(double baud, std::uint32_t form, bool level) {
  const std::size_t size = most;
  *this = Uart();
  most = size;
  bit_ = 1e9 / baud;
  data_ = 5 + static_cast<int>(form >> 2 & 3);
  parity_ = (form & 2) != 0, odd_ = (form & 1) != 0;
  stops_ = (form >> 4 & 3) == 3 ? 2 : 1;
  level_ = level;
}

Nanoseconds Uart::time(double bits) const { return static_cast<Nanoseconds>(std::llround(bits * bit_)); }

Nanoseconds Uart::emptyAt() const {
  if (sendAt_ == kNever) return 0;
  return begun_ + time(static_cast<double>(bits_) * static_cast<double>(waiting_.size() + 1));
}

void Uart::send(std::uint8_t byte, Nanoseconds now) {
  waiting_ += static_cast<char>(byte);
  if (sendAt_ == kNever) begin(now);
}

void Uart::begin(Nanoseconds at) {
  if (waiting_.empty()) return void(sendAt_ = kNever);
  const auto byte = static_cast<std::uint8_t>(waiting_[0] & ((1 << data_) - 1));
  waiting_.erase(0, 1);
  frame_ = std::uint32_t{byte} << 1; // the first bit is 0
  bits_ = 1 + data_;
  if (parity_) frame_ |= ((std::popcount(byte) & 1) != 0) != odd_ ? 1u << bits_ : 0u, ++bits_;
  for (int i = 0; i < stops_; ++i) frame_ |= 1u << bits_, ++bits_;
  begun_ = at;
  sent_ = 0;
  events.push_back({Event::Kind::Sends, byte, at, at + time(bits_)});
  step();
}

// Sets the level of this bit and looks for the next one that is different.
void Uart::step() {
  high_ = (frame_ >> sent_ & 1) != 0;
  do ++sent_;
  while (sent_ < bits_ && ((frame_ >> sent_ & 1) != 0) == high_);
  sendAt_ = begun_ + time(sent_);
}

void Uart::wire(bool high, Nanoseconds at) {
  if (high == level_) return;
  take(at);
  if (changed_ >= 0 && !toldShort_ && static_cast<double>(at - changed_) < 0.6 * bit_) {
    toldShort_ = true;
    events.push_back({Event::Kind::Short, 0, changed_, at});
  }
  changed_ = at;
  level_ = high;
  if (!high && taken_ < 0) taken_ = 0, got_ = 0, start_ = at;
  takeAt_ = taken_ < 0 ? kNever : start_ + time(1.5 + data_ + (parity_ ? 1 : 0)) + kPatience;
}

// Reads the wire in the middle of each bit that is over.
void Uart::take(Nanoseconds to) {
  while (taken_ >= 0 && start_ + time(taken_ + 0.5) < to) {
    if (taken_ == 0 && level_) return void(taken_ = -1); // too short for a first bit
    if (taken_ == 1 + data_ + (parity_ ? 1 : 0)) return finish(level_);
    if (level_ && taken_ > 0) got_ |= 1u << (taken_ - 1);
    ++taken_;
  }
}

void Uart::finish(bool stop) {
  taken_ = -1;
  const auto byte = static_cast<std::uint8_t>(got_ & ((1u << data_) - 1));
  const bool fits = stop && (!parity_ || ((std::popcount(got_) & 1) != 0) == odd_);
  const Nanoseconds end = start_ + time(1 + data_ + (parity_ ? 1 : 0) + stops_);
  if (input.size() >= most) return events.push_back({Event::Kind::Lost, byte, start_, end});
  input += static_cast<char>(byte);
  events.push_back({fits ? Event::Kind::Got : Event::Kind::GotWrong, byte, start_, end});
}

void Uart::proceed() {
  if (takeAt_ <= sendAt_) return take(std::exchange(takeAt_, kNever));
  if (sent_ == bits_) begin(sendAt_);
  else step();
}

} // namespace mcu
