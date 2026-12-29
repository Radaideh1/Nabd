// SPDX-License-Identifier: GPL-3.0-or-later
// Motors that a program steers and the drivers between them, seen from the circuit
// around them. What the drivers do with their outputs comes from outside, see Drive.
#include "blocks.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace analog {
namespace {

using Kind = Drive::Kind;

constexpr const char *kPulseNote = "Most programs use 544 \u00B5s and 2400 \u00B5s, like the library. A cheap servo can differ: on a real one you find the numbers by trying.";
constexpr Parameter kServo[] = {{"Pulse for 0\u00B0", "s", 544e-6, 400e-6, 1400e-6}, {"Pulse for 180\u00B0", "s", 2400e-6, 1500e-6, 2900e-6, false, kPulseNote}};
constexpr Parameter kGeared[] = {{"Rated voltage", "V", 5, 3, 24, true}, {"Resistance of a coil", "\u03A9", 50, 1, 1e4}};
constexpr Parameter kBipolar[] = {{"Rated current", "A", 1.2, 0.01, 10, true, "Of each coil. The driver has to limit it to this value or less."}, {"Resistance of a coil", "\u03A9", 2.5, 0.1, 1e3}};
constexpr Parameter kLimit[] = {{"Current limit", "A", 1, 0.05, 2, true, "On the real module a small screw sets it. Not more than the motor stands."}};
constexpr Parameter kBrushless[] = {{"Turns per minute for each volt", "rpm/V", 1000, 50, 10000, false, "The makers call it KV. Without a load a motor turns so much faster with each volt more."}, {"Current at full speed", "A", 8, 0.1, 60, false, "With its propeller, at 11.1 V."}};
constexpr Quantity kLoad{"Load", "%", 0, 100, false, 0};

constexpr Measure kServoMeasures[] = {{"Supply", 0, 1}, {"Signal", 2, 1}, {"Current", 0}};
constexpr Measure kBrushlessMeasures[] = {{"Supply", 0, 1}, {"Current", 0}, {"Signal", 2, 1}, {"5 V", 3, 1}};
constexpr Measure kGearedMeasures[] = {{"Blue", 0}, {"Pink", 1}, {"Yellow", 2}, {"Orange", 3}, {"Red", 4}};
constexpr Measure kBipolarMeasures[] = {{"Coil A", 0, 1}, {"Coil A", 0}, {"Coil B", 2, 3}, {"Coil B", 2}};
constexpr Measure kL298nMeasures[] = {{"Supply", 0, 1}, {"Motor A", 9, 10}, {"Motor A", 9}, {"Motor B", 11, 12}, {"Motor B", 11}};
constexpr Measure kL293dMeasures[] = {{"Supply", 7, 3}, {"Motor A", 2, 5}, {"Motor A", 2}, {"Motor B", 10, 13}, {"Motor B", 10}};
constexpr Measure kTb6612Measures[] = {{"Supply", 0, 2}, {"Motor A", 10, 11}, {"Motor A", 10}, {"Motor B", 12, 13}, {"Motor B", 12}};
constexpr Measure kDrv8833Measures[] = {{"Supply", 0, 1}, {"Motor A", 7, 8}, {"Motor A", 7}, {"Motor B", 9, 10}, {"Motor B", 9}};
constexpr Measure kStepsMeasures[] = {{"Supply", 8, 9}, {"Supply", 8}, {"Coil 1", 12}, {"Coil 2", 11}};

bool isOpen(const Part &p, std::uint32_t pin) { return p.nets[pin] == Part::kOpen; }
Drive driveOf(const Part &p, std::uint32_t pin) { return pin < p.drives.size() ? p.drives[pin] : Drive{}; }

// Between two pins, if both are connected.
void addResistor(const Part &p, Builder &b, std::uint32_t pin, std::uint32_t to, double ohms) {
  if (!isOpen(p, pin) && !isOpen(p, to)) b.resistor(pin, to, ohms);
}
constexpr double kInputOhms = 100e3, kCopperOhms = 0.01;

// VCC, GND and the signal.
void buildServo(const Part &p, Builder &b) {
  addResistor(p, b, 0, 1, 800);
  addResistor(p, b, 2, 1, kInputOhms);
  if (const Drive d = driveOf(p, 0); d.kind == Kind::Current && !isOpen(p, 0) && !isOpen(p, 1)) b.current(0, 1, d.amperes);
}

// The battery, its ground, the signal and 5 V for a receiver or a board.
void buildBrushless(const Part &p, Builder &b) {
  buildServo(p, b);
  if (!isOpen(p, 0) && !isOpen(p, 1) && !isOpen(p, 3)) addRegulator(b, 0, 1, 3, 5, 1), b.resistor(3, 1, 1e3);
}

// Blue, pink, yellow, orange and red, the common wire.
void buildGeared(const Part &p, Builder &b) {
  for (std::uint32_t pin = 0; pin < 4; ++pin) addResistor(p, b, pin, 4, p.values[1]);
}
void buildBipolar(const Part &p, Builder &b) {
  addResistor(p, b, 0, 1, p.values[1]);
  addResistor(p, b, 2, 3, p.values[1]);
}

// Half of a bridge with bipolar transistors: something stays at them, and they let
// the current through in one direction only. Diodes take what comes from the motor.
struct Junction {
  double volts, ohms;
};
void addBipolarHalf(const Part &p, Builder &b, std::uint32_t out, std::uint32_t supply, std::uint32_t ground, Junction j) {
  if (isOpen(p, out) || isOpen(p, supply)) return;
  addDiode(b, ground, out, 0.7, 1.5, 0.1);
  addDiode(b, out, supply, 0.7, 1.5, 0.1);
  b.resistor(out, ground, 50e3);
  const Drive d = driveOf(p, out);
  if (d.kind != Kind::Volts) return;
  if (d.volts > 0) addDiode(b, supply, out, j.volts, 1.5, j.ohms);
  else addDiode(b, out, ground, j.volts, 1.5, j.ohms);
}
// The same with field-effect transistors, which are just a resistance.
void addFieldHalf(const Part &p, Builder &b, std::uint32_t out, std::uint32_t supply, std::uint32_t ground, double ohms) {
  if (isOpen(p, out) || isOpen(p, supply)) return;
  if (const Drive d = driveOf(p, out); d.kind == Kind::Volts) return b.resistor(out, d.volts > 0 ? supply : ground, ohms);
  addDiode(b, ground, out, 0.7, 1.5, 0.1);
  addDiode(b, out, supply, 0.7, 1.5, 0.1);
  b.resistor(out, ground, 50e3);
}

void buildL298n(const Part &p, Builder &b) {
  if (isOpen(p, 1)) return;
  addResistor(p, b, 0, 1, 1e3);
  for (std::uint32_t pin = 3; pin < 9; ++pin) addResistor(p, b, pin, 1, kInputOhms);
  if (!isOpen(p, 0) && !isOpen(p, 2)) addRegulator(b, 0, 1, 2, 5, 2), b.resistor(2, 1, 1e3);
  for (std::uint32_t pin = 9; pin < 13; ++pin) addBipolarHalf(p, b, pin, 0, 1, {0.6, 0.15});
}
void buildL293d(const Part &p, Builder &b) {
  // One of the four grounds is enough.
  if (isOpen(p, 3) && isOpen(p, 4) && isOpen(p, 11) && isOpen(p, 12)) return;
  for (const std::uint32_t pin : {4u, 11u, 12u})
    if (!isOpen(p, pin)) b.resistor(pin, 3, kCopperOhms);
  for (const std::uint32_t pin : {0u, 1u, 6u, 8u, 9u, 14u, 15u})
    if (!isOpen(p, pin)) b.resistor(pin, 3, pin == 15 ? 200 : kInputOhms);
  for (const std::uint32_t pin : {2u, 5u, 10u, 13u}) addBipolarHalf(p, b, pin, 7, 3, {0.7, 0.7});
}
void buildTb6612(const Part &p, Builder &b) {
  if (isOpen(p, 2)) return;
  addResistor(p, b, 0, 2, 50e3);
  addResistor(p, b, 1, 2, 3e3);
  for (std::uint32_t pin = 3; pin < 10; ++pin) addResistor(p, b, pin, 2, 200e3);
  for (std::uint32_t pin = 10; pin < 14; ++pin) addFieldHalf(p, b, pin, 0, 2, 0.25);
}
void buildDrv8833(const Part &p, Builder &b) {
  if (isOpen(p, 1)) return;
  addResistor(p, b, 0, 1, 5e3);
  if (!isOpen(p, 0)) addResistor(p, b, 2, 0, kInputOhms);
  for (std::uint32_t pin = 3; pin < 7; ++pin) addResistor(p, b, pin, 1, 150e3);
  for (std::uint32_t pin = 7; pin < 11; ++pin) addFieldHalf(p, b, pin, 0, 1, 0.18);
}

// EN, three for the size of the steps, RESET, SLEEP, STEP, DIR; VMOT, GND, 2B, 2A,
// 1A, 1B, VDD or FAULT, GND.
template <bool Is4988> void buildSteps(const Part &p, Builder &b) {
  constexpr std::uint32_t kMotor = 8, kGround = 9, kLogic = 14, kSleep = 5, kReset = 4;
  if (!isOpen(p, 15)) b.resistor(kGround, 15, kCopperOhms);
  if (isOpen(p, kGround) && isOpen(p, 15)) return;
  const auto pull = [&](std::uint32_t pin, std::uint32_t to, double ohms) {
    if (!isOpen(p, pin)) b.resistor(pin, to, ohms);
  };
  for (const std::uint32_t pin : {0u, 1u, 2u, 3u, 6u, 7u}) pull(pin, kGround, kInputOhms);
  if constexpr (Is4988) {
    pull(kLogic, kGround, 1e3);
    if (!isOpen(p, kLogic)) pull(kSleep, kLogic, kInputOhms);
    pull(kReset, kGround, 10e6); // it belongs to SLEEP beside it
  } else {
    pull(kReset, kGround, kInputOhms);
    pull(kSleep, kGround, 1e6);
  }
  if (isOpen(p, kMotor)) return;
  b.resistor(kMotor, kGround, 5e3);
  if (const Drive d = driveOf(p, kMotor); d.kind == Kind::Current) b.current(kMotor, kGround, d.amperes);
  for (std::uint32_t pin = 10; pin < 14; ++pin) {
    if (isOpen(p, pin)) continue;
    const Drive d = driveOf(p, pin);
    if (d.kind == Kind::Volts) b.resistor(pin, kGround, 0.3);
    else b.resistor(pin, kGround, 50e3);
    if (d.kind != Kind::Current) continue;
    b.current(kGround, pin, -d.amperes);
    addDiode(b, pin, kMotor, 0.15, 0.5, 0.1); // no more than the supply has
  }
}

double supplyLoad(const PartResult &r, std::uint32_t supply, std::uint32_t ground, double most) {
  return r.voltages[supply] && r.voltages[ground] ? std::abs(*r.voltages[supply] - *r.voltages[ground]) / most : 0;
}
double currentLoad(const PartResult &r, std::initializer_list<std::uint32_t> pins, double most) {
  double all = 0;
  if (!r.currents.empty())
    for (const std::uint32_t pin : pins) all = std::max(all, std::abs(r.currents[pin]) / most);
  return all;
}
double servoLoad(const Part &, const PartResult &r) { return supplyLoad(r, 0, 1, 7.4); }
double brushlessLoad(const Part &p, const PartResult &r) { return std::max(supplyLoad(r, 0, 1, 13.5), currentLoad(r, {0}, 1.6 * p.values[1] + 3)); }
double gearedLoad(const Part &p, const PartResult &r) { return currentLoad(r, {0, 1, 2, 3}, 1.6 * p.values[0] / p.values[1]); }
double bipolarLoad(const Part &p, const PartResult &r) { return currentLoad(r, {0, 2}, 1.3 * p.values[0]); }
double l298nLoad(const Part &, const PartResult &r) { return std::max(supplyLoad(r, 0, 1, 46), currentLoad(r, {9, 10, 11, 12}, 2)); }
double l293dLoad(const Part &, const PartResult &r) { return std::max({supplyLoad(r, 7, 3, 36), supplyLoad(r, 15, 3, 7), currentLoad(r, {2, 5, 10, 13}, 0.6)}); }
double tb6612Load(const Part &, const PartResult &r) { return std::max({supplyLoad(r, 0, 2, 15), supplyLoad(r, 1, 2, 6), currentLoad(r, {10, 11, 12, 13}, 1.2)}); }
double drv8833Load(const Part &, const PartResult &r) { return std::max(supplyLoad(r, 0, 1, 11.8), currentLoad(r, {7, 8, 9, 10}, 1.5)); }
template <bool Is4988> double stepsLoad(const Part &, const PartResult &r) {
  return std::max({supplyLoad(r, 8, 9, Is4988 ? 35 : 47), Is4988 ? supplyLoad(r, 14, 9, 5.7) : 0, currentLoad(r, {10, 11, 12, 13}, Is4988 ? 2 : 2.2)});
}

constexpr PartType kTypes[] = {
    {.id = "sg90", .pins = 3, .parameters = kServo, .build = buildServo, .load = servoLoad, .measures = kServoMeasures, .needsSupply = true},
    {.id = "mg996r", .pins = 3, .parameters = kServo, .build = buildServo, .load = servoLoad, .measures = kServoMeasures, .needsSupply = true},
    {.id = "fs90r", .pins = 3, .build = buildServo, .load = servoLoad, .measures = kServoMeasures, .needsSupply = true},
    {.id = "bldc", .pins = 4, .parameters = kBrushless, .build = buildBrushless, .load = brushlessLoad, .measures = kBrushlessMeasures, .needsSupply = true},
    {.id = "byj48", .pins = 5, .parameters = kGeared, .build = buildGeared, .setting = Setting::Slider, .load = gearedLoad, .measures = kGearedMeasures, .quantity = kLoad},
    {.id = "nema17", .pins = 4, .parameters = kBipolar, .build = buildBipolar, .setting = Setting::Slider, .load = bipolarLoad, .measures = kBipolarMeasures, .quantity = kLoad},
    {.id = "l298n", .pins = 13, .build = buildL298n, .load = l298nLoad, .measures = kL298nMeasures, .needsSupply = true},
    {.id = "l293d", .pins = 16, .build = buildL293d, .load = l293dLoad, .measures = kL293dMeasures, .needsSupply = true},
    {.id = "tb6612", .pins = 14, .build = buildTb6612, .load = tb6612Load, .measures = kTb6612Measures, .needsSupply = true},
    {.id = "drv8833", .pins = 11, .build = buildDrv8833, .load = drv8833Load, .measures = kDrv8833Measures, .needsSupply = true},
    {.id = "a4988", .pins = 16, .parameters = kLimit, .build = buildSteps<true>, .load = stepsLoad<true>, .measures = kStepsMeasures, .needsSupply = true},
    {.id = "drv8825", .pins = 16, .parameters = kLimit, .build = buildSteps<false>, .load = stepsLoad<false>, .measures = kStepsMeasures, .needsSupply = true},
};

} // namespace

std::span<const PartType> motorTypes() { return kTypes; }

} // namespace analog
