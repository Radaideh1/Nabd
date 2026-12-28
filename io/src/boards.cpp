// SPDX-License-Identifier: GPL-3.0-or-later
#include "io/boards.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <tuple>
#include <utility>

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
// The same for the wire that a sensor listens to, in volts: 3.3 V are enough for
// one with 5 V. And how far its supply can fall before it stops.
constexpr double kSensorLow = 0.8, kSensorHigh = 2.0, kSag = 0.2;

devices::Nanoseconds nanosecondsAt(double time) { return std::llround(time * 1e9); }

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

  std::vector<Gadget> gadgets;
  for (std::size_t p = 0; p < circuit.analogParts.size(); ++p) {
    const devices::DeviceType *type = devices::findDeviceType(circuit.analogParts[p].type->id);
    if (!type) continue;
    const ItemId item = circuit.analogItems[p];
    const auto old = std::find_if(devices_.begin(), devices_.end(), [&](const Gadget &g) { return g.item == item && g.type == type; });
    Gadget &g = gadgets.emplace_back(old != devices_.end() ? std::move(*old) : Gadget{item, p, type, circuit.analogParts[p].nets, nullptr});
    g.part = p;
    // With a wire more or less at its inputs it starts again.
    const std::vector<std::uint32_t> before = std::exchange(g.nets, circuit.analogParts[p].nets);
    for (std::size_t pin = 0; pin < before.size(); ++pin)
      if ((type->listens >> pin & 1) != 0 && (before[pin] == Circuit::kOpen) != (g.nets[pin] == Circuit::kOpen)) g.sleep(now);
  }
  devices_ = std::move(gadgets);
}

void Boards::restart(double now) {
  for (One &one : boards_) begin(one, now);
  for (Gadget &g : devices_) g.device.reset(), g.turn = 0;
}

std::optional<bool> Boards::hasPower(ItemId item) const {
  const Gadget *g = find(item);
  return g && g->type->supply != devices::DeviceType::kNone ? std::optional(g->device != nullptr) : std::nullopt;
}

const Boards::Gadget *Boards::find(ItemId item) const {
  const auto it = std::find_if(devices_.begin(), devices_.end(), [item](const Gadget &g) { return g.item == item; });
  return it == devices_.end() ? nullptr : &*it;
}

std::optional<double> Boards::turn(ItemId item, double now) const {
  const Gadget *g = find(item);
  if (!g) return std::nullopt;
  if (g->device) return g->device->turn(g->world(now));
  return g->type->turns ? std::optional(g->turn) : std::nullopt;
}

std::string_view Boards::trouble(ItemId item, double now) const {
  const Gadget *g = find(item);
  return g && g->device ? g->device->trouble(g->world(now)) : std::string_view();
}

void Boards::Gadget::sleep(double now) {
  if (device) turn = device->turn(world(now)).value_or(0);
  device.reset();
  told = 0;
}

std::optional<devices::Picture> Boards::picture(ItemId item, double now) const {
  const Gadget *g = find(item);
  return g && g->device ? g->device->picture(g->world(now)) : std::nullopt;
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
  using Line = devices::Device::Line;
  for (const Gadget &g : devices_) {
    std::vector<analog::Drive> &drives = parts.at(g.part).drives;
    drives.assign(g.nets.size(), {});
    if (!g.device) continue;
    for (std::uint32_t pin = 0; pin < g.nets.size(); ++pin)
      if (const Line line = g.device->line(pin); line != Line::Released) drives[pin] = {Kind::Volts, line == Line::High ? 1.0 : 0.0};
      else if (const double amperes = g.device->amperes(pin); amperes != 0) drives[pin] = {Kind::Current, 0, 0, 0, amperes};
  }
}

devices::World Boards::Gadget::world(double now) const { return {nanosecondsAt(now), felt, values, volts}; }

