// SPDX-License-Identifier: GPL-3.0-or-later
#include "io/boards.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

namespace io {
namespace {

using Stop = mcu::Machine::Stop;

// A DevKit with 30 pins: the left side from top to bottom, then the right side.
constexpr int kEsp32Pins[] = {
    kNoGpio, 36, 39, 34, 35, 32, 33, 25, 26, 27, 14, 12, 13, kNoGpio, kNoGpio, // EN ... GND VIN
    23, 22, 1, 3, 21, 19, 18, 5, 17, 16, 4, 2, 15, kNoGpio, kNoGpio,           // ... GND 3V3
};

// The others are named after the boards of Espressif: the left side from top to
// bottom with the antenna at the top, then the right side.
constexpr int kS3Pins[] = {
    kNoGpio, kNoGpio, kNoGpio, 4, 5, 6, 7, 15, 16, 17, 18, 8, 3, 46, 9, 10, 11, 12, 13, 14, kNoGpio, kNoGpio, // 3V3 3V3 RST ... 5V GND
    kNoGpio, 43, 44, 1, 2, 42, 41, 40, 39, 38, 37, 36, 35, 0, 45, 48, 47, 21, 20, 19, kNoGpio, kNoGpio,       // GND ... GND GND
};
constexpr int kC3Pins[] = {
    kNoGpio, kNoGpio, kNoGpio, 2, 3, kNoGpio, kNoGpio, kNoGpio, 0, 1, 10, kNoGpio, kNoGpio, kNoGpio, kNoGpio, // GND 3V3 3V3 ... GND RST GND ... GND 5V 5V GND
    kNoGpio, 21, 20, kNoGpio, 9, 8, kNoGpio, 7, 6, 5, 4, kNoGpio, 18, 19, kNoGpio,                            // GND where there is no number
};
constexpr int kC3MiniPins[] = {
    0, 1, 2, 3, 4, kNoGpio, kNoGpio, kNoGpio, // ... 3V3 GND 5V
    21, 20, 10, 9, 8, 7, 6, 5,
};
constexpr int kC6Pins[] = {
    kNoGpio, kNoGpio, 4, 5, 6, 7, 0, 1, 8, 10, 11, 2, 3, kNoGpio, kNoGpio, kNoGpio, // 3V3 RST ... 5V GND, not connected
    kNoGpio, 16, 17, 15, 23, 22, 21, 20, 19, 18, 9, kNoGpio, 13, 12, kNoGpio, kNoGpio, // GND ... GND ... GND, not connected
};
constexpr int kS2Pins[] = {
    kNoGpio, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, kNoGpio, kNoGpio, // 3V3 ... 5V GND
    kNoGpio, kNoGpio, 46, 45, 44, 43, 42, 41, 40, 39, 38, 37, 36, 35, 34, 33, 26, 21, 20, 19, 18, // GND RST ...
};

// Between these parts of its supply an input keeps its level.
constexpr double kLow = 0.25, kHigh = 0.75;
constexpr std::uint64_t kInstructionsPerCheck = 200'000;
// How far apart several boards may be when none of them sleeps.
constexpr double kApart = 5e-6; // seconds

} // namespace

const BoardType *findBoard(std::string_view part) {
  static const BoardType kTypes[] = {
      {"esp32", mcu::esp32(), kEsp32Pins, 0, 2},
      {"esp32s3", mcu::esp32s3(), kS3Pins, 2, kNoGpio},
      {"esp32c3", mcu::esp32c3(), kC3Pins, 6, kNoGpio},
      {"esp32c3mini", mcu::esp32c3mini(), kC3MiniPins, BoardType::kNoEnable, 8, true},
      {"esp32c6", mcu::esp32c6(), kC6Pins, 1, kNoGpio},
      {"esp32s2", mcu::esp32s2(), kS2Pins, 22, kNoGpio},
  };
  const auto it = std::find_if(std::begin(kTypes), std::end(kTypes), [part](const BoardType &t) { return t.part == part; });
  return it == std::end(kTypes) ? nullptr : &*it;
}

void Boards::begin(One &one, double now) {
  one.machine.emplace(one.program, one.type->board);
  one.start = now;
  one.held = one.stopped = one.ended = false;
  one.levels.assign(one.nets.size(), false);
  for (std::size_t pin = 0; pin < one.nets.size(); ++pin)
    if (one.type->pins[pin] != kNoGpio) one.machine->setFloating(one.type->pins[pin], true);
  if (one.type->enable < one.levels.size()) one.levels[one.type->enable] = true;
}

void Boards::set(const Circuit &circuit, const Programs &programs, double now) {
  std::vector<One> next;
  for (std::size_t p = 0; p < circuit.analogParts.size(); ++p) {
    const BoardType *type = findBoard(circuit.analogParts[p].type->id);
    const auto program = programs.find(circuit.analogItems[p]);
    if (!type || program == programs.end() || !program->second) continue;
    const auto old = std::find_if(boards_.begin(), boards_.end(), [&](const One &one) { return one.item == program->first && one.program == program->second && one.type == type; });
    One &one = next.emplace_back(old != boards_.end() ? std::move(*old) : One{program->first, p, type, {}, program->second, {}});
    one.part = p;
    one.nets = circuit.analogParts[p].nets;
    if (!one.machine) begin(one, now);
  }
  boards_ = std::move(next);
}

void Boards::restart(double now) {
  for (One &one : boards_) begin(one, now);
}

void Boards::drive(std::vector<analog::Part> &parts) const {
  using Mode = mcu::PinState::Mode;
  using Kind = analog::Drive::Kind;
  for (const One &one : boards_) {
    std::vector<analog::Drive> &drives = parts.at(one.part).drives;
    drives.assign(one.nets.size(), {});
    if (one.held) continue;
    for (std::size_t pin = 0; pin < one.nets.size(); ++pin) {
      if (one.type->pins[pin] == kNoGpio || one.nets[pin] == Circuit::kOpen) continue;
      const mcu::PinState &state = one.machine->pin(one.type->pins[pin]);
      switch (state.mode) {
      case Mode::Off:
      case Mode::Input: break;
      case Mode::PullUp: drives[pin].kind = Kind::PullUp; break;
      case Mode::PullDown: drives[pin].kind = Kind::PullDown; break;
      case Mode::Output: drives[pin] = {Kind::Volts, state.volts}; break;
      case Mode::Pulses: drives[pin] = {Kind::Pulses, state.volts, state.frequency, state.duty}; break;
      }
    }
  }
}

void Boards::addLimits(std::vector<analog::Limit> &limits) const {
  constexpr double kFar = std::numeric_limits<double>::infinity();
  for (const One &one : boards_)
    for (std::size_t pin = 0; pin < one.nets.size(); ++pin) {
      if (one.nets[pin] == Circuit::kOpen || (one.type->pins[pin] == kNoGpio && pin != one.type->enable)) continue;
      const double volts = one.type->board.volts;
      limits.push_back({one.nets[pin], one.levels[pin] ? kLow * volts : -kFar, one.levels[pin] ? kFar : kHigh * volts});
    }
}

void Boards::takeLevels(const analog::Solution &solution) {
  for (One &one : boards_)
    for (std::size_t pin = 0; pin < one.nets.size(); ++pin) {
      const int gpio = one.type->pins[pin];
      if (one.nets[pin] == Circuit::kOpen || (gpio == kNoGpio && pin != one.type->enable)) continue;
      const auto volts = solution.voltages.at(one.nets[pin]);
      if (volts) one.levels[pin] = one.levels[pin] ? *volts >= kLow * one.type->board.volts : *volts > kHigh * one.type->board.volts;
      if (gpio == kNoGpio) continue;
      one.machine->setFloating(gpio, !volts);
      one.machine->setLevel(gpio, one.levels[pin]);
    }
}

double Boards::run(double until, const std::function<bool()> &goOn) {
  const auto nanoseconds = [](const One &one, double time) { return static_cast<mcu::Nanoseconds>(std::llround((time - one.start) * 1e9)); };
  // True if this one has nothing more to do before that time.
  const auto runOne = [&](One &one, double to) {
    while (!one.stopped) {
      switch (one.machine->run(nanoseconds(one, to), goOn ? kInstructionsPerCheck : std::numeric_limits<std::uint64_t>::max())) {
      case Stop::Time: return true;
      case Stop::Ended: one.stopped = one.ended = true; break;
      case Stop::Pin:
      case Stop::Voltage: one.stopped = true; break;
      case Stop::Budget:
        if (!goOn()) return false;
        break;
      }
    }
    return true;
  };
  double done = -std::numeric_limits<double>::infinity();
  for (;;) {
    double to = until;
    if (boards_.size() > 1) {
      double sleep = std::numeric_limits<double>::infinity(), first = sleep;
      for (const One &one : boards_) {
        if (!one.active()) continue;
        first = std::min(first, one.time());
        sleep = std::min(sleep, one.stopped ? one.time() : one.start + static_cast<double>(std::min<mcu::Nanoseconds>(one.machine->sleepsUntil(), INT64_C(1) << 60)) * 1e-9);
      }
      to = std::min(until, std::max({sleep, first + kApart, done + kApart}));
    }
    double reached = to;
    for (One &one : boards_) {
      if (!one.active()) continue;
      if (!runOne(one, to) || one.stopped) reached = std::min(reached, one.time());
    }
    if (reached < to || to >= until) return reached;
    done = to;
  }
}

bool Boards::mustStart() const {
  return std::any_of(boards_.begin(), boards_.end(), [](const One &one) { return one.mustStart(); });
}

bool Boards::answer(double now, const analog::Solution &solution) {
  bool changed = false;
  for (One &one : boards_) {
    // The enable pin starts the processor again.
    if (one.mustStart()) {
      const std::vector<bool> levels = one.levels;
      if (one.held) begin(one, now), one.levels = levels;
      else one.held = true;
      changed = true;
      continue;
    }
    if (one.held || !one.stopped || one.time() > now + 1e-10) continue;
    one.stopped = false;
    if (const int gpio = one.machine->voltagePin(); gpio >= 0) {
      const auto pin = static_cast<std::size_t>(std::find(one.type->pins.begin(), one.type->pins.end(), gpio) - one.type->pins.begin());
      const bool known = pin < one.nets.size() && one.nets[pin] != Circuit::kOpen;
      one.machine->answer(known ? solution.voltages.at(one.nets[pin]) : std::nullopt);
    } else {
      changed = true;
    }
  }
  return changed;
}

mcu::Machine *Boards::machine(ItemId item) {
  const auto it = std::find_if(boards_.begin(), boards_.end(), [item](const One &one) { return one.item == item; });
  return it == boards_.end() ? nullptr : &*it->machine;
}

} // namespace io
