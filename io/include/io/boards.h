// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "analog/solver.h"
#include "devices/device.h"
#include "io/circuit.h"
#include "io/wireless.h"
#include "mcu/machine.h"
#include "net/air.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace io {

// A board that the user can place: which pin of the drawing is which one of the
// processor.
struct BoardType {
  std::string_view part = {}; // id of its analog::PartType
  const mcu::Board &board;
  std::span<const int> pins = {}; // for each pin of the part: the number for the program, or kNoGpio
  std::uint32_t enable;      // the pin that holds the processor in reset, or kNoEnable
  int led;                   // number of the pin with a plain LED on the board, or kNoGpio
  bool ledOnLow = false;     // it lights while the pin is LOW
  std::uint32_t volts3 = 0, volts5 = 0; // the pins of its supply
  static constexpr std::uint32_t kNoEnable = UINT32_MAX;
};
inline constexpr int kNoGpio = -1;
const BoardType *findBoard(std::string_view part); // null for all other types

// The processors in a circuit, and the sensors that talk to them. Each has a time
// of its own, which Bridge keeps together with that of the circuit.
class Boards {
public:
  // For each board that has a program without mistakes.
  using Programs = std::map<ItemId, std::shared_ptr<const mcu::Program>>;

  // Those that stay the same go on; one with another program starts at `now`.
  void set(const Circuit &circuit, const Programs &programs, double now);
  void restart(double now); // all of them
  bool empty() const { return boards_.empty() && devices_.empty() && converters_.empty() && !wireless_->hasParts(); }

  // Puts what the pins do now into the analog parts.
  void drive(std::vector<analog::Part> &parts) const;
  // The voltages between which the inputs keep their level.
  void addLimits(std::vector<analog::Limit> &limits) const;
  void takeLevels(const analog::Simulator &analog);

  // Lets all of them run, but not much beyond the first moment that needs the
  // circuit. Returns that moment, or `until`. Asks `goOn` now and then, and
  // returns early when it says no.
  double run(double until, const std::function<bool()> &goOn);
  // An enable pin or the supply of a sensor changed: answer() has to be called before run().
  bool mustStart() const;
  // Does what they wait for at this moment. True if pins changed.
  bool answer(double now, const analog::Simulator &analog);

  // What a part keeps without power, see Component::memory. It is known before the part
  // is there, and still after it is gone. No bytes: as good as new.
  void setMemory(ItemId item, std::vector<std::uint8_t> bytes);
  std::vector<std::uint8_t> memory(ItemId item) const;
  void forgetAll() { memories_.clear(); if (boards_.empty()) wireless_ = std::make_unique<Wireless>(); } // before another project

  mcu::Machine *machine(ItemId item); // null without a program
  const mcu::Machine *machine(ItemId item) const { return const_cast<Boards *>(this)->machine(item); }

  // The network that the boards and the parts without pins share.
  Wireless &wireless() { return *wireless_; }
  const Wireless &wireless() const { return *wireless_; }

  // What a board takes now, at 3.3 V: the processor with its radio, and its pins.
  double current(ItemId item) const;
  bool allAsleep() const; // every board that runs is in a deep sleep

  // Whether a sensor has the voltage that it needs; empty for all other parts.
  std::optional<bool> hasPower(ItemId item) const;
  // How far a servo or a stepper motor has turned, in degrees with the clock.
  std::optional<double> turn(ItemId item, double now) const;
  std::optional<double> speed(ItemId item, double now) const; // of what turns without end, in turns per minute
  // Why a device has power and does nothing; empty for all others.
  std::string_view trouble(ItemId item, double now) const;
  // What a display shows; empty without power and for all other parts.
  std::optional<devices::Picture> picture(ItemId item, double now) const;

private:
  struct Gadget { // a sensor, a display, a servo ...
    ItemId item;
    std::size_t part;
    const devices::DeviceType *type;
    std::vector<std::uint32_t> nets = {};
    std::unique_ptr<devices::Device> device = {}; // null without power
    std::uint32_t levels = 0, told = 0; // a bit for each pin that it listens to: HIGH, and whether it knows
    double turn = 0; // where it stood when it lost its power
    bool fresh = false; // the power came or went, so its wires changed
    std::vector<double> felt = {}, values = {};
    std::vector<std::optional<double>> volts = {};
    devices::World world(double now) const;
    bool listens(std::size_t pin) const { return pin < nets.size() && pin < 32 && (type->listens >> pin & 1) != 0 && nets[pin] != Circuit::kOpen; }
    bool isHigh(std::size_t pin) const { return (levels >> pin & 1) != 0; }
  };
  const Gadget *find(ItemId item) const;
  void takeLevels(Gadget &gadget, const analog::Simulator &analog);
  void sleep(Gadget &gadget, double now); // the power goes
  void store(const Gadget &gadget);
  struct One {
    ItemId item;
    std::size_t part; // in the analog circuit
    const BoardType *type;
    std::vector<std::uint32_t> nets = {};
    std::shared_ptr<const mcu::Program> program = {};
    std::optional<mcu::Machine> machine = {};
    double start = 0;
    bool held = false; // by the enable pin
    bool stopped = false; // it waits for answer()
    bool ended = false;   // by a mistake
    std::vector<bool> levels = {}; // of each pin
    bool radio = false;       // its program could use it
    unsigned opened = 0;      // so many serial ports are already checked
    bool usb = true;          // else its current comes from what is wired to it
    bool powered = true;
    bool stale = false;       // the current that it takes changed
    double amperes = 0;       // taken at 3.3 V
    bool holds() const { return !powered || (type->enable < levels.size() && !levels[type->enable]); }
    bool mustStart() const { return held != holds(); }
    bool active() const { return !held && (!ended || stopped); }
    double time() const { return start + static_cast<double>(machine->time()) * 1e-9; }
  };
  void begin(One &one, double now);
  // Lets the sensors on these two wires answer.
  mcu::Reply exchange(const One &one, const mcu::Transfer &transfer, double now);
  // Colours for the LEDs at a pin, and for those behind them.
  mcu::Reply sendLights(const One &one, const mcu::Transfer &transfer, double now, const std::vector<analog::Part> &parts);
  mcu::Reply exchangeSpi(const One &one, const mcu::Transfer &transfer, double now);
  // Tells the program when a serial port is connected in a way that cannot work.
  void checkPorts(One &one);
  std::unique_ptr<Wireless> wireless_ = std::make_unique<Wireless>(); // the machines point into it
  // A switching converter: what it takes from its input follows from what its
  // output gives. Calculated from the last solution.
  struct Converter {
    std::size_t part = 0;
    double amperes = 0;
    bool stale = false;
  };
  std::vector<Converter> converters_;
  std::vector<One> boards_;
  std::vector<Gadget> devices_;
  net::Air air_;
  struct Wired { // a frame on a bus, until its last bit
    std::int64_t end;
    ItemId from;
    devices::Waves waves;
  };
  std::vector<Wired> frames_;
  std::int64_t nextRadio() const; // when something arrives, through the air or a bus
  void sendOut(Gadget &gadget, double now); // what it began to send by radio
  bool deliver(double now);                 // what has arrived
  std::map<ItemId, std::vector<std::uint8_t>> memories_; // of all that has no power now
};

} // namespace io
