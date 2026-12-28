// SPDX-License-Identifier: GPL-3.0-or-later
// Parts that do something one can see, and those that switch.
#include "blocks.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace analog {
namespace {

constexpr Parameter kLamp[] = {{"Voltage", "V", 12, 0.1, 1e3, true}, {"Power", "W", 5, 1e-3, 1e4, true}};
constexpr Parameter kBuzzer[] = {{"Voltage", "V", 5, 1, 100, true}, {"Current", "A", 25e-3, 1e-3, 1}};
constexpr const char *kAtRated = "Speed without a load and current while it is held, both at the rated voltage. The slider is the load.";
constexpr Parameter kMotor[] = {{"Rated voltage", "V", 6, 0.5, 400, true}, {"Speed", "rpm", 200, 1, 1e5}, {"Current when held", "A", 0.8, 1e-3, 100, false, kAtRated}};
constexpr Parameter kFan[] = {{"Rated voltage", "V", 12, 0.5, 400, true}, {"Speed", "rpm", 2500, 1, 1e5}, {"Current when held", "A", 1.5, 1e-3, 100, false, kAtRated}};
constexpr Parameter kPump[] = {{"Rated voltage", "V", 5, 0.5, 400, true}, {"Flow", "L/min", 2, 0.01, 1e4}, {"Current when held", "A", 2, 1e-3, 100}};
constexpr Parameter kSolenoid[] = {{"Voltage", "V", 12, 0.5, 400, true}, {"Resistance", "Ω", 24, 0.1, 1e5}, {"Inductance", "H", 50e-3, 1e-6, 10}};
constexpr Parameter kRelay[] = {{"Coil voltage", "V", 5, 0.5, 400, true, "It pulls at 70 % of the coil voltage and lets go at 20 %."}, {"Coil resistance", "Ω", 70, 1, 1e5}, {"Highest current of the contacts", "A", 10, 0.01, 1e3}};
constexpr Parameter kFuse[] = {{"Rated current", "A", 0.5, 1e-3, 1e3, true, "It melts above 1.2 times this current: the more, the faster. Reset puts in a new one."}};
constexpr Parameter kColors[] = {{"Highest current of each color", "A", 20e-3, 1e-4, 1}};
constexpr Quantity kLoad{"Load", "%", 0, 100, false, 0};

constexpr Measure kColorMeasures[] = {{"Red", 0}, {"Green", 1}, {"Blue", 2}};
constexpr Measure kRelayMeasures[] = {{"Coil", 0, 1}, {"Coil", 0}, {"Contact", 2}};

void buildLamp(const Part &p, Builder &b) { b.resistor(0, 1, p.values[0] * p.values[0] / p.values[1]); }
double lampLoad(const Part &p, const PartResult &r) { return std::max(0.0, r.power().value_or(0)) / p.values[1] / 2; }

void buildBuzzer(const Part &p, Builder &b) { b.resistor(0, 1, p.values[0] / p.values[1]); }
double buzzerLoad(const Part &p, const PartResult &r) { return std::max(0.0, r.voltage().value_or(0)) / p.values[0] / 1.6; } // it has a direction

// Speed is the voltage that the turning motor gives, and its mass a capacitor.
// Friction takes a tenth of the current without a load, the load takes more.
constexpr double kFree = 0.9; // of the rated voltage, at full speed
void buildMotor(const Part &p, Builder &b) {
  constexpr double kSpinUp = 0.1, kElectric = 5e-4; // seconds
  const double ohms = p.values[0] / p.values[2];
  const std::uint32_t inside = b.innerNode(), back = b.innerNode();
  b.resistor(0, inside, ohms);
  b.inductor(inside, back, kElectric * ohms);
  b.capacitor(back, 1, kSpinUp / ohms);
  const double friction = (1 - kFree) / kFree;
  b.resistor(back, 1, ohms / (friction + p.setting / (1.02 - p.setting)));
  b.show(back, 1);
}
std::optional<double> speed(const Part &p, const PartResult &r) { return r.shown ? std::optional(*r.shown / (kFree * p.values[0]) * p.values[1]) : std::nullopt; }
double ratedLoad(const Part &p, const PartResult &r) { return std::abs(r.voltage().value_or(0)) / p.values[0] / 1.6; }

void buildSolenoid(const Part &p, Builder &b) {
  const std::uint32_t inside = b.innerNode();
  b.resistor(0, inside, p.values[1]);
  b.inductor(inside, 1, p.values[2]);
}
double solenoidLoad(const Part &p, const PartResult &r) { return r.currents.empty() ? 0 : std::abs(r.currents[0]) * p.values[1] / p.values[0] / 1.6; }

// Pins: coil, coil, common, open at rest, closed at rest.
void buildRelay(const Part &p, Builder &b) {
  constexpr double kSeconds = 4e-3, kContact = 0.05;
  const std::uint32_t inside = b.innerNode();
  b.resistor(0, inside, p.values[1]); // its voltage tells the current, which decides
  b.inductor(inside, 1, p.values[1] * kSeconds);
  b.contact(0, inside, 0.7 * p.values[0], 0.2 * p.values[0], 2, 3, kContact, false);
  b.contact(0, inside, 0.7 * p.values[0], 0.2 * p.values[0], 2, 4, kContact, true);
}
double relayLoad(const Part &p, const PartResult &r) {
  if (r.currents.empty()) return 0;
  const double contact = std::max({std::abs(r.currents[2]), std::abs(r.currents[3]), std::abs(r.currents[4])}) / p.values[2];
  return std::max(contact, std::abs(r.currents[0]) * p.values[1] / p.values[0] / 1.8);
}

// The heat is a voltage that rises with the square of the current, which two
// field-effect transistors make, one for each direction.
void buildFuse(const Part &p, Builder &b) {
  constexpr double kDrop = 0.1, kSeconds = 0.1, kMelts = 1.5; // volts and heat at the rated current
  constexpr double kSupply = 1e4, kOhms = 1e4, kThreshold = 1;
  const double ohms = kDrop / p.values[0];
  const std::uint32_t wire = b.innerNode(), top = b.innerNode(), heat = b.innerNode();
  b.resistor(0, wire, ohms);
  b.voltage(top, wire, kSupply);
  b.resistor(top, heat, kOhms);
  b.capacitor(top, heat, kSeconds / kOhms);
  for (const bool forward : {true, false}) {
    // 1 V at the gate for the rated current gives 1 V of heat.
    const std::uint32_t bias = b.innerNode(), gate = b.innerNode();
    b.voltage(bias, wire, kThreshold);
    b.resistor(gate, bias, 1e6);
    b.transfer(forward ? 0 : wire, forward ? wire : 0, bias, gate, 1e-6 / kDrop);
    b.channel(gate, heat, wire, {kThreshold, 2 / kOhms, 0});
  }
  b.contact(top, heat, kMelts, -1, wire, 1, ohms * 0.01, true);
}

void buildButton(const Part &p, Builder &b) {
  if (p.setting != 0) b.join(0, 1);
}
// Pin 0 is the common one.
void buildChangeover(const Part &p, Builder &b) { b.join(0, p.setting != 0 ? 1 : 2); }

// Pins: red, green, blue and the common cathode.
void buildColors(const Part &, Builder &b) {
  addDiode(b, 0, 3, 2, 2, 5);
  addDiode(b, 1, 3, 2.9, 2, 5);
  addDiode(b, 2, 3, 3, 2, 5);
}
double colorLoad(const Part &p, const PartResult &r) { return r.currents.empty() ? 0 : std::max({0.0, r.currents[0], r.currents[1], r.currents[2]}) / p.values[0] / 1.5; }

const PartType kTypes[] = {
    {.id = "pushcontact", .build = buildButton, .setting = Setting::Button},
    {.id = "changeover", .pins = 3, .build = buildChangeover, .setting = Setting::Switch},
    {.id = "relay", .pins = 5, .parameters = kRelay, .build = buildRelay, .load = relayLoad, .measures = kRelayMeasures},
    {.id = "fuse", .parameters = kFuse, .build = buildFuse, .needsSupply = true},
    {.id = "lamp", .parameters = kLamp, .build = buildLamp, .load = lampLoad},
    {.id = "rgbled", .pins = 4, .parameters = kColors, .build = buildColors, .load = colorLoad, .measures = kColorMeasures, .manyLights = true},
    {.id = "buzzer", .parameters = kBuzzer, .build = buildBuzzer, .load = buzzerLoad},
    {.id = "motor", .parameters = kMotor, .build = buildMotor, .setting = Setting::Slider, .reading = speed, .readingUnit = "rpm", .load = ratedLoad, .quantity = kLoad},
    {.id = "fan", .parameters = kFan, .build = buildMotor, .reading = speed, .readingUnit = "rpm", .load = ratedLoad},
    {.id = "pump", .parameters = kPump, .build = buildMotor, .reading = speed, .readingUnit = "L/min", .load = ratedLoad},
    {.id = "solenoid", .parameters = kSolenoid, .build = buildSolenoid, .load = solenoidLoad},
};

} // namespace

std::span<const PartType> outputTypes() { return kTypes; }

} // namespace analog
