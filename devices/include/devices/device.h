// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace devices {

using Nanoseconds = std::int64_t;
inline constexpr Nanoseconds kNever = std::numeric_limits<Nanoseconds>::max();
inline constexpr Nanoseconds kMicrosecond = 1000, kMillisecond = 1'000'000, kSecond = 1'000'000'000;

// What is around a device at this moment.
struct World {
  Nanoseconds now = 0;
  std::span<const double> felt = {};   // what its sliders stand for, in SI-like units of the slider
  std::span<const double> values = {}; // its parameters
  std::span<const std::optional<double>> volts = {}; // of its pins, counted from its ground
};

// What a display shows at this moment, dot by dot.
struct Picture {
  int width = 0, height = 0;         // in dots
  int cellWidth = 0, cellHeight = 0; // of a letter, with a gap after it; 0 without gaps
  std::vector<std::uint8_t> dots = {};    // line by line: 1 is on
  double on = 1, off = 0;            // how clearly both kinds can be seen
  bool lit = false;                  // there is light behind it
  // Of digits each dot is a whole one: a bit for each segment A to G and the point,
  // from the lowest on. In colours `dots` stays empty.
  enum class Kind : std::uint8_t { Dots, Segments, Colours } kind = Kind::Dots;
  std::vector<std::uint32_t> colours = {}; // for each dot: 0xRRGGBB
  bool operator==(const Picture &) const = default;
};

// One transmission by radio, see net::Air.
struct Waves {
  double hertz = 0, bandwidth = 0;
  int spreading = 7, sync = 0x12;
  double dbm = 0;
  Nanoseconds airtime = 0;
  std::string bytes = {};
  bool wired = false; // on two wires instead of through the air; `hertz` is the bit rate
};

// The inner life of a chip that has power. It is made when the power comes and
// forgotten when it goes. The same calls at the same times always give the same.
class Device {
public:
  virtual ~Device() = default;

  // --- I2C, one byte at a time ---
  virtual int address(const World &) const { return -1; }
  virtual bool start(const World &, bool /*read*/) { return true; } // false: it does not answer now
  virtual bool write(const World &, std::uint8_t) { return true; }  // false: refused
  virtual std::uint8_t read(const World &) { return 0xFF; }

  // --- SPI, one byte at a time, the highest bit first ---
  virtual bool isSelected() const { return false; } // its CS pin is LOW
  virtual std::uint8_t exchange(const World &, std::uint8_t) { return 0xFF; }
  virtual double fastest(const World &) const { return std::numeric_limits<double>::infinity(); } // clock, in hertz

  // --- Strips of LEDs: all bytes at once. Returns how many it keeps, the others go on ---
  virtual std::size_t lights(const World &, std::span<const std::uint8_t>) { return 0; }

  // --- Radio through the air ---
  virtual std::optional<Waves> sent() { return std::nullopt; } // what it began to send since the last call
  virtual void hear(const World &, const Waves &, double /*rssi*/, double /*snr*/) {}

  // Of a bus: whether it takes part with this bit rate, and whether what it sent reached someone.
  virtual bool hearsBus(double /*rate*/) const { return false; }
  virtual void delivered(const World &, bool /*anyone*/) {}

  // Of a switch for I2C: a bit for each of its ways that is open now.
  virtual std::uint32_t openWays() const { return 0; }

  // Empty for all that is no display.
  virtual std::optional<Picture> picture(const World &) const { return std::nullopt; }

  // --- Wires that it listens to and drives by itself ---
  enum class Line : std::uint8_t { Released, Low, High, PulledUp }; // the last one is weak
  virtual Line line(std::uint32_t /*pin*/) const { return Line::Released; }
  // Also called when the device itself moved the wire. Line() must not change here,
  // only in proceed().
  virtual void setLevel(const World &, std::uint32_t /*pin*/, bool /*high*/) {}
  // The voltage that it puts on a wire, if it is one between LOW and HIGH.
  virtual std::optional<double> output(std::uint32_t /*pin*/) const { return std::nullopt; }
  // The current that it takes out of a wire by itself; below 0 it gives.
  virtual double amperes(std::uint32_t /*pin*/) const { return 0; }
  virtual void sense(const World &) {} // whenever voltages may have changed
  virtual Nanoseconds next() const { return kNever; } // when it does something
  virtual void proceed(const World &) {}              // at that time

  // What stays without power, see DeviceType::keeps. A new device of this place gets
  // it back before anything else. The bytes can come from a damaged file; none at all
  // mean one that is as good as new.
  virtual std::vector<std::uint8_t> memory() const { return {}; }
  virtual void remember(std::span<const std::uint8_t>) {}

  // Of what turns: degrees with the clock, also more than one turn. They stay when
  // the power goes: the next device of this place gets them back.
  virtual std::optional<double> turn(const World &) const { return std::nullopt; }
  virtual void resume(double /*degrees*/) {}
  // Of what turns without end: turns in a minute, below 0 in the other direction.
  virtual std::optional<double> speed(const World &) const { return std::nullopt; }

  // Why it has power and does nothing; empty if all is well.
  virtual std::string_view trouble(const World &) const { return {}; }
};

inline constexpr std::uint32_t kNoPin = UINT32_MAX;
struct SpiPins {
  std::uint32_t clock = kNoPin, in = kNoPin, out = kNoPin, select = kNoPin; // `in`: what the chip hears
  unsigned modes = 0b1001; // a bit for each that it understands
};
struct LightPins {
  std::uint32_t in = kNoPin, out = kNoPin; // colours for LEDs come in, and the rest goes out
};
struct UartPins {
  std::uint32_t rx = kNoPin, tx = kNoPin; // `rx`: what the sensor hears
  double baud = 9600;
};

struct DeviceType {
  static constexpr std::uint32_t kNone = kNoPin;
  std::string_view id = {}; // the same as that of its analog part
  double lowest, highest; // volts of its supply
  std::uint32_t supply, ground; // pins; kNone for what needs no supply. Voltages are counted from `ground`
  std::uint32_t sda = kNone, scl = kNone;
  std::uint32_t listens = 0; // a bit for each pin whose level matters. One that is not connected stays as the device assumes
  std::unique_ptr<Device> (*make)(std::uint64_t serial) = nullptr; // the number tells two of a kind apart
  bool turns = false; // a servo or a motor
  // Until: a clock with a battery goes on without its supply, but a reset of the whole
  // simulation brings it back to its first date.
  enum class Keeps : std::uint8_t { Nothing, UntilReset, Always } keeps = Keeps::Nothing;

  using Spi = SpiPins;
  using Uart = UartPins;
  Spi spi = {};
  Uart uart = {};
  LightPins lights = {};
  std::uint32_t ways = kNone; // of a switch for I2C: the first of its pins SD0, SC0, SD1, SC1 ...
  std::uint32_t wayCount = 0;
  std::uint32_t bus = kNone; // the first of the two pins of a wired bus
};

std::span<const DeviceType> deviceTypes();
const DeviceType *findDeviceType(std::string_view id); // null if unknown

} // namespace devices