void Boards::addLimits(std::vector<analog::Limit> &limits) const {
  constexpr double kFar = std::numeric_limits<double>::infinity();
  for (const One &one : boards_)
    for (std::size_t pin = 0; pin < one.nets.size(); ++pin) {
      if (one.nets[pin] == Circuit::kOpen || (one.type->pins[pin] == kNoGpio && pin != one.type->enable)) continue;
      const double volts = one.type->board.volts;
      limits.push_back({one.nets[pin], one.levels[pin] ? kLow * volts : -kFar, one.levels[pin] ? kFar : kHigh * volts});
    }
  for (const Gadget &g : devices_)
    for (std::uint32_t pin = 0; g.device && g.type->listens >> pin != 0; ++pin)
      if (g.listens(pin)) limits.push_back({g.nets[pin], g.isHigh(pin) ? kSensorLow : -kFar, g.isHigh(pin) ? kFar : kSensorHigh});
}

void Boards::takeLevels(Gadget &g, const analog::Simulator &analog) {
  const analog::Part &part = analog.parts().at(g.part);
  const analog::PartResult &result = analog.solution().parts.at(g.part);
  g.values = part.values;
  g.felt.resize(part.type->sliders());
  for (std::size_t i = 0; i < g.felt.size(); ++i) g.felt[i] = analog::chosen(part, i);
  const std::optional<double> ground = result.voltages[g.type->ground];
  g.volts = result.voltages;
  for (std::optional<double> &v : g.volts) v = v && ground ? std::optional(*v - *ground) : std::nullopt;
  const bool needsPower = g.type->supply != devices::DeviceType::kNone;
  const double supply = needsPower ? g.volts[g.type->supply].value_or(0) : 0;
  const bool power = !needsPower || (supply >= g.type->lowest - (g.device ? kSag : 0) && supply <= 2 * g.type->highest);
  const bool begins = power && !g.device;
  if (begins || (g.device && !power)) g.fresh = true;
  if (!power) return g.sleep(analog.time());
  if (begins) {
    g.device = g.type->make(g.item);
    g.device->resume(g.turn);
    g.levels = g.told = 0;
  }
  const devices::World world = g.world(analog.time());
  g.device->sense(world);
  for (std::uint32_t pin = 0; g.type->listens >> pin != 0; ++pin) {
    if (!g.listens(pin)) continue;
    const std::uint32_t bit = 1u << pin;
    const auto volts = analog.solution().voltages.at(g.nets[pin]);
    const bool level = !volts ? g.isHigh(pin) : *volts > (g.isHigh(pin) ? kSensorLow : kSensorHigh);
    if (level == g.isHigh(pin) && (g.told & bit) != 0) continue;
    g.levels = level ? g.levels | bit : g.levels & ~bit;
    g.told |= bit;
    g.device->setLevel(world, pin, level);
  }
}

void Boards::takeLevels(const analog::Simulator &analog) {
  const analog::Solution &solution = analog.solution();
  for (Gadget &g : devices_) takeLevels(g, analog);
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
      case Stop::Bus:
      case Stop::Voltage: one.stopped = true; break;
      case Stop::Budget:
        if (!goOn()) return false;
        break;
      }
    }
    return true;
  };
  for (const Gadget &g : devices_)
    if (g.device && g.device->next() != devices::kNever) until = std::min(until, static_cast<double>(g.device->next()) * 1e-9);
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
  return std::any_of(boards_.begin(), boards_.end(), [](const One &one) { return one.mustStart(); }) || std::any_of(devices_.begin(), devices_.end(), [](const Gadget &g) { return g.fresh; });
}

