// SPDX-License-Identifier: GPL-3.0-or-later
#include "io/boards.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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
      {"esp32", mcu::esp32(), kEsp32Pins, 0, 2, false, 29, 14},
      {"esp32s3", mcu::esp32s3(), kS3Pins, 2, kNoGpio, false, 0, 20},
      {"esp32c3", mcu::esp32c3(), kC3Pins, 6, kNoGpio, false, 1, 12},
      {"esp32c3mini", mcu::esp32c3mini(), kC3MiniPins, BoardType::kNoEnable, 8, true, 5, 7},
      {"esp32c6", mcu::esp32c6(), kC6Pins, 1, kNoGpio, false, 0, 13},
      {"esp32s2", mcu::esp32s2(), kS2Pins, 22, kNoGpio, false, 0, 19},
  };
  const auto it = std::find_if(std::begin(kTypes), std::end(kTypes), [part](const BoardType &t) { return t.part == part; });
  return it == std::end(kTypes) ? nullptr : &*it;
}

void Boards::begin(One &one, double now) {
  mcu::Flash flash;
  if (one.machine) flash = std::move(one.machine->flash());
  else if (const auto kept = memories_.find(one.item); kept != memories_.end()) flash = mcu::Flash::from(kept->second);
  one.machine.emplace(one.program, one.type->board);
  one.machine->flash() = std::move(flash);
  wireless_->reset(one.item, now);
  one.machine->setRadio(wireless_->radio(one.item, now));
  one.radio = one.machine->usesRadio();
  one.start = now;
  one.held = one.stopped = one.ended = false;
  one.levels.assign(one.nets.size(), false);
  for (std::size_t pin = 0; pin < one.nets.size(); ++pin)
    if (one.type->pins[pin] != kNoGpio) one.machine->setFloating(one.type->pins[pin], true);
  if (one.type->enable < one.levels.size()) one.levels[one.type->enable] = true;
}

void Boards::set(const Circuit &circuit, const Programs &programs, double now) {
  for (const One &one : boards_) memories_[one.item] = one.machine->flash().bytes(); // for another program
  for (const Gadget &g : devices_) store(g);
  std::vector<Wireless::Board> names;
  for (std::size_t p = 0; p < circuit.analogParts.size(); ++p) {
    const BoardType *type = findBoard(circuit.analogParts[p].type->id);
    const auto program = programs.find(circuit.analogItems[p]);
    if (!type || program == programs.end() || !program->second) continue;
    std::string name = p < circuit.analogWords.size() ? circuit.analogWords[p].label : std::string();
    if (name.empty()) {
      name = type->board.name;
      const auto same = std::count_if(names.begin(), names.end(), [&](const Wireless::Board &b) { return b.name == name || b.name.starts_with(name + " ("); });
      if (same > 0) name += " (" + std::to_string(same + 1) + ")";
    }
    names.push_back({program->first, std::move(name)});
  }
  wireless_->set(circuit, names, now);

  std::vector<One> next;
  for (std::size_t p = 0; p < circuit.analogParts.size(); ++p) {
    const BoardType *type = findBoard(circuit.analogParts[p].type->id);
    const auto program = programs.find(circuit.analogItems[p]);
    if (!type || program == programs.end() || !program->second) continue;
    const auto old = std::find_if(boards_.begin(), boards_.end(), [&](const One &one) { return one.item == program->first && one.program == program->second && one.type == type; });
    One &one = next.emplace_back(old != boards_.end() ? std::move(*old) : One{program->first, p, type, {}, program->second, {}});
    one.part = p;
    one.nets = circuit.analogParts[p].nets;
    one.opened = 0;
    one.usb = circuit.analogParts[p].values.empty() || circuit.analogParts[p].values[0] > 0.5;
    const bool fresh = !one.machine;
    if (fresh) begin(one, now);
    one.powered = one.usb || (!fresh && one.powered);
    if (fresh) one.held = !one.powered;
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
      if ((type->listens >> pin & 1) != 0 && (before[pin] == Circuit::kOpen) != (g.nets[pin] == Circuit::kOpen)) sleep(g, now);
  }
  devices_ = std::move(gadgets);
  std::vector<Converter> converters;
  for (std::size_t p = 0; p < circuit.analogParts.size(); ++p)
    if (const std::string_view id = circuit.analogParts[p].type->id; id == "lm2596" || id == "mt3608") {
      const auto old = std::find_if(converters_.begin(), converters_.end(), [p](const Converter &c) { return c.part == p; });
      converters.push_back({p, old != converters_.end() ? old->amperes : 0, false});
    }
  converters_ = std::move(converters);
}

