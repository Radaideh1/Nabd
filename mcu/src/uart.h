// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "mcu/machine.h"

#include <cstdint>
#include <string>
#include <vector>

namespace mcu {

// One serial port of the processor: it makes levels of a wire out of bytes, and
// bytes out of the levels of another wire.
class Uart {
public:
  static constexpr Nanoseconds kNever = std::numeric_limits<Nanoseconds>::max();
  static constexpr std::size_t kFifo = 128; // bytes that wait to be sent

  struct Event {
    // Wrong: it does not fit the speed, or its parity. Short: no bit of this
    // speed is so short. It comes only once.
    enum class Kind : std::uint8_t { Sends, Got, GotWrong, Lost, Short } kind;
    std::uint8_t byte;
    Nanoseconds start, end;
  };
  std::vector<Event> events; // for the processor, which clears them
  std::string input;         // came in and is not read yet
  std::size_t most = 256;    // of them

  // `form` is SERIAL_8N1 or one like it. `level`: of the wire that it reads.
  void open(double baud, std::uint32_t form, bool level);
  void close() { *this = Uart(); }
  bool isOpen() const { return bit_ > 0; }
  double baud() const { return 1e9 / bit_; }

  void send(std::uint8_t byte, Nanoseconds now);
  bool isFull() const { return waiting_.size() > kFifo; }
  Nanoseconds roomAt() const { return begun_ + time(bits_); } // when the next one of those that wait begins
  Nanoseconds emptyAt() const;
  bool high() const { return high_; } // of the wire that it drives

  void wire(bool high, Nanoseconds at); // the other wire changed
  Nanoseconds next() const { return sendAt_ < takeAt_ ? sendAt_ : takeAt_; }
  void proceed(); // does what is due at next()

private:
  Nanoseconds time(double bits) const;
  void begin(Nanoseconds at);
  void step();
  void take(Nanoseconds to);
  void finish(bool stop);

  double bit_ = 0; // nanoseconds
  int data_ = 8, stops_ = 1;
  bool parity_ = false, odd_ = false;

  std::string waiting_;
  std::uint32_t frame_ = 0; // levels of the byte on its way, the first one lowest
  int bits_ = 0, sent_ = 0;
  Nanoseconds begun_ = 0, sendAt_ = kNever;
  bool high_ = true;

  bool level_ = true, toldShort_ = false;
  Nanoseconds changed_ = -1; // when the level changed
  int taken_ = -1; // bits of the byte that comes in, or none
  std::uint32_t got_ = 0;
  Nanoseconds start_ = 0, takeAt_ = kNever;
};

} // namespace mcu