mcu::Reply Boards::exchange(const One &one, const mcu::Transfer &transfer, double now) {
  using Kind = mcu::Reply::Kind;
  const auto pinOf = [&](int gpio) { return static_cast<std::size_t>(std::find(one.type->pins.begin(), one.type->pins.end(), gpio) - one.type->pins.begin()); };
  const std::size_t sdaPin = pinOf(transfer.sda), sclPin = pinOf(transfer.scl);
  const std::uint32_t sda = sdaPin < one.nets.size() ? one.nets[sdaPin] : Circuit::kOpen, scl = sclPin < one.nets.size() ? one.nets[sclPin] : Circuit::kOpen;
  const std::string both = "SDA (GPIO " + std::to_string(transfer.sda) + ") and SCL (GPIO " + std::to_string(transfer.scl) + ")";
  std::vector<Gadget *> asked, others;
  bool swapped = false, dark = false;
  for (Gadget &g : devices_) {
    if (g.type->sda == devices::DeviceType::kNone || sda == Circuit::kOpen || scl == Circuit::kOpen) continue;
    const std::uint32_t itsData = g.nets[g.type->sda], itsClock = g.nets[g.type->scl];
    swapped = swapped || (itsData == scl && itsClock == sda);
    if (itsData != sda || itsClock != scl) continue;
    dark = dark || !g.device;
    if (g.device) (g.device->address(g.world(now)) == transfer.address ? asked : others).push_back(&g);
  }
  const std::string noSupply = "A sensor at " + both + " has no supply. It needs VCC and GND.";
  for (const auto &[net, pin, name] : {std::tuple(sda, sdaPin, "SDA"), std::tuple(scl, sclPin, "SCL")})
    if (net != Circuit::kOpen && !one.levels[pin]) return {Kind::Stuck, {}, 0, dark ? noSupply : std::string(name) + " is not HIGH, but both wires of I\u00B2C must be while nobody speaks. Something holds it LOW, or a pull-up resistor is missing."};
  const auto hex = [](int address) { return std::string("0x") + "0123456789ABCDEF"[address >> 4 & 7] + "0123456789ABCDEF"[address & 15]; };
  mcu::Reply reply;
  if (asked.empty()) {
    reply.kind = Kind::NoAnswer;
    if (swapped) return reply.note = "SDA and SCL are swapped at one of the sensors.", reply;
    if (dark) return reply.note = noSupply, reply;
    if (transfer.out.empty() && transfer.in == 0) return reply; // a program that looks who is there
    reply.note = "Nobody has the I\u00B2C address " + hex(transfer.address) + " at " + both + ". ";
    if (others.empty()) return reply.note += "No sensor is connected to both of them.", reply;
    reply.note += "There ";
    reply.note += others.size() == 1 ? "is " : "are ";
    for (std::size_t i = 0; i < others.size(); ++i) reply.note += (i == 0 ? "" : ", ") + hex(others[i]->device->address(others[i]->world(now)));
    reply.note += ".";
    return reply;
  }
  if (asked.size() > 1) reply.note = std::to_string(asked.size()) + " sensors have the I\u00B2C address " + hex(transfer.address) + ", so their answers mix. Choose another one with the values of the sensor.";
  const bool reads = transfer.in > 0;
  bool answered = false;
  for (Gadget *g : asked) answered = g->device->start(g->world(now), reads) || answered;
  if (!answered) return reply.kind = Kind::NoAnswer, reply;
  for (const std::uint8_t byte : transfer.out) {
    bool taken = false;
    for (Gadget *g : asked) taken = g->device->write(g->world(now), byte) || taken;
    if (!taken) return reply.kind = Kind::Refused, reply;
    ++reply.taken;
  }
  for (std::size_t i = 0; i < transfer.in; ++i) {
    std::uint8_t byte = 0xFF; // each of them can only pull the wire LOW
    for (Gadget *g : asked) byte = static_cast<std::uint8_t>(byte & g->device->read(g->world(now)));
    reply.in.push_back(byte);
  }
  return reply;
}

bool Boards::answer(double now, const analog::Simulator &analog) {
  const analog::Solution &solution = analog.solution();
  bool changed = false;
  for (Gadget &g : devices_) changed = std::exchange(g.fresh, false) || changed;
  for (Gadget &g : devices_)
    while (g.device && g.device->next() <= nanosecondsAt(now)) g.device->proceed(g.world(now)), changed = true;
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
    if (const mcu::Transfer *transfer = one.machine->transfer()) {
      one.machine->answer(exchange(one, *transfer, now));
    } else if (const int gpio = one.machine->voltagePin(); gpio >= 0) {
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
