// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "mcu/program.h"

#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mcu {

using Nanoseconds = std::int64_t;

// What the program does with a pin.
struct PinState {
  enum class Mode : std::uint8_t {
    Off, // after a start
    Input,
    PullUp,
    PullDown,
    Output, // `volts`
    Pulses, // `volts` for the share `duty` of each period, else 0
  };
  Mode mode = Mode::Off;
  double volts = 0;
  double frequency = 0; // hertz
  double duty = 0;      // 0 to 1
  bool drives() const { return mode == Mode::Output || mode == Mode::Pulses; }
  bool operator==(const PinState &) const = default;
};

// What a program sends to another chip over I2C, and wants back from it.
struct Transfer {
  int sda = -1, scl = -1; // numbers of its pins
  int address = 0;        // 7 bits
  std::vector<std::uint8_t> out;
  std::size_t in = 0; // bytes that it asks for. Never both.
  bool stop = true;   // else the next one belongs to it
};
struct Reply {
  enum class Kind : std::uint8_t {
    Done,
    NoAnswer, // to the address
    Refused,  // one of the bytes
    Stuck,    // the wires are not HIGH
  } kind = Kind::Done;
  std::vector<std::uint8_t> in;
  std::size_t taken = 0; // bytes until one was refused
  std::string note;      // for the user, if something seems wrong
};

// A processor with a program. It has a time of its own and knows nothing of the
// circuit: whoever runs it tells the levels at its pins and looks at what it does.
// The same program with the same levels always does the same.
class Machine {
public:
  Machine(std::shared_ptr<const Program> program, const Board &board);
  ~Machine();
  Machine(Machine &&) noexcept;
  Machine &operator=(Machine &&) noexcept;

  enum class Stop : std::uint8_t {
    Time,    // `until` is reached
    Pin,     // the program just changed one of pins()
    Voltage, // it waits for the voltage at voltagePin(), see answer()
    Bus,     // it waits for the answer to transfer()
    Budget,  // it did enough for now; call run() again
    Ended,   // it made a mistake, see error(); nothing happens any more
  };
  // Runs while the time is before `until`. The levels must be right for all of
  // that time.
  Stop run(Nanoseconds until, std::uint64_t instructions = std::numeric_limits<std::uint64_t>::max());
  Nanoseconds time() const;
  // Until then nothing happens unless a level changes.
  Nanoseconds sleepsUntil() const;

  const Board &board() const;
  const PinState &pin(int number) const; // of board().pins
  struct Color {
    std::uint8_t red = 0, green = 0, blue = 0;
  };
  Color color() const; // of the LED at board().colorPin
  void setLevel(int number, bool high);  // as the circuit has it now
  // Nothing outside decides the level. The pin keeps the last one, unless it has a
  // resistor inside.
  void setFloating(int number, bool floating);
  int voltagePin() const;
  void answer(std::optional<double> volts); // empty: nothing decides it
  const Transfer *transfer() const; // null if it does not wait for one
  void answer(const Reply &reply);

  std::string takeOutput();             // sent with Serial since the last call
  void receive(const std::string &text); // for Serial.read()

  const std::optional<Message> &error() const;
  // Mistakes that do not stop the program, such as a pin that cannot be an output.
  const std::vector<Message> &notes() const;

private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace mcu