void Boards::restart(double now) {
  air_.clear();
  frames_.clear();
  wireless_->restart();
  for (One &one : boards_) {
    begin(one, now);
    one.powered = one.usb, one.held = !one.usb, one.amperes = 0;
  }
  for (Gadget &g : devices_) {
    store(g);
    if (g.type->keeps == devices::DeviceType::Keeps::UntilReset) memories_.erase(g.item);
    g.device.reset(), g.turn = 0;
  }
}

void Boards::store(const Gadget &g) {
  if (g.device && g.type->keeps != devices::DeviceType::Keeps::Nothing) memories_[g.item] = g.device->memory();
}

void Boards::setMemory(ItemId item, std::vector<std::uint8_t> bytes) {
  if (mcu::Machine *running = machine(item)) running->flash() = mcu::Flash::from(bytes);
  for (Gadget &g : devices_)
    if (g.item == item && g.device) g.device->remember(bytes);
  memories_[item] = std::move(bytes);
}

std::vector<std::uint8_t> Boards::memory(ItemId item) const {
  if (const mcu::Machine *running = machine(item)) return running->flash().bytes();
  const Gadget *g = find(item);
  if (g && g->type->keeps != devices::DeviceType::Keeps::Always) return {}; // not for a project
  if (g && g->device) return g->device->memory();
  const auto kept = memories_.find(item);
  return kept == memories_.end() ? std::vector<std::uint8_t>() : kept->second;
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

std::optional<double> Boards::speed(ItemId item, double now) const {
  const Gadget *g = find(item);
  return g && g->device ? g->device->speed(g->world(now)) : std::nullopt;
}

std::string_view Boards::trouble(ItemId item, double now) const {
  const Gadget *g = find(item);
  return g && g->device ? g->device->trouble(g->world(now)) : std::string_view();
}

void Boards::sleep(Gadget &g, double now) {
  store(g);
  if (g.device) g.turn = g.device->turn(g.world(now)).value_or(0);
  g.device.reset();
  g.told = 0;
}

std::optional<devices::Picture> Boards::picture(ItemId item, double now) const {
  const Gadget *g = find(item);
  return g && g->device ? g->device->picture(g->world(now)) : std::nullopt;
}

void Boards::drive(std::vector<analog::Part> &parts) const {
  using Mode = mcu::PinState::Mode;
  using Kind = analog::Drive::Kind;
  for (const Converter &c : converters_) parts.at(c.part).drives = {{Kind::Current, 0, 0, 0, c.amperes}};
  for (const One &one : boards_) {
    std::vector<analog::Drive> &drives = parts.at(one.part).drives;
    drives.assign(one.nets.size(), {});
    if (one.held) continue;
    if (!one.usb) drives[one.type->volts3] = {Kind::Current, 0, 0, 0, one.amperes};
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
      if (const Line line = g.device->line(pin); line == Line::PulledUp) drives[pin].kind = Kind::PullUp;
      else if (line != Line::Released) drives[pin] = {Kind::Volts, line == Line::High ? 1.0 : 0.0};
      else if (const auto output = g.device->output(pin)) drives[pin] = {Kind::Volts, *output};
      else if (const double amperes = g.device->amperes(pin); amperes != 0) drives[pin] = {Kind::Current, 0, 0, 0, amperes};
  }
}

void Boards::sendOut(Gadget &g, double now) {
  auto w = g.device->sent();
  if (!w) return;
  if (w->wired) frames_.push_back({nanosecondsAt(now) + w->airtime, g.item, std::move(*w)});
  else air_.send(g.item, {w->hertz, w->bandwidth, w->spreading, w->sync, w->dbm, w->airtime, w->bytes}, nanosecondsAt(now));
}

std::int64_t Boards::nextRadio() const {
  std::int64_t first = air_.next();
  for (const Wired &f : frames_) first = std::min(first, f.end);
  return first;
}

bool Boards::deliver(double now) {
  if (nextRadio() > nanosecondsAt(now)) return false;
  const auto busOf = [](const Gadget &g) {
    const std::uint32_t at = g.type->bus;
    return at == devices::DeviceType::kNone || g.nets[at] == Circuit::kOpen || g.nets[at + 1] == Circuit::kOpen ? std::pair(Circuit::kOpen, Circuit::kOpen) : std::pair(g.nets[at], g.nets[at + 1]);
  };
  for (std::size_t i = 0; i < frames_.size();) {
    if (frames_[i].end > nanosecondsAt(now)) {
      ++i;
      continue;
    }
    const Wired frame = std::move(frames_[i]);
    frames_.erase(frames_.begin() + static_cast<std::ptrdiff_t>(i));
    const auto sender = std::find_if(devices_.begin(), devices_.end(), [&](const Gadget &g) { return g.item == frame.from; });
    if (sender == devices_.end() || !sender->device) continue;
    bool anyone = false;
    for (Gadget &g : devices_)
      if (&g != &*sender && g.device && busOf(g).first != Circuit::kOpen && busOf(g) == busOf(*sender) && g.device->hearsBus(frame.waves.hertz)) {
        g.device->hear(g.world(now), frame.waves, 0, 0);
        anyone = true;
      }
    sender->device->delivered(sender->world(now), anyone);
  }
  // Who has power and a radio, and where it stands: its slider, in metres.
  std::map<std::uint64_t, double> places;
  for (const Gadget &g : devices_)
    if (g.device && !g.felt.empty()) places[g.item] = g.felt[0];
  for (const net::Heard &h : air_.take(nanosecondsAt(now), places))
    for (Gadget &g : devices_)
      if (g.item == h.to && g.device) g.device->hear(g.world(now), {h.waves.hertz, h.waves.bandwidth, h.waves.spreading, h.waves.sync, h.waves.dbm, h.waves.airtime, h.waves.bytes}, h.rssi, h.snr);
  return true;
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
  if (!power) return sleep(g, analog.time());
  if (begins) {
    g.device = g.type->make(g.item);
    if (const auto kept = memories_.find(g.item); kept != memories_.end()) g.device->remember(kept->second);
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
  for (Converter &c : converters_) {
    const analog::Solution &solution = analog.solution();
    const std::vector<analog::Part> &parts = analog.parts();
    if (c.part >= parts.size() || c.part >= solution.parts.size()) continue;
    const std::vector<std::uint32_t> &nets = parts[c.part].nets;
    const std::vector<double> &currents = solution.parts[c.part].currents;
    const auto volts = [&](std::size_t pin) { return nets[pin] != Circuit::kOpen ? solution.voltages.at(nets[pin]).value_or(0) : 0.0; };
    const double in = volts(0) - volts(1), out = volts(2) - volts(3);
    const double given = currents.size() > 2 ? std::max(0.0, -currents[2]) : 0;
    // 85 % of the power arrives, and the chip itself needs 2 mA.
    const double amperes = in > 1.5 ? std::max(0.0, out) * given / (0.85 * in) + 2e-3 : 0;
    if (std::abs(amperes - c.amperes) > 0.01 * c.amperes + 1e-6) c.amperes = amperes, c.stale = true;
  }
  // Typical currents at 3.3 V of the chip and its module.
  constexpr double kAwake = 0.045, kRadio = 0.1, kLight = 0.8e-3, kDeep = 10e-6;
  for (One &one : boards_) {
    const analog::Solution &solution = analog.solution();
    if (!one.usb) {
      const auto volts = [&](std::uint32_t pin) {
        return pin < one.nets.size() && one.nets[pin] != Circuit::kOpen ? solution.voltages.at(one.nets[pin]).value_or(0) : 0.0;
      };
      // It starts at 2.9 V and stops below 2.6 V; VIN goes through the regulator.
      const bool powered = std::max(volts(one.type->volts3), volts(one.type->volts5) - 0.3) > (one.powered ? 2.6 : 2.9);
      one.powered = powered;
    }
    const int sleeping = one.machine->sleeping();
    double amperes = one.held || one.holds() ? 0 : sleeping == 2 ? kDeep : sleeping == 1 ? kLight : one.radio ? kRadio : kAwake;
    if (amperes > 0 && one.part < solution.parts.size())
      for (std::size_t pin = 0; pin < one.nets.size() && pin < solution.parts[one.part].currents.size(); ++pin)
        if (one.type->pins[pin] != kNoGpio) amperes += std::max(0.0, -solution.parts[one.part].currents[pin]);
    if (std::abs(amperes - one.amperes) > 0.01 * one.amperes + 1e-6) one.amperes = amperes, one.stale = !one.usb;
  }
  const analog::Solution &solution = analog.solution();
  for (Gadget &g : devices_) takeLevels(g, analog);
  if (wireless_->hasParts()) wireless_->takeSettings(analog.parts(), analog.time());
  if (net::Network &network = wireless_->network(); network.hasNotes())
    for (One &one : boards_)
      for (std::string &note : network.takeNotes(one.item)) one.machine->remark(std::move(note));
  for (One &one : boards_) {
    // The program can be a little ahead of the circuit already.
    const mcu::Nanoseconds since = std::llround((analog.time() - one.start) * 1e9);
    for (std::size_t pin = 0; pin < one.nets.size(); ++pin) {
      const int gpio = one.type->pins[pin];
      if (one.nets[pin] == Circuit::kOpen || (gpio == kNoGpio && pin != one.type->enable)) continue;
      const auto volts = solution.voltages.at(one.nets[pin]);
      if (volts) one.levels[pin] = one.levels[pin] ? *volts >= kLow * one.type->board.volts : *volts > kHigh * one.type->board.volts;
      if (gpio == kNoGpio) continue;
      one.machine->setFloating(gpio, !volts);
      one.machine->setLevel(gpio, one.levels[pin], since);
    }
    if (one.machine->opened() != one.opened) checkPorts(one);
  }
}

void Boards::checkPorts(One &one) {
  one.opened = one.machine->opened();
  const auto netOf = [](const One &board, int gpio) {
    const auto pin = static_cast<std::size_t>(std::find(board.type->pins.begin(), board.type->pins.end(), gpio) - board.type->pins.begin());
    return gpio != kNoGpio && pin < board.nets.size() ? board.nets[pin] : Circuit::kOpen;
  };
  const auto same = [](std::uint32_t a, std::uint32_t b) { return a == b && a != Circuit::kOpen; };
  for (const mcu::Machine::Port &port : one.machine->ports()) {
    const std::uint32_t rx = netOf(one, port.rx), tx = netOf(one, port.tx);
    const std::string name = port.number < 3 ? "Serial" + std::to_string(port.number) : "SoftwareSerial", pins = " (RX is GPIO " + std::to_string(port.rx) + ", TX is GPIO " + std::to_string(port.tx) + ")";
    const std::string crossed = name + pins + ": TX is connected to TX, or RX to RX. The TX of one side belongs to the RX of the other.";
    for (const Gadget &g : devices_) {
      if (g.type->uart.tx == devices::DeviceType::kNone) continue;
      const std::uint32_t itsRx = g.nets[g.type->uart.rx], itsTx = g.nets[g.type->uart.tx];
      if (same(tx, itsTx) || same(rx, itsRx)) one.machine->remark(crossed);
      if (!same(rx, itsTx) && !same(tx, itsRx)) continue;
      if (!g.device) one.machine->remark("The sensor at " + name + pins + " has no supply. It needs " + (g.type->lowest > 4 ? "5 V" : "VCC") + " and GND.");
      if (std::abs(port.baud / g.type->uart.baud - 1) > 0.03) one.machine->remark("The sensor at " + name + " speaks with " + std::to_string(std::lround(g.type->uart.baud)) + " baud, but the program with " + std::to_string(std::lround(port.baud)) + ".");
    }
    for (const One &other : boards_)
      for (const mcu::Machine::Port &its : other.machine->ports())
        if (&other != &one && same(tx, netOf(other, its.tx))) one.machine->remark(crossed);
  }
}

double Boards::run(double until, const std::function<bool()> &goOn) {
  const auto nanoseconds = [](const One &one, double time) { return static_cast<mcu::Nanoseconds>(std::llround((time - one.start) * 1e9)); };
  // True if this one has nothing more to do before that time.
  const auto runOne = [&](One &one, double to) {
    while (!one.stopped) {
      switch (one.machine->run(nanoseconds(one, to), goOn ? kInstructionsPerCheck : std::numeric_limits<std::uint64_t>::max())) {
      case Stop::Time: return true;
      case Stop::Ended:
        one.stopped = one.ended = true;
        wireless_->reset(one.item, one.time());
        break;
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
  if (nextRadio() != net::kNever) until = std::min(until, static_cast<double>(nextRadio()) * 1e-9);
  double done = -std::numeric_limits<double>::infinity();
  net::Network &network = wireless_->network();
  for (;;) {
    double to = until;
    const bool several = boards_.size() > 1, radio = std::any_of(boards_.begin(), boards_.end(), [](const One &one) { return one.radio; });
    double first = std::numeric_limits<double>::infinity();
    if (several || radio || network.next() != net::kNever) {
      double sleep = first;
      for (const One &one : boards_) {
        if (!one.active()) continue;
        first = std::min(first, one.time());
        sleep = std::min(sleep, one.stopped ? one.time() : one.start + static_cast<double>(std::min<mcu::Nanoseconds>(one.machine->sleepsUntil(), INT64_C(1) << 60)) * 1e-9);
      }
      // No board goes past an event of the network that is not done yet. What one of them
      // causes there comes at least net::kLeast later, so one alone may go on that far.
      network.advance(nanosecondsAt(std::min(first, until)) + 1); // times are rounded to one nanosecond
      const double apart = several ? kApart : static_cast<double>(net::kLeast) * 1e-9;
      if (several || radio) to = std::min(until, std::max({sleep, first + apart, done + (several ? kApart : 0)}));
      if (network.next() != net::kNever) to = std::min(to, static_cast<double>(network.next()) * 1e-9);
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

mcu::Reply Boards::exchangeSpi(const One &one, const mcu::Transfer &transfer, double now) {
  const auto pinOf = [&](int gpio) { return static_cast<std::size_t>(std::find(one.type->pins.begin(), one.type->pins.end(), gpio) - one.type->pins.begin()); };
  const auto netOf = [&](int gpio) { return pinOf(gpio) < one.nets.size() ? one.nets[pinOf(gpio)] : Circuit::kOpen; };
  const std::uint32_t clock = netOf(transfer.sck), in = netOf(transfer.miso), out = netOf(transfer.mosi);
  const std::string sck = "SCK (GPIO " + std::to_string(transfer.sck) + ")", miso = "MISO (GPIO " + std::to_string(transfer.miso) + ")", mosi = "MOSI (GPIO " + std::to_string(transfer.mosi) + ")";
  mcu::Reply reply;
  // Without an answer it reads the level that the wire has.
  reply.in.assign(transfer.out.size(), pinOf(transfer.miso) < one.levels.size() && one.levels[pinOf(transfer.miso)] ? 0xFF : 0);
  std::vector<Gadget *> there, meant;
  bool dark = false;
  for (Gadget &g : devices_) {
    const devices::DeviceType::Spi &pins = g.type->spi;
    if (pins.clock == devices::DeviceType::kNone || clock == Circuit::kOpen || g.nets[pins.clock] != clock) continue;
    there.push_back(&g);
    dark = dark || !g.device;
    if (g.device && g.device->isSelected()) meant.push_back(&g);
  }
  if (meant.empty()) {
    if (there.empty()) reply.note = "No chip for SPI is connected to " + sck + ".";
    else if (dark) reply.note = "A chip for SPI at " + sck + " has no supply. It needs VCC and GND.";
    else if (std::any_of(there.begin(), there.end(), [](const Gadget *g) { return g->nets[g->type->spi.select] == Circuit::kOpen; })) reply.note = "The CS pin of the chip at " + sck + " is not connected, so it never answers.";
    else reply.note = "SPI sends, but no chip is selected. Its CS pin must be LOW during that: digitalWrite(cs, LOW), and HIGH again after it.";
    return reply;
  }
  if (meant.size() > 1) reply.note = std::to_string(meant.size()) + " chips for SPI are selected at once, so their answers mix. Only one CS pin can be LOW.";
  std::fill(reply.in.begin(), reply.in.end(), std::uint8_t{0xFF});
  for (Gadget *g : meant) {
    const devices::DeviceType::Spi &pins = g->type->spi;
    const devices::World world = g->world(now);
    const bool hears = pins.in != devices::DeviceType::kNone, answers = pins.out != devices::DeviceType::kNone; // a display only listens
    const bool isHeard = answers && in != Circuit::kOpen && g->nets[pins.out] == in, toIt = !hears || (out != Circuit::kOpen && g->nets[pins.in] == out);
    if (reply.note.empty()) {
      if (hears && answers && in != Circuit::kOpen && out != Circuit::kOpen && g->nets[pins.in] == in && g->nets[pins.out] == out) reply.note = "MISO and MOSI are swapped: the output of the chip belongs to " + miso + ", and its input to " + mosi + ".";
      else if (!isHeard && answers) reply.note = "The output of the chip is not connected to " + miso + ".";
      else if (!toIt) reply.note = "The input of the chip is not connected to " + mosi + ".";
      else if ((pins.modes >> transfer.mode & 1) == 0) reply.note = "This chip does not understand SPI_MODE" + std::to_string(transfer.mode) + ", so the bits are in the wrong places. Use SPI_MODE0.";
      else if (transfer.hertz > g->device->fastest(world) * 1.001) {
        char text[128];
        std::snprintf(text, sizeof text, "SPI runs with %.3g MHz, but this chip can follow only up to %.3g MHz with its supply.", transfer.hertz / 1e6, g->device->fastest(world) / 1e6);
        reply.note = text;
      } else {
        reply.note = g->device->trouble(world);
      }
    }
    // In a mode that does not fit, both sides look one bit too late.
    const bool late = (pins.modes >> transfer.mode & 1) == 0;
    const auto turned = [&](std::uint8_t byte) {
      if (!transfer.lowFirst) return byte;
      std::uint8_t other = 0;
      for (int bit = 0; bit < 8; ++bit) other = static_cast<std::uint8_t>(other << 1 | (byte >> bit & 1));
      return other;
    };
    unsigned sent = 0, got = 0;
    for (std::size_t i = 0; i < transfer.out.size(); ++i) {
      sent = sent << 8 | turned(transfer.out[i]);
      got = got << 8 | g->device->exchange(world, static_cast<std::uint8_t>(toIt ? sent >> (late ? 1 : 0) & 0xFF : 0));
      if (isHeard) reply.in[i] = static_cast<std::uint8_t>(reply.in[i] & turned(static_cast<std::uint8_t>(got >> (late ? 1 : 0) & 0xFF)));
      else if (answers) reply.in[i] = 0;
    }
  }
  return reply;
}

mcu::Reply Boards::sendLights(const One &one, const mcu::Transfer &transfer, double now, const std::vector<analog::Part> &parts) {
  constexpr double kMostOhms = 4700; // more makes the edges too slow
  const auto pin = static_cast<std::size_t>(std::find(one.type->pins.begin(), one.type->pins.end(), transfer.mosi) - one.type->pins.begin());
  mcu::Reply reply{mcu::Reply::Kind::NoAnswer};
  // The usual resistor between a pin and DIN changes nothing.
  const auto isJoined = [&](std::uint32_t a, std::uint32_t b) {
    if (a == Circuit::kOpen || b == Circuit::kOpen) return false;
    return a == b || std::any_of(parts.begin(), parts.end(), [&](const analog::Part &p) {
             return p.type->id == "resistor" && p.values[0] <= kMostOhms && ((p.nets[0] == a && p.nets[1] == b) || (p.nets[0] == b && p.nets[1] == a));
           });
  };
  struct Wire {
    std::uint32_t net;
    std::size_t from; // the bytes before are used up
  };
  std::vector<Wire> wires{{pin < one.nets.size() ? one.nets[pin] : Circuit::kOpen, 0}};
  std::vector<const Gadget *> done; // the last one can lead back to the first
  for (std::size_t i = 0; i < wires.size(); ++i) {
    const Wire wire = wires[i];
    for (Gadget &g : devices_) {
      const devices::LightPins &pins = g.type->lights;
      if (pins.in == devices::DeviceType::kNone) continue;
      if (i == 0 && done.empty() && isJoined(wire.net, g.nets[pins.out])) reply.note = "GPIO " + std::to_string(transfer.mosi) + " is connected to DOUT of the LEDs. It belongs to DIN, at the other end.";
      if (!isJoined(wire.net, g.nets[pins.in]) || std::find(done.begin(), done.end(), &g) != done.end()) continue;
      done.push_back(&g);
      if (std::exchange(reply.kind, mcu::Reply::Kind::Done) == mcu::Reply::Kind::NoAnswer) reply.note.clear();
      if (!g.device) {
        reply.note = "The LEDs at GPIO " + std::to_string(transfer.mosi) + (i > 0 ? ", or some behind them, have" : " have") + " no supply. They need 5 V and GND.";
        continue;
      }
      const std::size_t taken = g.device->lights(g.world(now), std::span(transfer.out).subspan(wire.from));
      if (wire.from + taken < transfer.out.size() && g.nets[pins.out] != Circuit::kOpen) wires.push_back({g.nets[pins.out], wire.from + taken});
    }
  }
  return reply;
}

mcu::Reply Boards::exchange(const One &one, const mcu::Transfer &transfer, double now) {
  if (transfer.isSpi) return exchangeSpi(one, transfer, now);
  using Kind = mcu::Reply::Kind;
  const auto pinOf = [&](int gpio) { return static_cast<std::size_t>(std::find(one.type->pins.begin(), one.type->pins.end(), gpio) - one.type->pins.begin()); };
  const std::size_t sdaPin = pinOf(transfer.sda), sclPin = pinOf(transfer.scl);
  const std::uint32_t sda = sdaPin < one.nets.size() ? one.nets[sdaPin] : Circuit::kOpen, scl = sclPin < one.nets.size() ? one.nets[sclPin] : Circuit::kOpen;
  const std::string both = "SDA (GPIO " + std::to_string(transfer.sda) + ") and SCL (GPIO " + std::to_string(transfer.scl) + ")";
  // The two wires, and those behind the ways of a switch that are open.
  using Wires = std::pair<std::uint32_t, std::uint32_t>;
  const auto areWires = [](const Wires &w) { return w.first != Circuit::kOpen && w.second != Circuit::kOpen; };
  const auto isOn = [&](const Gadget &g, const Wires &w) { return g.type->sda != devices::DeviceType::kNone && areWires(w) && g.nets[g.type->sda] == w.first && g.nets[g.type->scl] == w.second; };
  std::vector<Wires> reached{{sda, scl}}, closed;
  for (std::size_t i = 0; i < reached.size(); ++i)
    for (const Gadget &g : devices_) {
      if (g.type->ways == devices::DeviceType::kNone || !g.device || !isOn(g, reached[i])) continue;
      for (std::uint32_t way = 0; way < g.type->wayCount; ++way) {
        const Wires wires{g.nets[g.type->ways + 2 * way], g.nets[g.type->ways + 2 * way + 1]};
        const bool isOpen = (g.device->openWays() >> way & 1) != 0;
        if (areWires(wires) && std::find(reached.begin(), reached.end(), wires) == reached.end()) (isOpen ? reached : closed).push_back(wires);
      }
    }
  std::vector<Gadget *> asked, others;
  bool swapped = false, dark = false, isBehind = false;
  for (Gadget &g : devices_) {
    if (g.type->sda == devices::DeviceType::kNone) continue;
    const auto is = [&](const Wires &w) { return isOn(g, w); };
    swapped = swapped || std::any_of(reached.begin(), reached.end(), [&](const Wires &w) { return isOn(g, {w.second, w.first}); });
    if (g.device && g.device->address(g.world(now)) == transfer.address && std::any_of(closed.begin(), closed.end(), is)) isBehind = true;
    if (std::none_of(reached.begin(), reached.end(), is)) continue;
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
    if (isBehind) return reply.note = hex(transfer.address) + " is behind a way of the TCA9548A that is closed. Open it first with selectChannel().", reply;
    reply.note = "Nobody has the I\u00B2C address " + hex(transfer.address) + " at " + both + ". ";
    if (others.empty()) return reply.note += "No sensor is connected to both of them.", reply;
    reply.note += "There ";
    reply.note += others.size() == 1 ? "is " : "are ";
    for (std::size_t i = 0; i < others.size(); ++i) reply.note += (i == 0 ? "" : ", ") + hex(others[i]->device->address(others[i]->world(now)));
    reply.note += ".";
    return reply;
  }
  const bool reads = transfer.in > 0;
  std::vector<Gadget *> listening;
  for (Gadget *g : asked)
    if (g->device->start(g->world(now), reads)) listening.push_back(g);
  if (listening.size() > 1) reply.note = std::to_string(listening.size()) + " sensors have the I\u00B2C address " + hex(transfer.address) + ", so their answers mix. Choose another one with the values of the sensor.";
  if (listening.empty()) {
    reply.kind = Kind::NoAnswer;
    reply.note = asked[0]->device->trouble(asked[0]->world(now));
    return reply;
  }
  if (reply.note.empty()) reply.note = listening[0]->device->trouble(listening[0]->world(now));
  for (const std::uint8_t byte : transfer.out) {
    bool taken = false;
    for (Gadget *g : listening) taken = g->device->write(g->world(now), byte) || taken;
    if (!taken) return reply.kind = Kind::Refused, reply;
    ++reply.taken;
  }
  for (std::size_t i = 0; i < transfer.in; ++i) {
    std::uint8_t byte = 0xFF; // each of them can only pull the wire LOW
    for (Gadget *g : listening) byte = static_cast<std::uint8_t>(byte & g->device->read(g->world(now)));
    reply.in.push_back(byte);
  }
  return reply;
}

bool Boards::answer(double now, const analog::Simulator &analog) {
  const analog::Solution &solution = analog.solution();
  bool changed = false;
  for (Gadget &g : devices_) changed = std::exchange(g.fresh, false) || changed;
  for (Converter &c : converters_) changed = std::exchange(c.stale, false) || changed;
  changed = deliver(now) || changed;
  for (Gadget &g : devices_)
    while (g.device && g.device->next() <= nanosecondsAt(now)) g.device->proceed(g.world(now)), changed = true;
  for (One &one : boards_) {
    // The enable pin starts the processor again.
    if (one.mustStart()) {
      const std::vector<bool> levels = one.levels;
      if (one.held) begin(one, now), one.levels = levels;
      else one.held = true, wireless_->reset(one.item, now);
      changed = true;
      continue;
    }
    changed = std::exchange(one.stale, false) || changed;
    if (one.held || !one.stopped || one.time() > now + 1e-10) continue;
    one.stopped = false;
    if (const mcu::Transfer *transfer = one.machine->transfer()) {
      // Other colours need another current, and the pin can have been an input before.
      changed = changed || transfer->isLights;
      one.machine->answer(transfer->isLights ? sendLights(one, *transfer, now, analog.parts()) : exchange(one, *transfer, now));
      for (Gadget &g : devices_)
        if (g.device) sendOut(g, now);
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

double Boards::current(ItemId item) const {
  const auto one = std::find_if(boards_.begin(), boards_.end(), [item](const One &o) { return o.item == item; });
  return one == boards_.end() ? 0 : one->amperes;
}

bool Boards::allAsleep() const {
  return !boards_.empty() && std::all_of(boards_.begin(), boards_.end(), [](const One &one) { return one.held || one.machine->sleeping() == 2; });
}

mcu::Machine *Boards::machine(ItemId item) {
  const auto it = std::find_if(boards_.begin(), boards_.end(), [item](const One &one) { return one.item == item; });
  return it == boards_.end() ? nullptr : &*it->machine;
}

} // namespace io
