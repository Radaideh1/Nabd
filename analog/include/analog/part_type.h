// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace analog {

// A voltage that repeats itself.
struct Wave {
  enum class Shape : std::uint8_t { Sine, Square }; // both start with their upper half
  Shape shape = Shape::Sine;
  double offset = 0, amplitude = 0, frequency = 1;
};

// Lets a current through in one direction. It carries `amperes` at `volts`.
struct Diode {
  double volts, amperes;
  double emission; // 1 to 2: how slowly the current rises with the voltage
  double ohms;     // resistance in line, above 0 and with less than `volts` at `amperes`
};

// The way between drain and source of a field-effect transistor.
struct Channel {
  double threshold;   // volts from gate to source; below 0 for a p-channel
  double strength;    // amperes for a square volt
  double lengthening; // more current for each volt at the drain
};

// Ideal elements that parts are made of. The solver knows only these, so a new
// part does not change it. An end is a pin of the part or an inner node.
class Builder {
public:
  virtual ~Builder() = default;
  virtual std::uint32_t innerNode() = 0;
  virtual void resistor(std::uint32_t a, std::uint32_t b, double ohms) = 0; // 0 ohms: the same as join()
  virtual void voltage(std::uint32_t plus, std::uint32_t minus, double volts) = 0;
  virtual void voltage(std::uint32_t plus, std::uint32_t minus, const Wave &wave) = 0;
  virtual void capacitor(std::uint32_t a, std::uint32_t b, double farads) = 0; // empty at the start
  virtual void inductor(std::uint32_t a, std::uint32_t b, double henries) = 0; // without current at the start
  virtual void diode(std::uint32_t anode, std::uint32_t cathode, const Diode &diode) = 0;
  // Half of a bipolar transistor. All of the current passes the emitter side of
  // the junction, but this share of it goes over the collector, and only the
  // rest over the base. The base is the anode (NPN) or the cathode (PNP).
  virtual void junction(std::uint32_t base, std::uint32_t emitter, std::uint32_t collector, const Diode &diode, double share, bool pnp) = 0;
  virtual void channel(std::uint32_t gate, std::uint32_t drain, std::uint32_t source, const Channel &channel) = 0; // no current in the gate
  virtual void current(std::uint32_t from, std::uint32_t to, double amperes) = 0; // direction inside the part
  virtual void join(std::uint32_t a, std::uint32_t b) = 0;
  virtual void ground(std::uint32_t a) = 0;
};

// A number that the user can choose, in SI units.
struct Parameter {
  const char *name;
  const char *unit;
  double standard, low, high;
  bool important = false; // worth showing on the drawing even with the standard value
  const char *note = "";  // for the user who chooses the value
};

// Instance of a part in a circuit.
struct PartType;
struct Part {
  static constexpr std::uint32_t kOpen = 0xFFFFFFFFu;

  const PartType *type = nullptr;
  std::vector<double> values; // one for each parameter of the type
  double setting = 0;         // see Setting
  std::vector<std::uint32_t> nets; // for each pin; kOpen if not connected
  bool operator==(const Part &) const = default;
};

struct PartResult {
  // Empty for a pin whose voltage is not determined.
  std::vector<std::optional<double>> voltages;
  // Into the part, for each pin. Empty if not known, as for a closed switch.
  std::vector<double> currents;

  std::optional<double> voltage() const; // from pin 1 to pin 0
  std::optional<double> power() const;   // positive if the part takes energy
};

// What the user can change while the circuit runs.
enum class Setting : std::uint8_t {
  None,
  Switch,  // 1 is closed
  Slider,  // from 0 to 1
};

// Something to tell about a part with more than two pins.
struct Measure {
  const char *name;
  std::uint32_t pin;
  std::uint32_t from = Part::kOpen; // the voltage is counted from there; kOpen: the current of the pin
};

struct PartType {
  std::string_view id;
  std::uint32_t pins = 2;
  std::span<const Parameter> parameters;
  void (*build)(const Part &, Builder &) = nullptr;
  Setting setting = Setting::None;
  // For meters: what they show, and its unit.
  std::optional<double> (*reading)(const PartResult &) = nullptr;
  const char *readingUnit = "";
  // For parts that too much current destroys: 1 is the most they stand.
  double (*load)(const Part &, const PartResult &) = nullptr;
  std::span<const Measure> measures = {};
};

std::span<const PartType> partTypes();
// Not in partTypes(), because nobody draws them: a digital output and a digital
// pull resistor, seen from the analog side. The setting is 0 or 1 for the level,
// and kReleased while the output does not drive.
inline constexpr double kLogicVolts = 5, kReleased = 2;
const PartType &logicOutput();
const PartType &logicPull();
const PartType *findPartType(std::string_view id); // null if unknown

} // namespace analog
