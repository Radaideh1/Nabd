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
  double duty = 0.5;  // of a square wave: how much of each period is the upper half
  int steps = 128;    // at least so many in each period, if they can matter
  bool operator==(const Wave &) const = default;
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
  bool operator==(const Channel &) const = default;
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
  // Two inductors in one field, such as the windings of a transformer. A current
  // that rises into `a1` makes `a2` positive against `b2`. `coupling` is below 1.
  virtual void coupled(std::uint32_t a1, std::uint32_t b1, double henries1, std::uint32_t a2, std::uint32_t b2, double henries2, double coupling) = 0;
  virtual void diode(std::uint32_t anode, std::uint32_t cathode, const Diode &diode) = 0;
  // Half of a bipolar transistor. All of the current passes the emitter side of
  // the junction, but this share of it goes over the collector, and only the
  // rest over the base. The base is the anode (NPN) or the cathode (PNP).
  virtual void junction(std::uint32_t base, std::uint32_t emitter, std::uint32_t collector, const Diode &diode, double share, bool pnp) = 0;
  virtual void channel(std::uint32_t gate, std::uint32_t drain, std::uint32_t source, const Channel &channel) = 0; // no current in the gate
  // A current from one end to the other that follows the voltage between two more
  // ends, which take no current: `siemens` amperes for each volt. Its ends must
  // also be joined by something else, or they are not determined.
  virtual void transfer(std::uint32_t plus, std::uint32_t minus, std::uint32_t from, std::uint32_t to, double siemens) = 0;
  // A contact that moves when the voltage between two other ends, in any direction,
  // reaches `on`, and goes back when it falls to `off`. Below 0 it never goes
  // back. That voltage must not jump: a capacitor or an inductor has to decide it.
  virtual void contact(std::uint32_t plus, std::uint32_t minus, double on, double off, std::uint32_t a, std::uint32_t b, double ohms, bool closedAtRest) = 0;
  // The voltage between these two becomes PartResult::shown.
  virtual void show(std::uint32_t plus, std::uint32_t minus) = 0;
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

// What something outside of the analog circuit, such as a program, does with a pin.
struct Drive {
  enum class Kind : std::uint8_t {
    None,     // nothing
    Volts,    // gives this voltage
    Pulses,   // gives this voltage for `duty` of each period, else 0
    PullUp, PullDown,
    Current,  // takes this one, out of the pin
  };
  Kind kind = Kind::None;
  double volts = 0, frequency = 0, duty = 0, amperes = 0;
  bool operator==(const Drive &) const = default;
};

// Instance of a part in a circuit.
struct PartType;
struct Part {
  static constexpr std::uint32_t kOpen = 0xFFFFFFFFu;

  const PartType *type = nullptr;
  std::vector<double> values = {}; // one for each parameter of the type
  double setting = 0;         // see Setting
  std::vector<std::uint32_t> nets = {}; // for each pin; kOpen if not connected
  std::vector<Drive> drives = {};  // for each pin of a board or a device; none if empty
  std::vector<double> more = {};   // where the other sliders stand, see PartType::more
  bool operator==(const Part &) const = default;
};

struct PartResult {
  // Empty for a pin whose voltage is not determined.
  std::vector<std::optional<double>> voltages = {};
  // Into the part, for each pin. Empty if not known, as for a closed switch.
  std::vector<double> currents = {};
  std::optional<double> shown = {}; // see Builder::show()
  bool moved = false;          // the contacts of the part are not at rest

  std::optional<double> voltage() const; // from pin 1 to pin 0
  std::optional<double> power() const;   // positive if the part takes energy
};

// What the user can change while the circuit runs.
enum class Setting : std::uint8_t {
  None,
  Switch,  // 1 is closed
  Slider,  // from 0 to 1
  Button,  // 1 as long as it is held
  Keys,    // a bit for each key that is held: 1, 2, 4, 8 ...
};

// What a slider stands for, for example the light on a sensor.
struct Quantity {
  const char *name = "";
  const char *unit = "";
  double low = 0, high = 100;
  bool powers = false; // equal steps multiply the value
  unsigned start = 50; // percent
  bool named = false;  // its name is worth showing beside the value
};

// Something to tell about a part with more than two pins.
struct Measure {
  const char *name;
  std::uint32_t pin;
  std::uint32_t from = Part::kOpen; // the voltage is counted from there; kOpen: the current of the pin
};

struct PartType {
  std::string_view id = {};
  std::uint32_t pins = 2;
  std::span<const Parameter> parameters = {};
  void (*build)(const Part &, Builder &) = nullptr;
  Setting setting = Setting::None;
  // For meters and motors: what they show, and its unit.
  std::optional<double> (*reading)(const Part &, const PartResult &) = nullptr;
  const char *readingUnit = "";
  // For parts that too much current destroys: 1 is the most they stand.
  double (*load)(const Part &, const PartResult &) = nullptr;
  std::span<const Measure> measures = {};
  Quantity quantity = {}; // for a slider
  std::span<const Quantity> more = {}; // for parts with several sliders: those after the first
  // Its sources are only inside, to describe how it behaves. Without others it does
  // nothing, so a missing ground is not worth a message.
  bool needsSupply = false;
  bool startsOn = false;   // of a switch: closed when it is new
  bool manyLights = false; // the current of each pin is worth showing

  std::size_t sliders() const { return setting == Setting::Slider ? 1 + more.size() : 0; }
  const Quantity &quantityOf(std::size_t slider) const { return slider == 0 ? quantity : more[slider - 1]; }
};

// The value of the quantity where a slider stands.
double chosen(const Part &part, std::size_t slider = 0);

std::span<const PartType> partTypes();
// Not in partTypes(), because nobody draws them: a digital output and a digital
// pull resistor, seen from the analog side. The setting is 0 or 1 for the level,
// and kReleased while the output does not drive.
inline constexpr double kLogicVolts = 5, kReleased = 2;
const PartType &logicOutput();
const PartType &logicPull();
const PartType *findPartType(std::string_view id); // null if unknown

} // namespace analog
