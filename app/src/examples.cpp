// SPDX-License-Identifier: GPL-3.0-or-later
#include "examples.h"

#include "core/chips.h"
#include "edit.h"
#include "symbols.h"

#include <QCoreApplication>

#include <map>
#include <string>
#include <string_view>

namespace app {
namespace {

using io::Document;
using io::ItemId;
using io::Point;
using io::WireEnd;

// Built with the same functions as drawings by hand, so the examples always
// fit the symbols.
struct Drawing {
  Document doc;

  ItemId add(const char *type, Point at, const char *label = "", std::uint32_t inputs = 2) {
    const ItemId id = edit::addComponent(doc, type, at);
    edit::setInputs(doc, {id}, inputs);
    edit::setLabel(doc, id, label);
    return id;
  }
  ItemId addWithData(const char *type, Point at, std::vector<std::uint8_t> data, const char *label = "") {
    const ItemId id = add(type, at, label);
    edit::setData(doc, id, std::move(data));
    return id;
  }
  // Rotation 1 turns the first pin of a resistor or meter to the top.
  ItemId addAnalog(const char *type, Point at, int rotation = 0, std::vector<double> values = {}, const char *label = "") {
    const ItemId id = edit::addComponent(doc, type, at);
    edit::rotateItems(doc, {id}, rotation);
    if (!values.empty()) edit::setValues(doc, id, std::move(values));
    edit::setLabel(doc, id, label);
    return id;
  }
  // A ground symbol below a pin.
  void toGround(ItemId from, std::uint32_t pin, Point at) { wire(from, pin, addAnalog("ground", at), 0); }
  void wire(ItemId from, std::uint32_t fromPin, ItemId to, std::uint32_t toPin) {
    const WireEnd a = WireEnd::ofPin(from, fromPin), b = WireEnd::ofPin(to, toPin);
    edit::addWire(doc, a, b, edit::route(doc, edit::routeEnd(doc, a), edit::routeEnd(doc, b)));
  }
};

Document gatedClock() {
  Drawing d;
  const ItemId clock = d.add("clock", {0, 0}, "Clock"), enable = d.add("switch", {0, 8}, "Enable");
  const ItemId gate = d.add("and", {16, 1}), led = d.add("led", {28, 1}, "Out");
  d.wire(clock, 0, gate, 0);
  d.wire(enable, 0, gate, 1);
  d.wire(gate, 2, led, 0);
  return d.doc;
}

Document halfAdder() {
  Drawing d;
  const ItemId a = d.add("switch", {0, 0}, "A"), b = d.add("switch", {0, 10}, "B");
  const ItemId x = d.add("xor", {20, 1}), n = d.add("and", {20, 9});
  const ItemId sum = d.add("led", {32, 1}, "Sum"), carry = d.add("led", {32, 9}, "Carry");
  d.wire(a, 0, x, 0);
  d.wire(b, 0, n, 1);
  d.wire(a, 0, n, 0);
  d.wire(b, 0, x, 1);
  d.wire(x, 2, sum, 0);
  d.wire(n, 2, carry, 0);
  return d.doc;
}

Document majority() {
  Drawing d;
  const ItemId a = d.add("switch", {0, 0}, "A"), b = d.add("switch", {0, 8}, "B"), c = d.add("switch", {0, 16}, "C");
  const ItemId ab = d.add("and", {20, 1}), ac = d.add("and", {20, 8}), bc = d.add("and", {20, 15});
  const ItemId any = d.add("or", {36, 8}, "", 3), led = d.add("led", {48, 8}, "Majority");
  d.wire(a, 0, ab, 0);
  d.wire(c, 0, bc, 1);
  d.wire(b, 0, ab, 1);
  d.wire(b, 0, bc, 0);
  d.wire(a, 0, ac, 0);
  d.wire(c, 0, ac, 1);
  d.wire(ab, 2, any, 0);
  d.wire(ac, 2, any, 1);
  d.wire(bc, 2, any, 2);
  d.wire(any, 3, led, 0);
  return d.doc;
}

Document multiplexer() {
  Drawing d;
  const ItemId d0 = d.add("switch", {0, 0}, "D0"), d1 = d.add("switch", {0, 8}, "D1"), select = d.add("switch", {0, 18}, "Select");
  const ItemId inverter = d.add("not", {13, 14});
  const ItemId first = d.add("and", {28, 1}), second = d.add("and", {28, 9});
  const ItemId either = d.add("or", {42, 5}), led = d.add("led", {54, 5}, "Out");
  d.wire(d0, 0, first, 0);
  d.wire(d1, 0, second, 0);
  d.wire(select, 0, second, 1);
  d.wire(select, 0, inverter, 0);
  d.wire(inverter, 1, first, 1);
  d.wire(first, 2, either, 0);
  d.wire(second, 2, either, 1);
  d.wire(either, 2, led, 0);
  return d.doc;
}

Document fullAdder() {
  Drawing d;
  const ItemId a = d.add("switch", {0, 0}, "A"), b = d.add("switch", {0, 7}, "B"), in = d.add("switch", {0, 14}, "Carry in");
  const ItemId x1 = d.add("xor", {18, 1}), x2 = d.add("xor", {36, 2});
  const ItemId n1 = d.add("and", {36, 12}), n2 = d.add("and", {36, 20}), either = d.add("or", {50, 16});
  const ItemId sum = d.add("led", {62, 2}, "Sum"), out = d.add("led", {62, 16}, "Carry out");
  d.wire(a, 0, x1, 0);
  d.wire(b, 0, x1, 1);
  d.wire(x1, 2, x2, 0);
  d.wire(in, 0, x2, 1);
  d.wire(x1, 2, n1, 0);
  d.wire(in, 0, n1, 1);
  d.wire(a, 0, n2, 0);
  d.wire(b, 0, n2, 1);
  d.wire(n1, 2, either, 0);
  d.wire(n2, 2, either, 1);
  d.wire(x2, 2, sum, 0);
  d.wire(either, 2, out, 0);
  return d.doc;
}

Document latch() {
  Drawing d;
  const ItemId reset = d.add("button", {0, 0}, "Reset"), set = d.add("button", {0, 13}, "Set");
  const ItemId upper = d.add("nor", {18, 1}), lower = d.add("nor", {18, 12});
  const ItemId q = d.add("led", {32, 1}, "Q"), notQ = d.add("led", {32, 12}, "Not Q");
  d.wire(reset, 0, upper, 0);
  d.wire(set, 0, lower, 1);
  d.wire(upper, 2, q, 0);
  d.wire(lower, 2, notQ, 0);
  d.wire(upper, 2, lower, 0);
  d.wire(lower, 2, upper, 1);
  return d.doc;
}

Document latchAndFlipFlop() {
  Drawing d;
  const ItemId data = d.add("switch", {0, 0}, "D"), clock = d.add("clock", {0, 8}, "Clock");
  const ItemId latch = d.add("dlatch", {20, 2}), flipFlop = d.add("dff", {20, 16});
  const ItemId upper = d.add("led", {34, 0}, "Latch"), lower = d.add("led", {34, 14}, "Flip-flop");
  d.wire(data, 0, latch, 0);
  d.wire(clock, 0, latch, 1);
  d.wire(data, 0, flipFlop, 0);
  d.wire(clock, 0, flipFlop, 1);
  d.wire(latch, 2, upper, 0);
  d.wire(flipFlop, 4, lower, 0);
  return d.doc;
}

Document counter() {
  Drawing d;
  const ItemId clock = d.add("clock", {-20, 2}, "Clock"), reset = d.add("button", {-20, 12}, "Reset");
  ItemId previous = 0;
  for (int i = 0; i < 3; ++i) {
    const int x = 24 * i;
    const ItemId one = d.add("const1", {x - 9, -2}), flipFlop = d.add("tff", {x, 0});
    const ItemId led = d.add("led", {x + 8, -9}, i == 0 ? "1" : i == 1 ? "2" : "4");
    d.wire(one, 0, flipFlop, 0);
    if (i == 0) d.wire(clock, 0, flipFlop, 1);
    else d.wire(previous, 5, flipFlop, 1); // not Q rises when Q falls
    d.wire(flipFlop, 4, led, 0);
    d.wire(reset, 0, flipFlop, 3);
    previous = flipFlop;
  }
  return d.doc;
}

Document shiftRegister() {
  Drawing d;
  const ItemId data = d.add("switch", {-16, -2}, "Data"), clock = d.add("clock", {-16, 7}, "Clock");
  const ItemId reset = d.add("button", {-16, 14}, "Reset");
  static const char *const names[] = {"Q0", "Q1", "Q2", "Q3"};
  ItemId previous = 0;
  for (int i = 0; i < 4; ++i) {
    const int x = 16 * i;
    const ItemId flipFlop = d.add("dff", {x, 0}), led = d.add("led", {x + 8, -9}, names[i]);
    if (i == 0) d.wire(data, 0, flipFlop, 0);
    else d.wire(previous, 4, flipFlop, 0);
    d.wire(flipFlop, 4, led, 0);
    d.wire(clock, 0, flipFlop, 1);
    d.wire(reset, 0, flipFlop, 3);
    previous = flipFlop;
  }
  return d.doc;
}

Document counterWithDisplay() {
  Drawing d;
  const ItemId clock = d.add("clock", {0, 1}, "Clock"), reset = d.add("button", {0, 9}, "Reset");
  const ItemId counter = d.add("counter4", {16, 0}), decoder = d.add("segdecoder", {34, -1}), display = d.add("segdisplay", {52, -1});
  d.wire(clock, 0, counter, 1);
  d.wire(reset, 0, counter, 2);
  for (std::uint32_t i = 0; i < 4; ++i) d.wire(counter, 3 + i, decoder, i);
  for (std::uint32_t i = 0; i < 7; ++i) d.wire(decoder, 4 + i, display, i);
  return d.doc;
}

Document storedNumber() {
  Drawing d;
  static const char *const names[] = {"1", "2", "4", "8"};
  const ItemId reg = d.add("register4", {24, 0}), display = d.add("hexdisplay", {42, 0}, "Stored");
  for (std::uint32_t i = 0; i < 4; ++i) {
    d.wire(d.add("switch", {0, -16 + 6 * static_cast<int>(i)}, names[i]), 0, reg, i);
    d.wire(reg, 7 + i, display, i);
  }
  d.wire(d.add("button", {0, 9}, "Store"), 0, reg, 4);
  return d.doc;
}

Document oneOfFour() {
  Drawing d;
  static const char *const names[] = {"0", "1", "2", "3"};
  const ItemId low = d.add("switch", {0, -4}, "A0"), high = d.add("switch", {0, 4}, "A1"), decoder = d.add("decoder2", {18, 0});
  d.wire(low, 0, decoder, 0);
  d.wire(high, 0, decoder, 1);
  for (std::uint32_t i = 0; i < 4; ++i) d.wire(decoder, 3 + i, d.add("led", {36, -9 + 6 * static_cast<int>(i)}, names[i]), 0);
  return d.doc;
}

// Pin of a chip by its number on the package.
std::uint32_t chipPin(const char *type, std::size_t number) {
  for (const core::Chip &chip : core::chips())
    if (std::string_view(chip.id) == type) return chip.pins[number - 1].index;
  return 0;
}

Document firstChip() {
  Drawing d;
  const auto pin = [](std::size_t number) { return chipPin("7400", number); };
  const ItemId chip = d.add("7400", {0, 0});
  const ItemId a = d.add("switch", {-20, -12}, "A"), b = d.add("switch", {-20, -5}, "B"), led = d.add("led", {-20, 2}, "Y");
  edit::rotateItems(d.doc, {led}, 2);
  d.wire(a, 0, chip, pin(1));
  d.wire(b, 0, chip, pin(2));
  d.wire(chip, pin(3), led, 0);
  d.wire(d.add("const0", {-20, 9}, "GND"), 0, chip, pin(7));
  const ItemId supply = d.add("const1", {17, -6}, "VCC");
  edit::rotateItems(d.doc, {supply}, 2);
  d.wire(supply, 0, chip, pin(14));
  return d.doc;
}

Document decadeCounter() {
  Drawing d;
  const auto pin = [](std::size_t number) { return chipPin("74161", number); };
  const auto drive = [](std::size_t number) { return chipPin("7447", number); };
  const ItemId run = d.add("switch", {-22, -11}, "Run"), clock = d.add("clock", {-22, -4}, "Clock"), zero = d.add("const0", {-22, 3});
  const ItemId counter = d.add("74161", {0, 0}), nand = d.add("nand", {21, 19}), driver = d.add("7447", {38, 0});
  const ItemId display = d.add("segdisplayca", {64, 0});
  d.wire(run, 0, counter, pin(1));
  d.wire(clock, 0, counter, pin(2));
  for (const std::size_t data : {3U, 4U, 5U, 6U}) d.wire(zero, 0, counter, pin(data));
  d.wire(counter, pin(14), driver, drive(7)); // QA to A
  d.wire(counter, pin(13), driver, drive(1));
  d.wire(counter, pin(12), driver, drive(2));
  d.wire(counter, pin(11), driver, drive(6));
  // 9 = 1001: the next clock loads 0 instead of counting on.
  d.wire(counter, pin(14), nand, 0);
  d.wire(counter, pin(11), nand, 1);
  d.wire(nand, 2, counter, pin(9));
  constexpr std::size_t kSegments[] = {13, 12, 11, 10, 9, 15, 14};
  for (std::uint32_t i = 0; i < 7; ++i) d.wire(driver, drive(kSegments[i]), display, i);
  return d.doc;
}

Document addition() {
  Drawing d;
  const auto pin = [](std::size_t number) { return chipPin("74283", number); };
  const ItemId adder = d.add("74283", {0, 0}), display = d.add("hexdisplay", {30, 0}), carry = d.add("led", {30, 12}, "16");
  const char *const names[] = {"A 1", "A 2", "A 4", "A 8", "B 1", "B 2", "B 4", "B 8"};
  constexpr std::size_t kInputs[] = {5, 3, 14, 12, 6, 2, 15, 11}, kSum[] = {4, 1, 13, 10};
  for (int i = 0; i < 8; ++i) {
    const ItemId input = d.add("switch", {-28, (i < 4 ? -24 : 1) + 6 * (3 - i % 4)}, names[i]);
    d.wire(input, 0, adder, pin(kInputs[i]));
  }
  d.wire(d.add("const0", {-28, 26}), 0, adder, pin(7));
  for (std::uint32_t i = 0; i < 4; ++i) d.wire(adder, pin(kSum[i]), display, i);
  d.wire(adder, pin(9), carry, 0);
  return d.doc;
}

Document twoDigits() {
  Drawing d;
  const auto pin = [](std::size_t number) { return chipPin("74160", number); };
  const ItemId run = d.add("switch", {-24, -16}, "Run"), clock = d.add("clock", {-24, -5}, "Clock");
  const ItemId ones = d.add("74160", {0, 0}), tens = d.add("74160", {40, 0});
  const ItemId onesDisplay = d.add("hexdisplay", {20, 22}, "Ones"), tensDisplay = d.add("hexdisplay", {60, 22}, "Tens");
  for (const ItemId counter : {ones, tens}) {
    d.wire(run, 0, counter, pin(1));
    d.wire(clock, 0, counter, pin(2));
    const ItemId display = counter == ones ? onesDisplay : tensDisplay;
    for (std::uint32_t i = 0; i < 4; ++i) d.wire(counter, pin(14 - i), display, i);
  }
  d.wire(ones, pin(15), tens, pin(10)); // counts only after a 9
  return d.doc;
}

Document runningLight() {
  Drawing d;
  const auto pin = [](std::size_t number) { return chipPin("4017", number); };
  const ItemId clock = d.add("clock", {-26, 6}, "Clock"), reset = d.add("button", {-26, 14}, "Reset");
  const ItemId ring = d.add("4017", {0, 0});
  d.wire(clock, 0, ring, pin(14));
  d.wire(reset, 0, ring, pin(15));
  constexpr std::size_t kOutputs[] = {3, 2, 4, 7, 10, 1, 5, 6, 9, 11};
  for (int i = 0; i < 10; ++i) d.wire(ring, pin(kOutputs[i]), d.add("led", {30, -27 + 6 * i}, std::to_string(i).c_str()), 0);
  return d.doc;
}

Document bus() {
  Drawing d;
  const ItemId a = d.add("switch", {0, 0}, "A"), sendA = d.add("switch", {0, 7}, "Send A");
  const ItemId b = d.add("switch", {0, 15}, "B"), sendB = d.add("switch", {0, 22}, "Send B");
  const ItemId upper = d.add("tristate", {16, 0}), lower = d.add("tristate", {16, 15});
  const ItemId led = d.add("led", {32, 7}, "Bus");
  d.wire(a, 0, upper, 0);
  d.wire(sendA, 0, upper, 1);
  d.wire(b, 0, lower, 0);
  d.wire(sendB, 0, lower, 1);
  d.wire(upper, 2, led, 0);
  d.wire(lower, 2, led, 0);
  return d.doc;
}

Document openCollector() {
  Drawing d;
  const ItemId a = d.add("switch", {0, 0}, "A"), b = d.add("switch", {0, 10}, "B");
  const ItemId upper = d.add("notoc", {14, 0}), lower = d.add("notoc", {14, 10});
  const ItemId resistor = d.add("pullup", {24, -6}), led = d.add("led", {34, 0}, "Line");
  d.wire(a, 0, upper, 0);
  d.wire(b, 0, lower, 0);
  d.wire(upper, 1, led, 0);
  d.wire(resistor, 0, led, 0);
  d.wire(lower, 1, led, 0);
  return d.doc;
}

Document letters() {
  Drawing d;
  const ItemId clock = d.add("clock", {-18, -1}, "Clock"), reset = d.add("button", {-18, 6}, "Reset");
  const std::string_view text = "HELLO ";
  const ItemId source = d.addWithData("sequencer", {0, 0}, {text.begin(), text.end()}, "Letters"), display = d.add("asciidisplay", {22, -1}, "Display");
  d.wire(clock, 0, source, 0);
  d.wire(reset, 0, source, 1);
  for (std::uint32_t i = 0; i < 7; ++i) d.wire(source, 2 + i, display, i);
  return d.doc;
}

Document trafficLight() {
  Drawing d;
  const ItemId clock = d.add("clock", {-18, -1}, "Clock"), reset = d.add("button", {-18, 6}, "Reset");
  // Bit 0 is red, bit 1 yellow and bit 2 green.
  const ItemId source = d.addWithData("sequencer", {0, 0}, {1, 1, 1, 3, 4, 4, 4, 2}, "Steps"), light = d.add("stoplight", {22, -5}, "Light");
  d.wire(clock, 0, source, 0);
  d.wire(reset, 0, source, 1);
  for (std::uint32_t i = 0; i < 3; ++i) d.wire(source, 2 + i, light, i);
  return d.doc;
}

Document romDecoder() {
  Drawing d;
  const ItemId keys = d.add("hexkey", {0, 0}, "Keys"), low = d.add("const0", {4, 7});
  // One byte for each digit: bit 0 is segment a, bit 6 is segment g.
  const ItemId rom = d.addWithData("rom", {20, 1}, {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x77, 0x7C, 0x39, 0x5E, 0x79, 0x71});
  const ItemId digit = d.add("segdisplay", {38, 0}, "Digit");
  for (std::uint32_t i = 0; i < 4; ++i) d.wire(keys, i, rom, i);
  d.wire(low, 0, rom, 4);
  d.wire(low, 0, rom, 5);
  for (std::uint32_t i = 0; i < 7; ++i) d.wire(rom, 6 + i, digit, i);
  return d.doc;
}

Document voltageDivider() {
  Drawing d;
  const ItemId battery = d.addAnalog("battery", {0, 9});
  const ItemId upper = d.addAnalog("resistor", {14, 3}, 1, {1000}, "R1"), lower = d.addAnalog("resistor", {14, 15}, 1, {2000}, "R2");
  const ItemId meter = d.addAnalog("voltmeter", {28, 15}, 1), ground = d.addAnalog("ground", {14, 24});
  d.wire(battery, 0, upper, 0);
  d.wire(upper, 1, lower, 0);
  d.wire(upper, 1, meter, 0);
  d.wire(lower, 1, ground, 0);
  d.wire(battery, 1, ground, 0);
  d.wire(meter, 1, ground, 0);
  return d.doc;
}

Document ohmsLaw() {
  Drawing d;
  const ItemId battery = d.addAnalog("battery", {0, 7}), contact = d.addAnalog("contact", {8, 0});
  const ItemId meter = d.addAnalog("ammeter", {20, 0}), load = d.addAnalog("resistor", {30, 7}, 1, {1000}, "R");
  const ItemId ground = d.addAnalog("ground", {15, 16});
  d.wire(battery, 0, contact, 0);
  d.wire(contact, 1, meter, 0);
  d.wire(meter, 1, load, 0);
  d.wire(load, 1, ground, 0);
  d.wire(battery, 1, ground, 0);
  return d.doc;
}

Document slider() {
  Drawing d;
  const ItemId source = d.addAnalog("vsource", {0, 6}, 0, {10});
  const ItemId slider = d.addAnalog("potentiometer", {14, 6}, 3, {10'000}); // 0 % at the bottom
  const ItemId meter = d.addAnalog("voltmeter", {28, 11}, 1), ground = d.addAnalog("ground", {14, 20});
  d.wire(source, 0, slider, 1);
  d.wire(slider, 2, meter, 0);
  d.wire(slider, 0, ground, 0);
  d.wire(source, 1, ground, 0);
  d.wire(meter, 1, ground, 0);
  return d.doc;
}

Document bridge() {
  Drawing d;
  const ItemId battery = d.addAnalog("battery", {0, 12});
  const ItemId r1 = d.addAnalog("resistor", {14, 4}, 1, {1000}, "R1"), r2 = d.addAnalog("resistor", {14, 20}, 1, {2000}, "R2");
  const ItemId r3 = d.addAnalog("resistor", {34, 4}, 1, {1500}, "R3"), slider = d.addAnalog("potentiometer", {34, 20}, 3, {5000});
  const ItemId meter = d.addAnalog("voltmeter", {24, 12}), ground = d.addAnalog("ground", {14, 30});
  edit::setData(d.doc, slider, {20});
  d.wire(battery, 0, r1, 0);
  d.wire(r1, 0, r3, 0);
  d.wire(r1, 1, r2, 0);
  d.wire(r3, 1, slider, 1);
  d.wire(r1, 1, meter, 0);
  d.wire(r3, 1, meter, 1);
  d.wire(r2, 1, ground, 0);
  d.wire(slider, 2, ground, 0);
  d.wire(battery, 1, ground, 0);
  return d.doc;
}

Document charging() {
  Drawing d;
  const ItemId battery = d.addAnalog("battery", {0, 9}), charge = d.addAnalog("contact", {8, 0}, 0, {}, "Charge");
  const ItemId discharge = d.addAnalog("contact", {15, 9}, 1, {}, "Discharge"), r = d.addAnalog("resistor", {22, 0}, 0, {1000}, "R");
  const ItemId ammeter = d.addAnalog("ammeter", {32, 0}, 0, {}, "Current"), c = d.addAnalog("capacitor", {40, 9}, 1, {1e-3}, "C");
  const ItemId meter = d.addAnalog("voltmeter", {52, 9}, 1, {}, "Voltage"), ground = d.addAnalog("ground", {15, 20});
  d.wire(battery, 0, charge, 0);
  d.wire(charge, 1, r, 0);
  d.wire(r, 0, discharge, 0);
  d.wire(r, 1, ammeter, 0);
  d.wire(ammeter, 1, c, 0);
  d.wire(c, 0, meter, 0);
  d.wire(discharge, 1, ground, 0);
  d.wire(battery, 1, ground, 0);
  d.wire(c, 1, ground, 0);
  d.wire(meter, 1, ground, 0);
  return d.doc;
}

Document lowPass() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {0, 9}), r = d.addAnalog("resistor", {20, 0}, 0, {1000}, "R");
  const ItemId in = d.addAnalog("voltmeter", {12, 9}, 1, {}, "In"), c = d.addAnalog("capacitor", {28, 9}, 1, {1e-7}, "C");
  const ItemId out = d.addAnalog("voltmeter", {41, 9}, 1, {}, "Out"), ground = d.addAnalog("ground", {20, 20});
  d.wire(source, 0, r, 0);
  d.wire(r, 0, in, 0);
  d.wire(r, 1, c, 0);
  d.wire(c, 0, out, 0);
  d.wire(source, 1, ground, 0);
  d.wire(in, 1, ground, 0);
  d.wire(c, 1, ground, 0);
  d.wire(out, 1, ground, 0);
  return d.doc;
}

// Source, coil, capacitor and resistor in one line; a voltmeter is at the last one.
Document seriesCircuit(const char *type, std::vector<double> wave, const char *middle, double middleValue, const char *last, double lastValue, const char *lastName) {
  Drawing d;
  const ItemId source = d.addAnalog(type, {0, 9}, 0, std::move(wave));
  const ItemId in = d.addAnalog("voltmeter", {12, 9}, 1, {}, "In"), coil = d.addAnalog("inductor", {20, 0}, 0, {0.1}, "L");
  const ItemId second = d.addAnalog(middle, {30, 0}, 0, {middleValue}, middle[0] == 'c' ? "C" : "R");
  const ItemId third = d.addAnalog(last, {38, 9}, 1, {lastValue}, last[0] == 'c' ? "C" : "R");
  const ItemId out = d.addAnalog("voltmeter", {51, 9}, 1, {}, lastName), ground = d.addAnalog("ground", {25, 20});
  d.wire(source, 0, coil, 0);
  d.wire(coil, 0, in, 0);
  d.wire(coil, 1, second, 0);
  d.wire(second, 1, third, 0);
  d.wire(third, 0, out, 0);
  d.wire(source, 1, ground, 0);
  d.wire(in, 1, ground, 0);
  d.wire(third, 1, ground, 0);
  d.wire(out, 1, ground, 0);
  return d.doc;
}
Document resonance() { return seriesCircuit("sine", {5, 500, 0}, "capacitor", 1e-6, "resistor", 100, "At R"); }
Document ringing() { return seriesCircuit("square", {5, 0, 50}, "resistor", 40, "capacitor", 1e-6, "At C"); }

Document coil() {
  Drawing d;
  const ItemId source = d.addAnalog("square", {0, 9}), r = d.addAnalog("resistor", {10, 0}, 0, {100}, "R");
  const ItemId meter = d.addAnalog("ammeter", {20, 0}, 0, {}, "Current"), l = d.addAnalog("inductor", {29, 9}, 1, {0.01}, "L");
  const ItemId volts = d.addAnalog("voltmeter", {42, 9}, 1, {}, "Coil"), ground = d.addAnalog("ground", {15, 20});
  d.wire(source, 0, r, 0);
  d.wire(r, 1, meter, 0);
  d.wire(meter, 1, l, 0);
  d.wire(l, 0, volts, 0);
  d.wire(source, 1, ground, 0);
  d.wire(l, 1, ground, 0);
  d.wire(volts, 1, ground, 0);
  return d.doc;
}

Document light() {
  Drawing d;
  const ItemId battery = d.addAnalog("battery", {0, 9}), r = d.addAnalog("resistor", {10, 0}, 0, {470}, "R");
  const ItemId meter = d.addAnalog("ammeter", {20, 0}), led = d.addAnalog("lightdiode", {28, 9}, 1);
  const ItemId volts = d.addAnalog("voltmeter", {41, 9}, 1), ground = d.addAnalog("ground", {14, 20});
  d.wire(battery, 0, r, 0);
  d.wire(r, 1, meter, 0);
  d.wire(meter, 1, led, 0);
  d.wire(led, 0, volts, 0);
  d.wire(battery, 1, ground, 0);
  d.wire(led, 1, ground, 0);
  d.wire(volts, 1, ground, 0);
  return d.doc;
}

// The capacitor behind a switch, the load and the voltmeter of a rectifier.
void addSmoothing(Drawing &d, ItemId from, std::uint32_t pin, ItemId ground, int x, int y) {
  const ItemId contact = d.addAnalog("contact", {x, y}, 1, {}, "Smooth"), c = d.addAnalog("capacitor", {x, y + 9}, 1, {1e-4}, "C");
  const ItemId load = d.addAnalog("resistor", {x + 10, 9}, 1, {1000}, "Load"), out = d.addAnalog("voltmeter", {x + 22, 9}, 1, {}, "Out");
  d.wire(from, pin, contact, 0);
  d.wire(contact, 1, c, 0);
  d.wire(contact, 0, load, 0);
  d.wire(load, 0, out, 0);
  for (const ItemId part : {c, load, out}) d.wire(part, 1, ground, 0);
}

Document halfWave() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {0, 9}, 0, {10, 50, 0}), in = d.addAnalog("voltmeter", {12, 9}, 1, {}, "In");
  const ItemId diode = d.addAnalog("diode", {20, 0}), ground = d.addAnalog("ground", {20, 22});
  d.wire(source, 0, diode, 0);
  d.wire(diode, 0, in, 0);
  d.wire(source, 1, ground, 0);
  d.wire(in, 1, ground, 0);
  addSmoothing(d, diode, 1, ground, 27, 4);
  return d.doc;
}

Document fullWave() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {0, 9}, 0, {10, 50, 0}), in = d.addAnalog("voltmeter", {13, 9}, 1, {}, "In");
  const ItemId rectifier = d.addAnalog("bridge", {26, 9}), ground = d.addAnalog("ground", {22, 24});
  d.wire(source, 0, in, 0);
  d.wire(source, 1, in, 1);
  d.wire(in, 0, rectifier, 0);
  d.wire(in, 1, rectifier, 1);
  d.wire(rectifier, 3, ground, 0);
  addSmoothing(d, rectifier, 2, ground, 36, 8);
  return d.doc;
}

Document regulator() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {0, 9}, 0, {3, 50, 12}), in = d.addAnalog("voltmeter", {14, 9}, 1, {}, "In");
  const ItemId r = d.addAnalog("resistor", {22, 0}, 0, {220}, "R"), zener = d.addAnalog("zener", {30, 9}, 3);
  const ItemId load = d.addAnalog("resistor", {40, 9}, 1, {1000}, "Load"), out = d.addAnalog("voltmeter", {52, 9}, 1, {}, "Out");
  const ItemId ground = d.addAnalog("ground", {22, 20});
  d.wire(source, 0, r, 0);
  d.wire(r, 0, in, 0);
  d.wire(r, 1, zener, 1);
  d.wire(zener, 1, load, 0);
  d.wire(load, 0, out, 0);
  d.wire(source, 1, ground, 0);
  d.wire(in, 1, ground, 0);
  d.wire(zener, 0, ground, 0);
  d.wire(load, 1, ground, 0);
  d.wire(out, 1, ground, 0);
  return d.doc;
}

Document transistorSwitch() {
  Drawing d;
  const ItemId battery = d.addAnalog("battery", {0, 9}), contact = d.addAnalog("contact", {10, 20}, 0, {}, "Switch");
  const ItemId rb = d.addAnalog("resistor", {20, 20}, 0, {10'000}, "RB"), small = d.addAnalog("ammeter", {30, 20}, 0, {}, "Base");
  const ItemId r = d.addAnalog("resistor", {18, 0}, 0, {330}, "R"), large = d.addAnalog("ammeter", {28, 0}, 0, {}, "Collector");
  const ItemId led = d.addAnalog("lightdiode", {41, 9}, 1), t = d.addAnalog("npn", {40, 20}), ground = d.addAnalog("ground", {41, 30});
  d.wire(battery, 0, r, 0);
  d.wire(battery, 0, contact, 0);
  d.wire(contact, 1, rb, 0);
  d.wire(rb, 1, small, 0);
  d.wire(small, 1, t, 0);
  d.wire(r, 1, large, 0);
  d.wire(large, 1, led, 0);
  d.wire(led, 1, t, 1);
  d.wire(t, 2, ground, 0);
  d.wire(battery, 1, ground, 0);
  return d.doc;
}

Document gateDrivesLed() {
  Drawing d;
  const ItemId a = d.add("switch", {-14, 14}, "A"), b = d.add("switch", {-14, 24}, "B"), gate = d.add("and", {4, 20});
  const ItemId rb = d.addAnalog("resistor", {20, 20}, 0, {4700}, "RB"), battery = d.addAnalog("battery", {58, 14});
  const ItemId r = d.addAnalog("resistor", {36, 0}, 0, {330}, "R");
  const ItemId led = d.addAnalog("lightdiode", {31, 9}, 1), t = d.addAnalog("npn", {30, 20}), ground = d.addAnalog("ground", {31, 30});
  d.wire(a, 0, gate, 0);
  d.wire(b, 0, gate, 1);
  d.wire(gate, 2, rb, 0);
  d.wire(rb, 1, t, 0);
  d.wire(battery, 0, r, 1);
  d.wire(r, 0, led, 0);
  d.wire(led, 1, t, 1);
  d.wire(t, 2, ground, 0);
  d.wire(battery, 1, ground, 0);
  return d.doc;
}

Document voltageToLevel() {
  Drawing d;
  const ItemId supply = d.addAnalog("vsource", {0, 10}, 0, {5}), knob = d.addAnalog("potentiometer", {14, 10}, 3);
  const ItemId ground = d.addAnalog("ground", {14, 22}), meter = d.addAnalog("voltmeter", {28, 16}, 1, {}, "In");
  const ItemId first = d.add("not", {40, 10}), second = d.add("not", {54, 10});
  const ItemId low = d.add("led", {54, 20}, "Low"), high = d.add("led", {68, 10}, "High");
  d.wire(supply, 0, knob, 1);
  d.wire(supply, 1, ground, 0);
  d.wire(knob, 0, ground, 0);
  d.wire(knob, 2, first, 0);
  d.wire(knob, 2, meter, 0);
  d.wire(meter, 1, ground, 0);
  d.wire(first, 1, second, 0);
  d.wire(first, 1, low, 0);
  d.wire(second, 1, high, 0);
  return d.doc;
}

Document gateOscillator() {
  Drawing d;
  const ItemId gate = d.add("not", {16, 10}), out = d.add("led", {34, 10}, "Out");
  const ItemId r = d.addAnalog("resistor", {16, 0}, 0, {100'000}, "R"), c = d.addAnalog("capacitor", {4, 18}, 1, {1e-5}, "C");
  const ItemId ground = d.addAnalog("ground", {4, 28}), meter = d.addAnalog("voltmeter", {-8, 18}, 1, {}, "In");
  d.wire(c, 0, gate, 0);
  d.wire(c, 0, r, 0);
  d.wire(gate, 1, r, 1);
  d.wire(gate, 1, out, 0);
  d.wire(c, 1, ground, 0);
  d.wire(c, 0, meter, 0);
  d.wire(meter, 1, ground, 0);
  return d.doc;
}

Document amplifier() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {-6, 26}, 0, {0.5, 1000, 0}), in = d.addAnalog("voltmeter", {10, 26}, 1, {}, "In");
  const ItemId c = d.addAnalog("capacitor", {17, 16}, 0, {2.2e-7}, "C"), supply = d.addAnalog("vsource", {58, 14}, 0, {12});
  const ItemId r1 = d.addAnalog("resistor", {24, 7}, 1, {47'000}, "R1"), r2 = d.addAnalog("resistor", {24, 26}, 1, {10'000}, "R2");
  const ItemId rc = d.addAnalog("resistor", {35, 7}, 1, {4700}, "RC"), re = d.addAnalog("resistor", {35, 26}, 1, {1000}, "RE");
  const ItemId t = d.addAnalog("npn", {34, 16}), out = d.addAnalog("voltmeter", {46, 22}, 1, {}, "Out"), ground = d.addAnalog("ground", {35, 36});
  d.wire(source, 0, c, 0);
  d.wire(c, 0, in, 0);
  d.wire(c, 1, t, 0);
  d.wire(t, 0, r1, 1);
  d.wire(t, 0, r2, 0);
  d.wire(rc, 1, t, 1);
  d.wire(t, 1, out, 0);
  d.wire(t, 2, re, 0);
  d.wire(r1, 0, rc, 0);
  d.wire(rc, 0, supply, 0);
  for (const ItemId part : {source, in, r2, re, out, supply}) d.wire(part, 1, ground, 0);
  return d.doc;
}

Document cmosInverter() {
  Drawing d;
  const ItemId supply = d.addAnalog("vsource", {0, 12}, 0, {5}), slider = d.addAnalog("potentiometer", {12, 12}, 3, {10'000});
  const ItemId in = d.addAnalog("voltmeter", {24, 20}, 1, {}, "In"), current = d.addAnalog("ammeter", {24, 0}, 0, {}, "Current");
  const ItemId p = d.addAnalog("pmos", {38, 8}), n = d.addAnalog("nmos", {38, 18});
  const ItemId out = d.addAnalog("voltmeter", {50, 20}, 1, {}, "Out"), ground = d.addAnalog("ground", {39, 30});
  d.wire(supply, 0, current, 0);
  d.wire(supply, 0, slider, 1);
  d.wire(current, 1, p, 2);
  d.wire(slider, 2, in, 0);
  d.wire(in, 0, n, 0);
  d.wire(n, 0, p, 0);
  d.wire(p, 1, n, 1);
  d.wire(n, 1, out, 0);
  d.wire(n, 2, ground, 0);
  d.wire(supply, 1, ground, 0);
  d.wire(slider, 0, ground, 0);
  d.wire(in, 1, ground, 0);
  d.wire(out, 1, ground, 0);
  return d.doc;
}

Document blinker() {
  Drawing d;
  const ItemId battery = d.addAnalog("vsource", {-10, 16}, 0, {5}), ground = d.addAnalog("ground", {23, 43});
  const ItemId rb1 = d.addAnalog("resistor", {0, 7}, 1, {22'000}, "R1"), rb2 = d.addAnalog("resistor", {30, 7}, 1, {22'000}, "R2");
  const ItemId r1 = d.addAnalog("resistor", {11, 7}, 1, {330}), r2 = d.addAnalog("resistor", {41, 7}, 1, {330});
  const ItemId led1 = d.addAnalog("lightdiode", {11, 15}, 1), led2 = d.addAnalog("lightdiode", {41, 15}, 1);
  const ItemId c1 = d.addAnalog("capacitor", {20, 22}, 0, {2.2e-5}, "C1"), c2 = d.addAnalog("capacitor", {20, 28}, 0, {2.2e-5}, "C2");
  const ItemId t1 = d.addAnalog("npn", {10, 35}), t2 = d.addAnalog("npn", {40, 35}), out = d.addAnalog("voltmeter", {54, 31}, 1, {}, "Out");
  d.wire(battery, 0, rb1, 0);
  d.wire(rb1, 0, r1, 0);
  d.wire(r1, 0, rb2, 0);
  d.wire(rb2, 0, r2, 0);
  d.wire(r1, 1, led1, 0);
  d.wire(r2, 1, led2, 0);
  d.wire(led1, 1, t1, 1);
  d.wire(led2, 1, t2, 1);
  d.wire(led1, 1, c1, 0);
  d.wire(c1, 1, rb2, 1);
  d.wire(rb2, 1, t2, 0);
  d.wire(c2, 1, led2, 1);
  d.wire(c2, 0, rb1, 1);
  d.wire(rb1, 1, t1, 0);
  d.wire(t1, 2, ground, 0);
  d.wire(t2, 2, ground, 0);
  d.wire(led2, 1, out, 0);
  d.wire(out, 1, ground, 0);
  d.wire(battery, 1, ground, 0);
  return d.doc;
}

} // namespace

// --- Sensors and outputs ---

Document nightLight() {
  Drawing d;
  const ItemId supply = d.addAnalog("vsource", {0, 12}, 0, {5});
  const ItemId r2 = d.addAnalog("resistor", {10, 5}, 1, {10'000}), r3 = d.addAnalog("resistor", {10, 19}, 1, {10'000});
  const ItemId r1 = d.addAnalog("resistor", {22, 5}, 1, {10'000}), eye = d.addAnalog("photoresistor", {22, 19}, 1, {}, "Eye");
  const ItemId compare = d.addAnalog("comparator", {32, 12}), up = d.addAnalog("resistor", {40, 5}, 1, {1000});
  const ItemId rb = d.addAnalog("resistor", {45, 12}, 0, {1000}), t = d.addAnalog("npn", {53, 12}), diode = d.addAnalog("diode", {50, 2}, 3);
  const ItemId relay = d.addAnalog("relay", {61, 2}), lamp = d.addAnalog("lamp", {72, -8}, 0, {}, "Lamp"), mains = d.addAnalog("battery", {80, 2}, 0, {12, 0});
  d.wire(supply, 0, r2, 0);
  d.wire(r2, 0, r1, 0);
  d.wire(r1, 0, compare, 3);
  d.wire(r1, 0, up, 0);
  d.wire(up, 0, diode, 1);
  d.wire(diode, 1, relay, 0);
  d.wire(r2, 1, r3, 0);
  d.wire(r1, 1, eye, 0);
  d.wire(compare, 1, r2, 1);
  d.wire(compare, 0, eye, 0);
  d.wire(compare, 2, rb, 0);
  d.wire(up, 1, rb, 0);
  d.wire(rb, 1, t, 0);
  d.wire(relay, 1, t, 1);
  d.wire(diode, 0, t, 1);
  d.wire(relay, 3, lamp, 0);
  d.wire(lamp, 1, mains, 0);
  d.wire(relay, 2, mains, 1);
  d.toGround(supply, 1, {0, 19});
  d.toGround(r3, 1, {10, 26});
  d.toGround(eye, 1, {22, 26});
  d.toGround(compare, 4, {32, 20});
  d.toGround(t, 2, {54, 19});
  d.toGround(mains, 1, {80, 10});
  return d.doc;
}

Document coolingFan() {
  Drawing d;
  const ItemId supply = d.addAnalog("vsource", {-4, 12}, 0, {12});
  const ItemId knob = d.addAnalog("potentiometer", {10, 12}, 3, {10'000}, "Limit");
  const ItemId r1 = d.addAnalog("resistor", {22, 3}, 1, {10'000}), heat = d.addAnalog("ntc", {22, 19}, 1, {}, "Heat");
  const ItemId compare = d.addAnalog("comparator", {34, 11}), up = d.addAnalog("resistor", {42, 3}, 1, {10'000});
  const ItemId t = d.addAnalog("nmos", {50, 11}, 0, {2, 1, 5}), fan = d.addAnalog("fan", {51, 2}, 1), diode = d.addAnalog("diode", {59, 2}, 3);
  d.wire(supply, 0, knob, 1);
  d.wire(supply, 0, r1, 0);
  d.wire(r1, 0, compare, 3);
  d.wire(r1, 0, up, 0);
  d.wire(up, 0, fan, 0);
  d.wire(fan, 0, diode, 1);
  d.wire(r1, 1, heat, 0);
  d.wire(compare, 1, heat, 0);
  d.wire(knob, 2, compare, 0);
  d.wire(compare, 2, t, 0);
  d.wire(up, 1, t, 0);
  d.wire(fan, 1, t, 1);
  d.wire(diode, 0, t, 1);
  d.toGround(supply, 1, {-4, 20});
  d.toGround(knob, 0, {10, 20});
  d.toGround(heat, 1, {22, 26});
  d.toGround(compare, 4, {34, 19});
  d.toGround(t, 2, {51, 19});
  return d.doc;
}

Document alarm() {
  Drawing d;
  const ItemId supply = d.addAnalog("vsource", {0, 12}, 0, {5}), motion = d.addAnalog("motion", {12, 12}, 0, {}, "Room");
  const ItemId door = d.addAnalog("reed", {22, 2}, 1, {}, "Door"), down = d.addAnalog("resistor", {22, 20}, 1, {10'000});
  const ItemId closed = d.add("not", {32, 12}), any = d.add("or", {44, 14}), armed = d.add("switch", {44, 24}, "Armed"), gate = d.add("and", {58, 16});
  const ItemId rb = d.addAnalog("resistor", {68, 16}, 0, {1000}), t = d.addAnalog("npn", {76, 16}), sound = d.addAnalog("buzzer", {77, 6}, 1);
  d.wire(supply, 0, door, 0);
  d.wire(supply, 0, motion, 0);
  d.wire(door, 0, sound, 0);
  d.wire(door, 1, down, 0);
  d.wire(door, 1, closed, 0);
  d.wire(closed, 1, any, 0);
  d.wire(motion, 1, any, 1);
  d.wire(any, 2, gate, 0);
  d.wire(armed, 0, gate, 1);
  d.wire(gate, 2, rb, 0);
  d.wire(rb, 1, t, 0);
  d.wire(sound, 1, t, 1);
  d.toGround(supply, 1, {0, 20});
  d.toGround(motion, 2, {12, 20});
  d.toGround(down, 1, {22, 27});
  d.toGround(t, 2, {77, 23});
  return d.doc;
}

Document fuseMelts() {
  Drawing d;
  const ItemId battery = d.addAnalog("battery", {0, 10}, 0, {9, 0.5}), fuse = d.addAnalog("fuse", {10, 2}), current = d.addAnalog("ammeter", {21, 2});
  const ItemId lamp = d.addAnalog("lamp", {30, 10}, 1, {9, 2}), more = d.addAnalog("pushcontact", {42, 6}, 1, {}, "More"), r = d.addAnalog("resistor", {42, 14}, 1, {10});
  d.wire(battery, 0, fuse, 0);
  d.wire(fuse, 1, current, 0);
  d.wire(current, 1, lamp, 0);
  d.wire(current, 1, more, 0);
  d.wire(more, 1, r, 0);
  d.wire(battery, 1, lamp, 1);
  d.wire(lamp, 1, r, 1);
  d.toGround(battery, 1, {0, 21});
  return d.doc;
}

Document fiveVolts() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {0, 10}, 0, {12, 50, 0}), bridge = d.addAnalog("bridge", {12, 10});
  const ItemId c = d.addAnalog("capacitor", {24, 16}, 1, {1e-3}), before = d.addAnalog("voltmeter", {34, 16}, 1, {}, "Before");
  const ItemId chip = d.addAnalog("reg7805", {44, 10}), after = d.addAnalog("voltmeter", {54, 16}, 1, {}, "After"), load = d.addAnalog("resistor", {64, 16}, 1, {50}, "Load");
  d.wire(source, 0, bridge, 0);
  d.wire(source, 1, bridge, 1);
  d.wire(bridge, 2, c, 0);
  d.wire(c, 0, before, 0);
  d.wire(before, 0, chip, 0);
  d.wire(chip, 1, after, 0);
  d.wire(after, 0, load, 0);
  d.wire(c, 1, before, 1);
  d.wire(before, 1, chip, 2);
  d.wire(chip, 2, after, 1);
  d.wire(after, 1, load, 1);
  d.wire(bridge, 3, c, 1);
  d.toGround(chip, 2, {44, 26});
  return d.doc;
}

Document colorMixer() {
  Drawing d;
  const ItemId supply = d.addAnalog("vsource", {0, 12}, 0, {5}), light = d.addAnalog("rgbled", {44, 12});
  const char *const names[] = {"Red", "Green", "Blue"};
  for (int i = 0; i < 3; ++i) {
    const ItemId knob = d.addAnalog("potentiometer", {14, 2 + 10 * i}, 2, {2000}, names[i]), r = d.addAnalog("resistor", {28, 2 + 10 * i}, 0, {i == 0 ? 150.0 : 100.0});
    d.wire(supply, 0, knob, 1);
    d.wire(knob, 2, r, 0);
    d.wire(r, 1, light, static_cast<std::uint32_t>(i));
  }
  d.toGround(light, 3, {50, 18});
  d.toGround(supply, 1, {0, 20});
  return d.doc;
}

// --- Boards with a program ---

// The pins of the ESP32 board that are used here, by their number for a program.
constexpr std::uint32_t kPin34 = 3, kPin2 = 26, kPin15 = 27, kGroundPin = 28, kSupplyPin = 29;

ItemId addBoard(Drawing &d, Point at, const char *code) {
  const ItemId id = d.addAnalog("esp32", at);
  d.doc.components.at(id).code = code;
  return id;
}
// An LED with its resistor from pin 2 to the ground of the board.
void addLight(Drawing &d, ItemId board) {
  const Point at = d.doc.components.at(board).position;
  const ItemId r = d.addAnalog("resistor", {at.x + 16, at.y + 8}, 0, {220}, "R"), led = d.addAnalog("lightdiode", {at.x + 24, at.y + 8}, 0, {}, "LED");
  d.wire(board, kPin2, r, 0);
  d.wire(r, 1, led, 0);
  const ItemId ground = d.addAnalog("ground", {at.x + 30, at.y + 18});
  d.wire(led, 1, ground, 0);
  d.wire(board, kGroundPin, ground, 0);
}

Document blink() {
  Drawing d;
  addLight(d, addBoard(d, {0, 0}, R"(// The LED is on for half a second and off for half a second.
const int led = 2;

void setup() {
  Serial.begin(115200);
  pinMode(led, OUTPUT);
}

void loop() {
  digitalWrite(led, HIGH);
  Serial.println("on");
  delay(500);
  digitalWrite(led, LOW);
  Serial.println("off");
  delay(500);
}
)"));
  return d.doc;
}

// An LED and a button.
Document buttonAndLight(const char *code) {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, code);
  addLight(d, board);
  const ItemId button = d.addAnalog("pushcontact", {16, 14}, 0, {}, "Button");
  d.wire(board, kPin15, button, 0);
  for (const auto &[id, c] : std::map(d.doc.components))
    if (c.type == "ground") d.wire(button, 1, id, 0);
  return d.doc;
}

Document readButton() {
  return buttonAndLight(R"(// Each press of the button turns the LED on or off.
const int led = 2;
const int button = 15;

bool light = false;
int before = HIGH;

void setup() {
  Serial.begin(115200);
  pinMode(led, OUTPUT);
  pinMode(button, INPUT_PULLUP);  // HIGH until the button connects it to ground
}

void loop() {
  int now = digitalRead(button);
  if (before == HIGH && now == LOW) {
    light = !light;
    digitalWrite(led, light);
    Serial.println(light ? "LED on" : "LED off");
  }
  before = now;
  delay(20);  // a real button bounces for a few milliseconds
}
)");
}

// An LED and a potentiometer.
Document knobAndLight(const char *code) {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, code);
  addLight(d, board);
  const ItemId knob = d.addAnalog("potentiometer", {-20, -8}, 1, {10'000}, "Knob");
  d.wire(board, kPin34, knob, 2);
  d.wire(board, kSupplyPin, knob, 0);
  d.toGround(knob, 1, {-20, 0});
  return d.doc;
}

Document readPotentiometer() {
  return knobAndLight(R"(// The potentiometer sets how bright the LED is.
const int led = 2;
const int knob = 34;

void setup() {
  Serial.begin(115200);
  pinMode(led, OUTPUT);
}

void loop() {
  int value = analogRead(knob);              // 0 to 4095 for 0 V to 3.3 V
  int brightness = map(value, 0, 4095, 0, 255);
  analogWrite(led, brightness);
  Serial.printf("%4d = %.2f V\n", value, value * 3.3 / 4095);
  delay(200);
}
)");
}

Document twoTasks() {
  return knobAndLight(R"(// Two tasks run beside each other. One reads the potentiometer and puts a pause
// into a queue. The other one takes it out and blinks with it.
const int led = 2;
const int knob = 34;

QueueHandle_t pauses;

void readKnob(void *parameter) {
  int last = -100;
  for (;;) {  // a task never comes to its end
    int pause = map(analogRead(knob), 0, 4095, 50, 1000);
    if (abs(pause - last) > 10) {
      last = pause;
      xQueueSend(pauses, &pause, portMAX_DELAY);
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void blink(void *parameter) {
  int pause = 500;
  bool light = false;
  for (;;) {
    // Waits for a new pause, but not longer than the old one.
    if (xQueueReceive(pauses, &pause, pdMS_TO_TICKS(pause)) == pdTRUE) {
      Serial.printf("The pause is %d ms now\n", pause);
    } else {
      light = !light;
      digitalWrite(led, light);
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(led, OUTPUT);
  pauses = xQueueCreate(5, sizeof(int));  // room for five numbers
  xTaskCreate(readKnob, "read", 2048, NULL, 1, NULL);
  xTaskCreate(blink, "blink", 2048, NULL, 1, NULL);
}

void loop() {
  delay(1000);  // nothing to do here
}
)");
}

// --- Sensors with a program ---

constexpr std::uint32_t kPin22 = 16, kPin21 = 19, kPin19 = 20, kPin18 = 21, kPin5 = 22, kPin17 = 23, kPin4 = 25, kFiveVoltPin = 14;

void path(Drawing &d, ItemId from, std::uint32_t fromPin, ItemId to, std::uint32_t toPin, const edit::Path &corners) {
  const WireEnd a = WireEnd::ofPin(from, fromPin), b = WireEnd::ofPin(to, toPin);
  edit::Path all{edit::routeEnd(d.doc, a).point};
  all.insert(all.end(), corners.begin(), corners.end());
  all.push_back(edit::routeEnd(d.doc, b).point);
  edit::addWire(d.doc, a, b, all);
}
// A module with VCC, GND, SCL and SDA right of a board at the origin. All of them
// hang on the same four wires.
ItemId addOnBus(Drawing &d, ItemId board, const char *type, int y, std::vector<double> values = {}) {
  // The pins of every module are in the same column.
  const std::vector<PinShape> pins = findSymbol(type)->pins({});
  const ItemId id = d.addAnalog(type, {25 - pins[0].position.x, y}, 0, std::move(values));
  const auto row = [&](std::size_t pin) { return y + pins[pin].position.y; };
  path(d, board, kSupplyPin, id, 0, {{20, 14}, {20, row(0)}});
  path(d, board, kGroundPin, id, 1, {{23, 12}, {23, row(1)}});
  path(d, board, kPin22, id, 2, {{14, -12}, {14, row(2)}});
  path(d, board, kPin21, id, 3, row(3) == -6 ? edit::Path{} : edit::Path{{17, -6}, {17, row(3)}});
  return id;
}

Document findOnBus() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Asks at every I2C address whether somebody is there.
#include <Wire.h>

void setup() {
  Serial.begin(115200);
  Wire.begin();  // SDA is GPIO 21 and SCL is GPIO 22
}

void loop() {
  int found = 0;
  for (int address = 1; address < 127; address++) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      Serial.printf("Found a sensor at 0x%02X\n", address);
      found++;
    }
  }
  Serial.printf("%d found\n\n", found);
  delay(3000);
}
)");
  addOnBus(d, board, "bme280", -9);
  addOnBus(d, board, "bh1750", 5);
  addOnBus(d, board, "mpu6050", 19);
  return d.doc;
}

Document weatherStation() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A weather station: two sensors share the same two wires.
#include <Wire.h>
#include <Adafruit_BME280.h>
#include <BH1750.h>

Adafruit_BME280 air;
BH1750 light;

void setup() {
  Serial.begin(115200);
  Wire.begin();
  if (!air.begin(0x76)) {
    Serial.println("No BME280 at 0x76. Check its wires!");
    while (true) delay(1000);
  }
  light.begin();
}

void loop() {
  Serial.printf("Temperature  %.1f C\n", air.readTemperature());
  Serial.printf("Humidity     %.0f %%\n", air.readHumidity());
  Serial.printf("Pressure     %.0f hPa\n", air.readPressure() / 100);
  Serial.printf("Light        %.0f lx\n\n", light.readLightLevel());
  delay(2000);
}
)");
  addOnBus(d, board, "bme280", -9);
  addOnBus(d, board, "bh1750", 5);
  return d.doc;
}

// --- Serial ports, SPI and more pins ---

constexpr std::uint32_t kPin23 = 15, kPin16 = 24, kPin26 = 8, kPin27 = 9, kLeftGround = 13;

Document airQuality() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// How good is the air? Each sensor has a serial port of its own.
#include <MHZ19.h>
#include <PMS.h>

MHZ19 gas;
PMS dust(Serial2);
PMS::DATA data;

void setup() {
  Serial.begin(115200);
  Serial1.begin(9600, SERIAL_8N1, 18, 19);  // RX is GPIO 18, TX is GPIO 19
  Serial2.begin(9600, SERIAL_8N1, 16, 17);
  gas.begin(Serial1);
}

void loop() {
  if (dust.read(data)) {  // the PMS5003 sends its values once in a second
    int co2 = gas.getCO2();
    int pm25 = data.PM_AE_UG_2_5;
    Serial.printf("CO2    %4d ppm    %s\n", co2, co2 > 1000 ? "open a window!" : "good");
    Serial.printf("PM2.5  %4d ug/m3  %s\n\n", pm25, pm25 > 25 ? "too much dust!" : "good");
  }
}
)");
  const ItemId gas = d.addAnalog("mhz19", {30, -10}), dust = d.addAnalog("pms5003", {30, 13});
  path(d, board, kFiveVoltPin, gas, 0, {{-11, 14}, {-11, -18}, {20, -18}, {20, -14}});
  path(d, board, kGroundPin, gas, 1, {{23, 12}, {23, -12}});
  path(d, board, kPin19, gas, 2, {{14, -4}, {14, -10}});
  path(d, board, kPin18, gas, 3, {{17, -2}, {17, -8}});
  path(d, board, kFiveVoltPin, dust, 0, {{-11, 14}, {-11, -18}, {20, -18}, {20, 8}});
  path(d, board, kGroundPin, dust, 1, {{23, 12}, {23, 10}});
  path(d, board, kPin17, dust, 3, {{17, 2}, {17, 14}});
  path(d, board, kPin16, dust, 4, {{14, 4}, {14, 16}});
  return d.doc;
}

Document twoBoards() {
  Drawing d;
  const ItemId sender = addBoard(d, {0, 0}, R"(// Sends the position of the knob to the other board, and prints its answer.
const int knob = 34;

void setup() {
  Serial.begin(115200);
  Serial1.begin(9600, SERIAL_8N1, 16, 17);  // RX is GPIO 16, TX is GPIO 17
}

void loop() {
  int percent = map(analogRead(knob), 0, 4095, 0, 100);
  Serial1.println(percent);

  String answer = Serial1.readStringUntil('\n');
  answer.trim();
  Serial.println("The other board says: " + answer);
  delay(200);
}
)");
  const ItemId receiver = addBoard(d, {46, 0}, R"(// Waits for a number, sets the brightness of the LED with it, and answers.
const int led = 2;

void setup() {
  Serial.begin(115200);
  Serial1.begin(9600, SERIAL_8N1, 26, 27);  // RX is GPIO 26, TX is GPIO 27
  pinMode(led, OUTPUT);
}

void loop() {
  if (Serial1.available()) {
    int percent = Serial1.readStringUntil('\n').toInt();
    analogWrite(led, percent * 255 / 100);
    Serial1.printf("%d %% it is\n", percent);
    Serial.println(percent);
  }
}
)");
  edit::setLabel(d.doc, sender, "Sender");
  edit::setLabel(d.doc, receiver, "Receiver");
  path(d, sender, kPin17, receiver, kPin26, {});
  path(d, sender, kPin16, receiver, kPin27, {});
  path(d, sender, kGroundPin, receiver, kLeftGround, {});
  addLight(d, receiver);
  const ItemId knob = d.addAnalog("potentiometer", {-24, -8}, 3, {10'000}, "Knob");
  d.wire(sender, kPin34, knob, 2);
  d.wire(sender, kSupplyPin, knob, 1);
  d.toGround(knob, 0, {-24, 0});
  return d.doc;
}

Document oven() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// An oven that is to have 200 degrees. The LED of the board stands for its heater.
#include <max6675.h>

const int heater = 2;
const int sck = 18, cs = 5, so = 19;
MAX6675 probe(sck, cs, so);

void setup() {
  Serial.begin(115200);
  pinMode(heater, OUTPUT);
  delay(500);  // the MAX6675 measures for the first time
}

void loop() {
  float celsius = probe.readCelsius();
  if (celsius < 195) digitalWrite(heater, HIGH);
  if (celsius > 205) digitalWrite(heater, LOW);
  Serial.printf("%.2f C, heater %s\n", celsius, digitalRead(heater) ? "on" : "off");
  delay(500);  // it needs 0.22 seconds for each value
}
)");
  const ItemId probe = d.addAnalog("max6675", {30, -12});
  path(d, board, kGroundPin, probe, 0, {{23, 12}, {23, -16}});
  path(d, board, kSupplyPin, probe, 1, {{20, 14}, {20, -14}});
  path(d, board, kPin18, probe, 2, {{14, -2}, {14, -12}});
  path(d, board, kPin5, probe, 3, {{17, 0}, {17, -10}});
  path(d, board, kPin19, probe, 4, {{12, -4}, {12, -8}});
  return d.doc;
}

Document threeKnobs() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Eight more voltages for only four pins: an MCP3008 on SPI.
#include <Adafruit_MCP3008.h>

Adafruit_MCP3008 adc;

void setup() {
  Serial.begin(115200);
  adc.begin(5);  // CS is GPIO 5; SCK 18, MISO 19 and MOSI 23 are fixed
}

void loop() {
  for (int channel = 0; channel < 3; channel++) {
    int value = adc.readADC(channel);  // 0 to 1023
    Serial.printf("CH%d %4d ", channel, value);
    for (int i = 0; i < value / 40; i++) Serial.print('#');
    Serial.println();
  }
  Serial.println();
  delay(500);
}
)");
  const ItemId chip = d.addAnalog("mcp3008", {30, 5}, 2); // turned, so that its inputs look to the knobs
  path(d, board, kPin18, chip, 11, {{14, -2}, {14, 6}});
  path(d, board, kPin19, chip, 12, {{16, -4}, {16, 4}});
  path(d, board, kPin23, chip, 13, {{18, -14}, {18, 2}});
  path(d, board, kPin5, chip, 14, {});
  path(d, board, kGroundPin, chip, 10, {{20, 12}, {20, 8}});
  path(d, board, kGroundPin, chip, 15, {{20, 12}, {20, -2}});
  path(d, board, kSupplyPin, chip, 8, {{23, 14}, {23, 12}});
  path(d, board, kSupplyPin, chip, 9, {{23, 14}, {23, 10}});
  const char *const names[] = {"A", "B", "C"};
  for (int i = 0; i < 3; ++i) { // the lowest pin is CH0
    const int y = 20 - 13 * i;
    const ItemId knob = d.addAnalog("potentiometer", {52, y}, 1, {10'000}, names[i]);
    path(d, chip, static_cast<std::uint32_t>(i), knob, 2, {{39 + 3 * i, 12 - 2 * i}, {39 + 3 * i, y}});
    path(d, board, kSupplyPin, knob, 0, {{23, 14}, {23, 28}, {64, 28}, {64, y - 5}, {52, y - 5}});
    d.toGround(knob, 1, {52, y + 5});
  }
  return d.doc;
}

Document morePins() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Eight more pins for only two wires: a PCF8574 on I2C.
#include <Wire.h>
#include <PCF8574.h>

PCF8574 pins(0x20);
int at = 0;

void setup() {
  Serial.begin(115200);
  Wire.begin();
  if (!pins.begin()) Serial.println("No PCF8574 at 0x20. Check its wires!");
}

void loop() {
  bool pressed = pins.read(7) == LOW;  // a pin that reads stays HIGH
  at = (at + (pressed ? 3 : 1)) % 4;   // the button turns the direction around
  uint8_t all = 0xFF;
  bitClear(all, at);                   // LOW: the current flows into the pin
  pins.write8(all);
  delay(250);
}
)");
  const ItemId chip = addOnBus(d, board, "pcf8574", -8);
  for (int i = 0; i < 4; ++i) {
    const int y = -26 + 7 * i, turn = 46 - 3 * i;
    const ItemId led = d.addAnalog("lightdiode", {54, y}, 2), r = d.addAnalog("resistor", {62, y}, 0, {330});
    path(d, chip, static_cast<std::uint32_t>(5 + i), led, 1, y == -15 + 2 * i ? edit::Path{} : edit::Path{{turn, -15 + 2 * i}, {turn, y}});
    path(d, led, 0, r, 0, {});
    path(d, board, kSupplyPin, r, 1, {{20, 14}, {20, 18}, {70, 18}, {70, y}});
  }
  const ItemId button = d.addAnalog("pushcontact", {54, 5}, 0, {}, "Turn around");
  path(d, chip, 12, button, 0, {{40, -1}, {40, 5}});
  path(d, board, kGroundPin, button, 1, {{23, 12}, {60, 12}, {60, 5}});
  return d.doc;
}

Document equalSensors() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Two sensors with the same address. The TCA9548A connects one of them at a time.
#include <Wire.h>
#include <TCA9548.h>
#include <Adafruit_AHTX0.h>

TCA9548 ways(0x70);
Adafruit_AHTX0 inside, outside;

float temperatureOf(Adafruit_AHTX0 &sensor, int way) {
  ways.selectChannel(way);
  sensors_event_t humidity, temperature;
  sensor.getEvent(&humidity, &temperature);
  return temperature.temperature;
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  ways.begin();
  ways.selectChannel(3);
  inside.begin();
  ways.selectChannel(7);
  outside.begin();
}

void loop() {
  Serial.printf("Inside %.1f C, outside %.1f C\n", temperatureOf(inside, 3), temperatureOf(outside, 7));
  delay(1000);
}
)");
  const ItemId ways = addOnBus(d, board, "tca9548a", -4);
  const ItemId inside = d.addAnalog("aht20", {54, -20}, 0, {}, "Inside"), outside = d.addAnalog("aht20", {54, 12}, 0, {}, "Outside");
  path(d, ways, 11, inside, 3, {{41, -13}, {41, -17}});
  path(d, ways, 12, inside, 2, {{44, -11}, {44, -19}});
  path(d, ways, 19, outside, 3, {{41, 3}, {41, 15}});
  path(d, ways, 20, outside, 2, {{38, 5}, {38, 13}});
  path(d, board, kSupplyPin, inside, 0, {{20, 14}, {20, -23}});
  path(d, board, kGroundPin, inside, 1, {{23, 12}, {23, -21}});
  path(d, board, kSupplyPin, outside, 0, {{20, 14}, {20, 21}, {46, 21}, {46, 9}});
  path(d, board, kGroundPin, outside, 1, {{23, 12}, {23, 18}, {44, 18}, {44, 11}});
  return d.doc;
}

Document codeLock() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A lock with a secret code: 3, 1, 4. The LED of the board stands for the open door.
#include <Wire.h>
#include <Adafruit_MPR121.h>

const int code[] = {3, 1, 4};
const int length = 3;
const int door = 2;

Adafruit_MPR121 keys;
int right = 0;  // how many keys were right so far
uint16_t before = 0;

void setup() {
  Serial.begin(115200);
  pinMode(door, OUTPUT);
  if (!keys.begin(0x5A)) Serial.println("No MPR121 at 0x5A. Check its wires!");
}

void loop() {
  uint16_t now = keys.touched();  // one bit for each key
  for (int key = 0; key < 12; key++) {
    if (!bitRead(now, key) || bitRead(before, key)) continue;
    digitalWrite(door, LOW);
    right = key == code[right] ? right + 1 : key == code[0] ? 1 : 0;
    Serial.printf("Key %d\n", key);
    if (right == length) {
      Serial.println("Open!");
      digitalWrite(door, HIGH);
      right = 0;
    }
  }
  before = now;
  delay(20);
}
)");
  addOnBus(d, board, "mpr121", -8);
  return d.doc;
}

// --- Displays with a program ---

// An LCD needs the 5 V, which are at the other side of the board.
ItemId addLcd(Drawing &d, ItemId board, const char *type, int y) {
  const int x = 25 - findSymbol(type)->pins({})[0].position.x;
  const ItemId id = d.addAnalog(type, {x, y});
  path(d, board, kFiveVoltPin, id, 0, {{-11, 14}, {-11, -18}, {20, -18}, {20, y - 3}});
  path(d, board, kGroundPin, id, 1, {{23, 12}, {23, y - 1}});
  path(d, board, kPin22, id, 2, {{14, -12}, {14, y + 1}});
  path(d, board, kPin21, id, 3, {{17, -6}, {17, y + 3}});
  return id;
}

Document weatherOnOled() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// The weather on an OLED. Everything is drawn first, then display() shows it.
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_BME280.h>

Adafruit_SSD1306 display(128, 64, &Wire, -1);
Adafruit_BME280 air;

void setup() {
  Serial.begin(115200);
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.setTextColor(SSD1306_WHITE);
  if (!air.begin(0x76)) Serial.println("No BME280 at 0x76. Check its wires!");
}

void loop() {
  float temperature = air.readTemperature();
  float humidity = air.readHumidity();

  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("Weather");
  display.drawFastHLine(0, 10, 128, SSD1306_WHITE);

  display.setTextSize(2);
  display.setCursor(0, 18);
  display.print(temperature, 1);
  display.print((char)247);  // the degree sign
  display.print("C");

  display.setTextSize(1);
  display.setCursor(0, 40);
  display.printf("%.0f %%  %.0f hPa", humidity, air.readPressure() / 100);

  // A bar for the humidity: 100 % fill it.
  display.drawRoundRect(0, 52, 128, 12, 4, SSD1306_WHITE);
  display.fillRect(3, 55, humidity * 122 / 100, 6, SSD1306_WHITE);
  display.display();
  delay(200);
}
)");
  addOnBus(d, board, "ssd1306", -9);
  addOnBus(d, board, "bme280", 7);
  return d.doc;
}

Document curveOnOled() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Draws the voltage of the knob as a curve that moves to the left.
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

const int knob = 34;
Adafruit_SSD1306 display(128, 64, &Wire, -1);
float volts[128];  // the last ones, one for each column

void setup() {
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.setTextColor(SSD1306_WHITE);
}

int rowOf(float v) {
  return 63 - v / 3.3 * 50;  // 0 V at the bottom, 3.3 V below the text
}

void loop() {
  for (int x = 0; x < 127; x++) volts[x] = volts[x + 1];
  volts[127] = analogReadMilliVolts(knob) / 1000.0;

  display.clearDisplay();
  display.setCursor(0, 0);
  display.printf("%.2f V", volts[127]);
  for (int x = 1; x < 128; x++) {
    display.drawLine(x - 1, rowOf(volts[x - 1]), x, rowOf(volts[x]), SSD1306_WHITE);
  }
  display.display();
  delay(30);
}
)");
  addOnBus(d, board, "ssd1306", -3);
  const ItemId knob = d.addAnalog("potentiometer", {-20, -8}, 1, {10'000}, "Knob");
  d.wire(board, kPin34, knob, 2);
  d.wire(board, kSupplyPin, knob, 0);
  d.toGround(knob, 1, {-20, 0});
  return d.doc;
}

Document thermometerOnLcd() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A thermometer on an LCD, with letters that the program draws itself.
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);  // address, columns, rows
DHT dht(4, DHT22);                   // its data pin is at GPIO 4

// Eight rows with five dots each.
uint8_t thermometer[8] = {0b00100, 0b01010, 0b01010, 0b01010, 0b01110, 0b11111, 0b11111, 0b01110};
uint8_t drop[8] = {0b00100, 0b00100, 0b01010, 0b01010, 0b10001, 0b10001, 0b10001, 0b01110};

void setup() {
  lcd.init();
  lcd.backlight();
  lcd.createChar(1, thermometer);
  lcd.createChar(2, drop);
  lcd.print("Good morning!");
  dht.begin();
}

void loop() {
  delay(2000);  // the DHT22 needs two seconds for each measurement
  lcd.setCursor(0, 0);
  lcd.write(1);
  lcd.printf(" %.1f ", dht.readTemperature());
  lcd.print((char)223);  // the degree sign of an LCD
  lcd.print("C        ");  // spaces cover what was there before
  lcd.setCursor(0, 1);
  lcd.write(2);
  lcd.printf(" %.0f %%   ", dht.readHumidity());
}
)");
  addLcd(d, board, "lcd1602", -4);
  const ItemId sensor = d.addAnalog("dht22", {30, 9});
  path(d, board, kSupplyPin, sensor, 0, {{20, 14}, {20, 7}});
  path(d, board, kPin4, sensor, 1, {{11, 6}, {11, 9}});
  path(d, board, kGroundPin, sensor, 2, {{23, 12}, {23, 11}});
  return d.doc;
}

Document overviewOnLcd() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Four lines with 20 letters: a weather station at a glance.
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_BME280.h>

LiquidCrystal_I2C lcd(0x27, 20, 4);
Adafruit_BME280 air;

void setup() {
  lcd.init();
  lcd.backlight();
  air.begin(0x76);
}

void loop() {
  lcd.setCursor(0, 0);
  lcd.printf("Temperature%5.1f %cC", air.readTemperature(), 223);
  lcd.setCursor(0, 1);
  lcd.printf("Humidity   %5.0f %%", air.readHumidity());
  lcd.setCursor(0, 2);
  lcd.printf("Pressure   %5.0f hPa", air.readPressure() / 100);
  lcd.setCursor(0, 3);
  lcd.printf("Running    %5lu s", millis() / 1000);
  delay(500);
}
)");
  addLcd(d, board, "lcd2004", -4);
  const ItemId sensor = d.addAnalog("bme280", {30, 16});
  path(d, board, kSupplyPin, sensor, 0, {{20, 14}, {20, 13}});
  path(d, board, kGroundPin, sensor, 1, {{23, 12}, {23, 15}});
  path(d, board, kPin22, sensor, 2, {{14, -12}, {14, 17}});
  path(d, board, kPin21, sensor, 3, {{17, -6}, {17, 19}});
  return d.doc;
}

Document tooWarm() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// The LED of the board goes on when it is too warm.
#include <DHT.h>

const int led = 2;
DHT dht(4, DHT22);  // its data pin is at GPIO 4

void setup() {
  Serial.begin(115200);
  pinMode(led, OUTPUT);
  dht.begin();
}

void loop() {
  delay(2000);  // the DHT22 needs two seconds for each measurement
  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();
  if (isnan(temperature) || isnan(humidity)) {
    Serial.println("The sensor does not answer");
    return;
  }
  digitalWrite(led, temperature > 28 ? HIGH : LOW);
  Serial.printf("%.1f C, %.1f %%\n", temperature, humidity);
}
)");
  const ItemId sensor = d.addAnalog("dht22", {28, 4});
  path(d, board, kSupplyPin, sensor, 0, {{17, 14}, {17, 2}});
  path(d, board, kPin4, sensor, 1, {{14, 6}, {14, 4}});
  path(d, board, kGroundPin, sensor, 2, {{20, 12}, {20, 6}});
  return d.doc;
}

Document twoThermometers() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Many thermometers can share one wire, because each has a number of its own.
#include <OneWire.h>
#include <DallasTemperature.h>

OneWire wire(4);  // the data pin of all of them is at GPIO 4
DallasTemperature sensors(&wire);

void setup() {
  Serial.begin(115200);
  sensors.begin();
  Serial.printf("%d thermometers\n", sensors.getDeviceCount());
}

void loop() {
  sensors.requestTemperatures();  // takes 0.75 seconds
  for (int i = 0; i < sensors.getDeviceCount(); i++) {
    Serial.printf("Number %d: %.2f C\n", i + 1, sensors.getTempCByIndex(i));
  }
  delay(1000);
}
)");
  const ItemId up = d.addAnalog("resistor", {14, 10}, 1, {4700});
  path(d, board, kPin4, up, 0, {{14, 6}});
  path(d, board, kSupplyPin, up, 1, {{14, 14}});
  for (const int y : {-4, 6}) {
    const ItemId sensor = d.addAnalog("ds18b20", {30, y}, 0, {}, y < 0 ? "Outside" : "Inside");
    path(d, board, kSupplyPin, sensor, 0, {{20, 14}, {20, y - 2}});
    path(d, board, kPin4, sensor, 1, y == 6 ? edit::Path{} : edit::Path{{17, 6}, {17, y}});
    path(d, board, kGroundPin, sensor, 2, {{11, 12}, {11, 17}, {23, 17}, {23, y + 2}});
  }
  return d.doc;
}

Document parkingAid() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Measures a distance with sound. The LED of the board blinks faster when
// something comes closer.
const int trig = 5;
const int echo = 18;
const int led = 2;

void setup() {
  Serial.begin(115200);
  pinMode(trig, OUTPUT);
  pinMode(echo, INPUT);
  pinMode(led, OUTPUT);
}

float distance() {
  digitalWrite(trig, HIGH);  // a short pulse starts it
  delayMicroseconds(10);
  digitalWrite(trig, LOW);
  long time = pulseIn(echo, HIGH);  // microseconds, there and back
  return time * 0.0343 / 2;         // sound travels 0.0343 cm in one
}

void loop() {
  float cm = distance();
  Serial.printf("%.1f cm\n", cm);
  if (cm < 100) {
    digitalWrite(led, HIGH);
    delay(50);
    digitalWrite(led, LOW);
  }
  delay(constrain(cm * 5, 60, 500));
}
)");
  const ItemId sensor = d.addAnalog("hcsr04", {36, 7});
  const ItemId r1 = d.addAnalog("resistor", {20, 8}, 0, {1000}, "R1"), r2 = d.addAnalog("resistor", {14, 13}, 1, {2000}, "R2");
  path(d, board, kFiveVoltPin, sensor, 0, {{-11, 14}, {-11, 24}, {26, 24}, {26, 4}});
  path(d, board, kPin5, sensor, 1, {{29, 0}, {29, 6}});
  path(d, r1, 1, sensor, 2, {});
  path(d, board, kPin18, r1, 0, {{14, -2}, {14, 8}});
  path(d, r1, 0, r2, 0, {{14, 8}});
  const ItemId ground = d.addAnalog("ground", {14, 20});
  path(d, r2, 1, ground, 0, {});
  path(d, sensor, 3, ground, 0, {{29, 10}, {29, 18}});
  path(d, board, kGroundPin, ground, 0, {{11, 12}, {11, 18}});
  return d.doc;
}

Document spiritLevel() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// How is the board tilted? Gravity tells it.
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>

Adafruit_MPU6050 mpu;

void setup() {
  Serial.begin(115200);
  if (!mpu.begin()) {
    Serial.println("No MPU6050 found");
    while (true) delay(1000);
  }
}

void loop() {
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);
  float x = a.acceleration.x, y = a.acceleration.y, z = a.acceleration.z;
  float roll = atan2(y, z) * 180 / PI;
  float pitch = atan2(-x, sqrt(y * y + z * z)) * 180 / PI;
  Serial.printf("roll %.0f  pitch %.0f  turn %.0f per second\n", roll, pitch, g.gyro.z * 180 / PI);
  delay(500);
}
)");
  addOnBus(d, board, "mpu6050", -9);
  return d.doc;
}

Document energyMeter() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Measures how much power a lamp takes from its battery.
#include <Wire.h>
#include <Adafruit_INA219.h>

Adafruit_INA219 meter;
float used = 0;  // milliwatt hours

void setup() {
  Serial.begin(115200);
  meter.begin();
}

void loop() {
  float volts = meter.getBusVoltage_V();
  float current = meter.getCurrent_mA();
  used += volts * current / 3600;  // for one second
  Serial.printf("%.2f V  %.0f mA  %.0f mW  used %.3f mWh\n", volts, current, volts * current, used);
  delay(1000);
}
)");
  const ItemId meter = addOnBus(d, board, "ina219", -9);
  const ItemId battery = d.addAnalog("battery", {42, -4}, 0, {9, 0.5}), key = d.addAnalog("contact", {52, -8}, 0, {}, "Lamp"), lamp = d.addAnalog("lamp", {60, -2}, 1, {9, 2});
  d.wire(battery, 0, meter, 4);
  path(d, meter, 5, key, 0, {{46, -8}, {46, -8}});
  d.wire(key, 1, lamp, 0);
  const ItemId ground = d.addAnalog("ground", {50, 8});
  d.wire(battery, 1, ground, 0);
  d.wire(lamp, 1, ground, 0);
  return d.doc;
}

Document motorSwitch() {
  Drawing d;
  const ItemId battery = d.addAnalog("battery", {0, 10}, 0, {6, 0}), button = d.addAnalog("pushcontact", {10, 14}, 0, {}, "Go");
  const ItemId down = d.addAnalog("resistor", {17, 20}, 1, {10'000}), t = d.addAnalog("nmos", {26, 14}, 0, {2, 1, 5});
  const ItemId motor = d.addAnalog("motor", {27, 4}, 1, {}, "Wheel"), diode = d.addAnalog("diode", {37, 4}, 3);
  d.wire(battery, 0, motor, 0);
  d.wire(battery, 0, button, 0);
  d.wire(motor, 0, diode, 1);
  d.wire(button, 1, t, 0);
  d.wire(down, 0, t, 0);
  d.wire(motor, 1, t, 1);
  d.wire(diode, 0, t, 1);
  d.toGround(battery, 1, {0, 27});
  d.toGround(down, 1, {17, 27});
  d.toGround(t, 2, {27, 27});
  return d.doc;
}

// The 5 V are at the other side of the board; this way leads below it.
void toFiveVolts(Drawing &d, ItemId board, ItemId to, std::uint32_t pin, int x, int y) {
  path(d, board, kFiveVoltPin, to, pin, {{-11, 14}, {-11, 20}, {x, 20}, {x, y}});
}
void addKnob(Drawing &d, ItemId board) {
  const ItemId knob = d.addAnalog("potentiometer", {-20, -8}, 1, {10'000}, "Knob");
  d.wire(board, kPin34, knob, 2);
  d.wire(board, kSupplyPin, knob, 0);
  d.toGround(knob, 1, {-20, 0});
}

Document servoAndKnob() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// The servo goes where the knob stands.
#include <ESP32Servo.h>

const int knob = 34;
Servo servo;

void setup() {
  servo.attach(18);
}

void loop() {
  int value = analogRead(knob);              // 0 to 4095
  int angle = map(value, 0, 4095, 0, 180);   // degrees
  servo.write(angle);
  delay(20);
}
)");
  const ItemId servo = d.addAnalog("sg90", {24, -4});
  toFiveVolts(d, board, servo, 0, 14, -6);
  path(d, board, kGroundPin, servo, 1, {{16, 12}, {16, -4}});
  path(d, board, kPin18, servo, 2, {});
  addKnob(d, board);
  return d.doc;
}

Document servoAndDistance() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A pointer for the distance: 0 degrees at 0 cm, 180 degrees at 200 cm.
#include <ESP32Servo.h>

const int trigger = 5, echo = 18;
Servo servo;

void setup() {
  Serial.begin(115200);
  pinMode(trigger, OUTPUT);
  pinMode(echo, INPUT);
  servo.attach(19);
}

void loop() {
  digitalWrite(trigger, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigger, LOW);
  float cm = pulseIn(echo, HIGH) * 0.0343 / 2;

  int angle = constrain(cm * 180 / 200, 0, 180);
  servo.write(angle);
  Serial.printf("%.0f cm, %d degrees\n", cm, angle);
  delay(100);
}
)");
  const ItemId sensor = d.addAnalog("hcsr04", {36, 7}), servo = d.addAnalog("sg90", {36, -10});
  const ItemId r1 = d.addAnalog("resistor", {20, 8}, 0, {1000}, "R1"), r2 = d.addAnalog("resistor", {14, 13}, 1, {2000}, "R2");
  path(d, board, kFiveVoltPin, sensor, 0, {{-11, 14}, {-11, 24}, {26, 24}, {26, 4}});
  path(d, board, kFiveVoltPin, servo, 0, {{-11, 14}, {-11, 24}, {26, 24}, {26, -12}});
  path(d, board, kPin5, sensor, 1, {{29, 0}, {29, 6}});
  path(d, r1, 1, sensor, 2, {});
  path(d, board, kPin18, r1, 0, {{14, -2}, {14, 8}});
  path(d, r1, 0, r2, 0, {{14, 8}});
  path(d, board, kPin19, servo, 2, {{20, -4}, {20, -8}});
  const ItemId ground = d.addAnalog("ground", {14, 20});
  path(d, r2, 1, ground, 0, {});
  path(d, sensor, 3, ground, 0, {{29, 10}, {29, 18}});
  path(d, servo, 1, ground, 0, {{24, -10}, {24, 18}});
  path(d, board, kGroundPin, ground, 0, {{11, 12}, {11, 18}});
  return d.doc;
}

Document motorWithDriver() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// One knob for direction and speed: the middle is stop.
const int knob = 34;
const int enable = 18, in1 = 5, in2 = 17;  // of the L298N

void setup() {
  pinMode(in1, OUTPUT);
  pinMode(in2, OUTPUT);
}

void loop() {
  int speed = map(analogRead(knob), 0, 4095, -255, 255);
  if (abs(speed) < 30) speed = 0;  // so that the middle is easy to find

  digitalWrite(in1, speed > 0);    // the two inputs choose the direction
  digitalWrite(in2, speed < 0);
  analogWrite(enable, abs(speed)); // and PWM the speed
  delay(20);
}
)");
  const ItemId driver = d.addAnalog("l298n", {26, 0}), motor = d.addAnalog("motor", {38, -5}, 1, {12, 200, 0.8}, "Wheel");
  const ItemId battery = d.addAnalog("battery", {14, -13}, 0, {12, 0});
  path(d, battery, 0, driver, 0, {{19, -16}, {19, -8}});
  path(d, battery, 1, driver, 1, {{14, -6}});
  path(d, board, kGroundPin, driver, 1, {{11, 12}, {11, -6}});
  path(d, board, kPin18, driver, 3, {});
  path(d, board, kPin5, driver, 4, {});
  path(d, board, kPin17, driver, 5, {});
  path(d, driver, 9, motor, 0, {});
  path(d, driver, 10, motor, 1, {});
  addKnob(d, board);
  return d.doc;
}

Document stepperWithDarlingtons() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A quarter turn there and back. The motor needs 2048 steps for a whole one.
#include <Stepper.h>

// Pins for I1, I3, I2, I4: the coils follow each other in this order.
Stepper motor(2048, 19, 5, 18, 17);

void setup() {
  motor.setSpeed(12);  // turns in a minute; more than 17 is too fast for it
}

void loop() {
  motor.step(512);
  delay(500);
  motor.step(-512);
  delay(500);
}
)");
  const ItemId driver = d.addAnalog("uln2003", {18, 3}), motor = d.addAnalog("byj48", {34, 0});
  path(d, board, kPin19, driver, 0, {});
  path(d, board, kPin18, driver, 1, {});
  path(d, board, kPin5, driver, 2, {});
  path(d, board, kPin17, driver, 3, {});
  path(d, board, kGroundPin, driver, 7, {{11, 12}, {11, 10}});
  for (std::uint32_t coil = 0; coil < 4; ++coil) path(d, driver, 15 - coil, motor, coil, {});
  toFiveVolts(d, board, motor, 4, 26, 4);
  path(d, driver, 8, motor, 4, {{26, 10}, {26, 4}});
  return d.doc;
}

Document stepperWithA4988() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Whole turns that start and stop softly, as in a 3D printer.
#include <AccelStepper.h>

AccelStepper motor(AccelStepper::DRIVER, 18, 5);  // STEP and DIR

void setup() {
  motor.setMaxSpeed(400);      // steps in a second
  motor.setAcceleration(400);  // and how fast that changes
}

void loop() {
  if (motor.distanceToGo() == 0) {
    delay(500);
    motor.moveTo(motor.currentPosition() == 0 ? 400 : 0);  // 200 steps are one turn
  }
  motor.run();  // as often as possible
}
)");
  const ItemId driver = d.addAnalog("a4988", {24, -7}), motor = d.addAnalog("nema17", {40, -7});
  const ItemId battery = d.addAnalog("battery", {33, -21}, 0, {12, 0.1});
  path(d, board, kPin18, driver, 6, {});
  path(d, board, kPin5, driver, 7, {});
  path(d, driver, 4, driver, 5, {{16, -6}, {16, -4}});
  path(d, driver, 13, motor, 1, {});
  path(d, driver, 12, motor, 0, {});
  path(d, driver, 11, motor, 2, {});
  path(d, driver, 10, motor, 3, {});
  path(d, battery, 0, driver, 8, {{31, -24}, {31, -14}});
  path(d, battery, 1, driver, 9, {{33, -12}});
  path(d, board, kSupplyPin, driver, 14, {{33, 14}, {33, -2}});
  path(d, board, kGroundPin, driver, 15, {{31, 12}, {31, 0}});
  return d.doc;
}

Document robotArm() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Three joints of a robot arm. The PCA9685 makes the pulses for up to 16 servos.
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

Adafruit_PWMServoDriver servos;
float now[3] = {90, 90, 90};  // degrees

void turn(int joint, float degrees) {
  now[joint] = degrees;
  servos.writeMicroseconds(joint, 544 + degrees * (2400 - 544) / 180);
}

// All three arrive at the same time.
void moveTo(float base, float shoulder, float hand) {
  float to[] = {base, shoulder, hand}, from[] = {now[0], now[1], now[2]};
  for (int step = 1; step <= 40; step++) {
    for (int joint = 0; joint < 3; joint++) turn(joint, from[joint] + (to[joint] - from[joint]) * step / 40);
    delay(20);
  }
  delay(400);
}

void setup() {
  servos.begin();
  servos.setPWMFreq(50);  // servos want 50 pulses in a second
}

void loop() {
  moveTo(30, 60, 90);
  moveTo(30, 60, 150);   // the hand closes
  moveTo(150, 120, 150);
  moveTo(150, 120, 90);  // and opens
}
)");
  const ItemId chip = addOnBus(d, board, "pca9685", 0), battery = d.addAnalog("battery", {43, 16}, 0, {5, 0}, "Servos");
  const ItemId base = d.addAnalog("sg90", {52, -14}, 0, {}, "Base"), shoulder = d.addAnalog("sg90", {52, -4}, 0, {}, "Shoulder"), hand = d.addAnalog("sg90", {52, 6}, 0, {}, "Hand");
  path(d, chip, 5, base, 2, {{38, -7}, {38, -12}});
  path(d, chip, 6, shoulder, 2, {{40, -5}, {40, -2}});
  path(d, chip, 7, hand, 2, {{38, -3}, {38, 8}});
  path(d, battery, 0, hand, 0, {{43, 4}});
  path(d, battery, 0, shoulder, 0, {{43, -6}});
  path(d, battery, 0, base, 0, {{43, -16}});
  path(d, battery, 1, hand, 1, {{45, 19}, {45, 6}});
  path(d, battery, 1, shoulder, 1, {{45, 19}, {45, -4}});
  path(d, battery, 1, base, 1, {{45, 19}, {45, -14}});
  path(d, board, kGroundPin, battery, 1, {{11, 12}, {11, 19}});
  return d.doc;
}

Document wheelsAndWalls() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A small robot that avoids walls. Its wheels are servos that turn without end:
// the pulse is their speed, and 1500 microseconds are standstill.
#include <ESP32Servo.h>

const int eye = 34;
Servo left, right;

void drive(int leftSpeed, int rightSpeed) {  // -100 to 100
  left.writeMicroseconds(1500 + 5 * leftSpeed);
  right.writeMicroseconds(1500 - 5 * rightSpeed);  // it sits the other way around
}

void setup() {
  Serial.begin(115200);
  left.attach(18);
  right.attach(15);
}

void loop() {
  float volts = analogReadMilliVolts(eye) / 1000.0;
  float cm = 27.86 * pow(max(volts, 0.3f), -1.15);  // the curve of the GP2Y0A21
  if (cm > 25) {
    drive(100, 100);
    Serial.printf("%.0f cm, straight on\n", cm);
  } else {
    drive(60, -60);
    Serial.printf("%.0f cm, a wall! It turns.\n", cm);
  }
  delay(200);
}
)");
  const ItemId eye = d.addAnalog("sharpir", {-24, -8}, 2), left = d.addAnalog("fs90r", {26, -4}, 0, {}, "Left"), right = d.addAnalog("fs90r", {26, 8}, 0, {}, "Right");
  path(d, eye, 1, board, kPin34, {});
  path(d, board, kFiveVoltPin, eye, 0, {{-13, 14}, {-13, -6}});
  path(d, board, kFiveVoltPin, left, 0, {{-13, 14}, {-13, 20}, {14, 20}, {14, -6}});
  path(d, board, kFiveVoltPin, right, 0, {{-13, 14}, {-13, 20}, {14, 20}, {14, 6}});
  path(d, board, kPin18, left, 2, {});
  path(d, board, kPin15, right, 2, {});
  path(d, board, kGroundPin, left, 1, {{17, 12}, {17, -4}});
  path(d, board, kGroundPin, right, 1, {{17, 12}, {17, 8}});
  const ItemId ground = d.addAnalog("ground", {-16, 0});
  path(d, eye, 2, ground, 0, {{-16, -10}});
  return d.doc;
}

Document brushlessAndKnob() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// The controller of a brushless motor listens to the same pulses as a servo:
// 1000 microseconds are standstill, 2000 the full speed.
#include <ESP32Servo.h>

const int knob = 34;
Servo motor;

void setup() {
  Serial.begin(115200);
  motor.attach(18, 1000, 2000);
  motor.writeMicroseconds(1000);  // it starts only after it has seen standstill
  Serial.println("Wait...");
  delay(2500);
  Serial.println("Ready");
}

void loop() {
  int pulse = map(analogRead(knob), 0, 4095, 1000, 2000);
  motor.writeMicroseconds(pulse);
  Serial.printf("%d us\n", pulse);
  delay(200);
}
)");
  const ItemId motor = d.addAnalog("bldc", {30, -3}), battery = d.addAnalog("battery", {16, -14}, 0, {11.1, 0.02});
  path(d, battery, 0, motor, 0, {{25, -17}, {25, -6}});
  path(d, battery, 1, motor, 1, {{16, -4}});
  path(d, board, kPin18, motor, 2, {});
  path(d, board, kGroundPin, motor, 1, {{11, 12}, {11, -4}});
  addKnob(d, board);
  return d.doc;
}

// --- Movement, weight and weather with a program ---

Document kitchenScale() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A scale. It has to be empty when it starts: tare() makes that 0 g.
#include <HX711.h>

HX711 scale;

void setup() {
  Serial.begin(115200);
  scale.begin(17, 16);     // DT, SCK
  scale.set_scale(429.5);  // what one gram is; on a real one you find it with a known weight
  scale.tare();
  Serial.println("Ready");
}

void loop() {
  float grams = scale.get_units(2);  // the average of two values
  if (abs(grams) < 0.5) grams = 0;
  Serial.printf("%.0f g\n", grams);
}
)");
  const ItemId chip = d.addAnalog("hx711", {30, 1}), cell = d.addAnalog("loadcell", {47, -1});
  path(d, board, kSupplyPin, chip, 0, {{20, 14}, {20, -2}});
  path(d, board, kGroundPin, chip, 1, {{17, 12}, {17, 0}});
  path(d, board, kPin17, chip, 2, {});
  path(d, board, kPin16, chip, 3, {});
  for (std::uint32_t i = 0; i < 4; ++i) path(d, chip, 4 + i, cell, i, {});
  return d.doc;
}

Document laserDistance() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A guard: the LED of the board goes on when something is closer than 30 cm.
#include <Wire.h>
#include <Adafruit_VL53L0X.h>

const int led = 2;
Adafruit_VL53L0X laser;

void setup() {
  Serial.begin(115200);
  pinMode(led, OUTPUT);
  if (!laser.begin()) Serial.println("No VL53L0X at 0x29. Check its wires!");
}

void loop() {
  VL53L0X_RangingMeasurementData_t measured;
  laser.rangingTest(&measured);

  bool isThere = measured.RangeStatus != 4;  // 4: too far away
  if (isThere) Serial.printf("%d mm\n", measured.RangeMilliMeter);
  else Serial.println("nothing within 1.2 m");
  digitalWrite(led, isThere && measured.RangeMilliMeter < 300);
  delay(100);
}
)");
  addOnBus(d, board, "vl53l0x", -9);
  return d.doc;
}

Document compassOnOled() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A compass: the needle on the display always points to the north.
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_HMC5883_U.h>

Adafruit_SSD1306 display(128, 64, &Wire, -1);
Adafruit_HMC5883_Unified compass(1);
const char *names[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};

void setup() {
  Serial.begin(115200);
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.setTextColor(SSD1306_WHITE);
  if (!compass.begin()) Serial.println("No HMC5883L. Check its wires!");
}

void loop() {
  sensors_event_t event;
  compass.getEvent(&event);
  float angle = atan2(event.magnetic.y, event.magnetic.x);  // radians
  if (angle < 0) angle += 2 * PI;
  int degrees = round(angle * 180 / PI);
  const char *name = names[(degrees + 22) / 45 % 8];
  Serial.printf("%d degrees, %s\n", degrees, name);

  display.clearDisplay();
  display.drawCircle(32, 32, 30, SSD1306_WHITE);
  int x = 32 - 26 * sin(angle), y = 32 - 26 * cos(angle);
  display.drawLine(32, 32, x, y, SSD1306_WHITE);
  display.fillCircle(x, y, 3, SSD1306_WHITE);
  display.setTextSize(3);
  display.setCursor(76, 8);
  display.print(name);
  display.setTextSize(1);
  display.setCursor(76, 44);
  display.print(degrees);
  display.print((char)247);  // the degree sign
  display.display();
  delay(100);
}
)");
  addOnBus(d, board, "ssd1306", -9);
  addOnBus(d, board, "hmc5883l", 7);
  return d.doc;
}

Document knobWithSteps() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// The knob sets how bright the LED is. Pressing it switches the LED off.
#include <ESP32Encoder.h>

const int button = 17, led = 2;
ESP32Encoder knob;
int brightness = 50;  // percent

void setup() {
  Serial.begin(115200);
  pinMode(button, INPUT_PULLUP);  // the module has no resistor for the button
  pinMode(led, OUTPUT);
  knob.attachHalfQuad(5, 18);     // DT, CLK
}

void loop() {
  int steps = knob.getCount() / 2;  // this library counts twice for each step
  if (steps != 0) {
    knob.clearCount();
    brightness = constrain(brightness + 5 * steps, 0, 100);
    Serial.printf("%d %%\n", brightness);
  }
  bool pressed = digitalRead(button) == LOW;
  analogWrite(led, pressed ? 0 : brightness * 255 / 100);
  delay(20);
}
)");
  const ItemId knob = d.addAnalog("encoder", {30, 2});
  path(d, board, kPin18, knob, 0, {});
  path(d, board, kPin5, knob, 1, {});
  path(d, board, kPin17, knob, 2, {});
  path(d, board, kSupplyPin, knob, 3, {{20, 14}, {20, 4}});
  path(d, board, kGroundPin, knob, 4, {{17, 12}, {17, 6}});
  return d.doc;
}

Document windAndRain() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Both sensors close a contact. Interrupts count how often, whatever loop() does.
const int windPin = 18, rainPin = 5;
volatile int turns = 0, tips = 0;

void IRAM_ATTR windTurned() { turns++; }
void IRAM_ATTR rainTipped() { tips++; }

void setup() {
  Serial.begin(115200);
  pinMode(windPin, INPUT_PULLUP);
  pinMode(rainPin, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(windPin), windTurned, FALLING);
  attachInterrupt(digitalPinToInterrupt(rainPin), rainTipped, FALLING);
}

void loop() {
  turns = 0;
  delay(2000);
  float wind = turns / 2.0 * 2.4;  // one turn in a second is 2.4 km/h
  float rain = tips * 0.2794;      // mm, the bucket tips when so much has fallen
  Serial.printf("wind %.0f km/h, rain %.1f mm since the start\n", wind, rain);
}
)");
  const ItemId wind = d.addAnalog("anemometer", {28, -2}), rain = d.addAnalog("raingauge", {28, 10}), ground = d.addAnalog("ground", {36, 22});
  path(d, board, kPin18, wind, 0, {});
  path(d, board, kPin5, rain, 0, {{16, 0}, {16, 10}});
  path(d, wind, 1, ground, 0, {{36, -2}});
  path(d, rain, 1, ground, 0, {{36, 10}});
  path(d, board, kGroundPin, ground, 0, {{11, 12}, {11, 20}});
  return d.doc;
}

// --- Clocks, storage and the later displays ---

// Right of the board each signal has a column of its own, and all modules have
// their pins right of these. Rows of pins with odd numbers never meet those of the board.
constexpr int kGndLane = 10, kPlusLane = 12, kSclLane = 14, kSdaLane = 16, kMosiLane = 18, kMisoLane = 20, kSckLane = 22, kCsLane = 24, kDcLane = 26, kRstLane = 28, kMoreLane = 30, kFiveLane = 32, kModules = 33;

ItemId addModule(Drawing &d, const char *type, int y, std::vector<double> values = {}) { return d.addAnalog(type, {kModules - findSymbol(type)->pins({})[0].position.x, y}, 0, std::move(values)); }
void lane(Drawing &d, ItemId board, std::uint32_t pin, ItemId part, std::uint32_t partPin, int x) {
  const int from = edit::routeEnd(d.doc, WireEnd::ofPin(board, pin)).point.y, to = edit::routeEnd(d.doc, WireEnd::ofPin(part, partPin)).point.y;
  path(d, board, pin, part, partPin, {{x, from}, {x, to}});
}
// The 5 V are at the other side of the board and go around below it.
void fiveVolts(Drawing &d, ItemId board, ItemId part, std::uint32_t partPin) {
  path(d, board, kFiveVoltPin, part, partPin, {{-11, 14}, {-11, 18}, {kFiveLane, 18}, {kFiveLane, edit::routeEnd(d.doc, WireEnd::ofPin(part, partPin)).point.y}});
}
void plusAndGround(Drawing &d, ItemId board, ItemId part, bool isFive, std::uint32_t plus = 0, std::uint32_t ground = 1) {
  if (isFive) fiveVolts(d, board, part, plus);
  else lane(d, board, kSupplyPin, part, plus, kPlusLane);
  lane(d, board, kGroundPin, part, ground, kGndLane);
}
ItemId addWithI2c(Drawing &d, ItemId board, const char *type, int y, bool isFive = false) {
  const ItemId id = addModule(d, type, y);
  plusAndGround(d, board, id, isFive);
  lane(d, board, kPin22, id, 2, kSclLane);
  lane(d, board, kPin21, id, 3, kSdaLane);
  return id;
}
// VCC, GND, CS, RST, DC, SDA, SCK and LED
ItemId addTft(Drawing &d, ItemId board, const char *type, int y) {
  const ItemId id = addModule(d, type, y);
  plusAndGround(d, board, id, false);
  lane(d, board, kPin5, id, 2, kCsLane);
  lane(d, board, kPin17, id, 3, kRstLane);
  lane(d, board, kPin16, id, 4, kDcLane);
  lane(d, board, kPin23, id, 5, kMosiLane);
  lane(d, board, kPin18, id, 6, kSckLane);
  lane(d, board, kSupplyPin, id, 7, kPlusLane);
  return id;
}
// VCC, GND, DIN, CS and CLK
ItemId addShifted(Drawing &d, ItemId board, const char *type, int y) {
  const ItemId id = addModule(d, type, y);
  plusAndGround(d, board, id, true);
  lane(d, board, kPin23, id, 2, kMosiLane);
  lane(d, board, kPin5, id, 3, kCsLane);
  lane(d, board, kPin18, id, 4, kSckLane);
  return id;
}
// From GPIO 4 to ground.
ItemId addButton(Drawing &d, ItemId board, int y, const char *label) {
  const ItemId id = d.addAnalog("pushcontact", {kModules + 3, y}, 0, {}, label);
  lane(d, board, kPin4, id, 0, kMoreLane);
  d.toGround(id, 1, {kModules + 10, y + 3});
  return id;
}

Document weatherOnCard() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Shows the weather and writes it to an SD card, together with the time.
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <RTClib.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include <Adafruit_BME280.h>

const int cardSelect = 5;
const char *fileName = "/weather.csv";
const unsigned long pause = 5000;  // between two lines, in milliseconds

RTC_DS3231 rtc;
Adafruit_BME280 air;
Adafruit_SH1106G display(128, 64, &Wire, -1);

bool cardReady = false;
int lines = 0;  // of measurements on the card
unsigned long last = 0;

// The lines that are there from the last time, without the first one.
int countLines() {
  File file = SD.open(fileName);
  int count = 0;
  while (file.available()) {
    if (file.read() == '\n') count++;
  }
  file.close();
  return count - 1;
}

void setup() {
  Serial.begin(115200);
  display.begin(0x3C, true);
  display.setTextColor(SH110X_WHITE);
  if (!rtc.begin()) Serial.println("No clock found");
  if (!air.begin(0x76)) Serial.println("No BME280 found");

  cardReady = SD.begin(cardSelect);
  if (!cardReady) {
    Serial.println("No SD card found");
  } else if (SD.exists(fileName)) {
    lines = countLines();
    Serial.printf("%d lines are on the card already\n", lines);
  } else {
    File file = SD.open(fileName, FILE_WRITE);  // begins a new file
    file.println("time;celsius;humidity;hPa");
    file.close();
    Serial.println("A new file begins");
  }
  writeLine();
}

void writeLine() {
  if (!cardReady) return;
  String line = rtc.now().timestamp() + ";" + String(air.readTemperature(), 1) + ";" + String(air.readHumidity(), 0) + ";" + String(air.readPressure() / 100, 0);
  File file = SD.open(fileName, FILE_APPEND);  // writes behind what is there
  if (file.println(line) > 0) lines++;
  file.close();
  Serial.println(line);
}

void show() {
  DateTime now = rtc.now();
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.printf("%04d-%02d-%02d  %02d:%02d:%02d", now.year(), now.month(), now.day(), now.hour(), now.minute(), now.second());
  display.setTextSize(2);
  display.setCursor(0, 18);
  display.printf("%.1f %cC", air.readTemperature(), 247);
  display.setTextSize(1);
  display.setCursor(0, 40);
  display.printf("%.0f %%  %.0f hPa", air.readHumidity(), air.readPressure() / 100);
  display.setCursor(0, 56);
  if (cardReady) display.printf("%d lines on the card", lines);
  else display.print("No SD card");
  display.display();
}

void loop() {
  if (millis() - last >= pause) {
    last += pause;
    writeLine();
  }
  show();
  delay(200);
}
)");
  addWithI2c(d, board, "sh1106", -18);
  addWithI2c(d, board, "bme280", -4);
  addWithI2c(d, board, "ds3231", 9);
  const ItemId card = addModule(d, "sdcard", 24);
  plusAndGround(d, board, card, false);
  lane(d, board, kPin18, card, 2, kSckLane);
  lane(d, board, kPin19, card, 3, kMisoLane);
  lane(d, board, kPin23, card, 4, kMosiLane);
  lane(d, board, kPin5, card, 5, kCsLane);
  return d.doc;
}

Document clockWithDigits() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A clock. The DS1307 counts the time, the four digits show it.
#include <Wire.h>
#include <RTClib.h>
#include <TM1637Display.h>

const int button = 4;
RTC_DS1307 rtc;
TM1637Display digits(18, 19);  // CLK, DIO. It gets 3.3 V, because it holds both wires at its supply.

void setup() {
  Serial.begin(115200);
  pinMode(button, INPUT_PULLUP);
  digits.setBrightness(5);
  if (!rtc.begin()) Serial.println("No DS1307 found. It needs 5 V.");
  // To set the clock:  rtc.adjust(DateTime(2027, 5, 31, 8, 30, 0));
}

void loop() {
  DateTime now = rtc.now();
  int number = now.hour() * 100 + now.minute();
  if (digitalRead(button) == LOW) number = now.minute() * 100 + now.second();
  // The colon is on in every second half of a second.
  uint8_t colon = millis() / 500 % 2 ? 0b01000000 : 0;
  digits.showNumberDecEx(number, colon, true);
  delay(100);
}
)");
  addWithI2c(d, board, "ds1307", -9, true);
  const ItemId digits = addModule(d, "tm1637", 6);
  plusAndGround(d, board, digits, false, 2, 3);
  lane(d, board, kPin18, digits, 0, kSckLane);
  lane(d, board, kPin19, digits, 1, kMisoLane);
  addButton(d, board, 21, "Seconds");
  return d.doc;
}

Document counterThatRemembers() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Counts visitors. The number is kept in the AT24C32, also without power.
#include <Wire.h>
#include <LedControl.h>

const int memory = 0x57;  // address of the AT24C32
const int button = 4;
LedControl digits(23, 18, 5);  // DIN, CLK, CS

long visitors = 0;
int before = HIGH;

// A long has four bytes, and each byte has its own place in the memory.
void save(long value) {
  Wire.beginTransmission(memory);
  Wire.write(0);  // the place has two bytes
  Wire.write(0);
  for (int i = 0; i < 4; i++) Wire.write(value >> (8 * i) & 0xFF);
  Wire.endTransmission();
  delay(10);  // the chip needs up to 10 ms to write
}

long load() {
  Wire.beginTransmission(memory);
  Wire.write(0);
  Wire.write(0);
  Wire.endTransmission();
  Wire.requestFrom(memory, 4);
  long value = 0;
  for (int i = 0; i < 4; i++) value |= (long)Wire.read() << (8 * i);
  return value;
}

void show(long value) {
  for (int place = 0; place < 8; place++) {
    if (value > 0 || place == 0) digits.setDigit(0, place, value % 10, false);
    else digits.setChar(0, place, ' ', false);
    value /= 10;
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  pinMode(button, INPUT_PULLUP);
  digits.shutdown(0, false);  // it sleeps after power on
  digits.setIntensity(0, 8);
  visitors = load();
  if (visitors < 0) visitors = 0;  // a new chip is full of 0xFF
  Serial.printf("We begin with %ld\n", visitors);
  show(visitors);
}

void loop() {
  int now = digitalRead(button);
  if (before == HIGH && now == LOW) {
    visitors++;
    save(visitors);
    show(visitors);
  }
  before = now;
  delay(20);
}
)");
  addWithI2c(d, board, "at24c32", -8);
  addShifted(d, board, "max7219digits", 5);
  addButton(d, board, 21, "Visitor");
  return d.doc;
}

Document recorder() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Records the voltage of the knob in a flash memory and draws it.
// The display and the memory share the wires of SPI. Each has its own CS.
#include <SPI.h>
#include <SPIMemory.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>

const int knob = 34, button = 15;
const int displaySelect = 5, flashSelect = 4;
const int count = 240;  // one value for each column

Adafruit_ILI9341 tft(displaySelect, 16, 17);  // CS, DC, RST
SPIFlash flash(flashSelect);
uint8_t values[count];

int rowOf(int value) { return 310 - value * 270 / 255; }

void drawTitle(const char *text) {
  tft.fillScreen(ILI9341_BLACK);
  tft.setCursor(5, 5);
  tft.print(text);
  tft.drawFastHLine(0, 311, 240, ILI9341_DARKGREY);
}

void drawPart(int i) {
  if (i > 0) tft.drawLine(i - 1, rowOf(values[i - 1]), i, rowOf(values[i]), ILI9341_GREEN);
}

void setup() {
  Serial.begin(115200);
  pinMode(button, INPUT_PULLUP);
  // Both must be HIGH before the first message, or both chips listen to it.
  pinMode(displaySelect, OUTPUT);
  digitalWrite(displaySelect, HIGH);
  pinMode(flashSelect, OUTPUT);
  digitalWrite(flashSelect, HIGH);
  tft.begin();
  tft.setTextSize(2);
  tft.setTextColor(ILI9341_WHITE);
  if (!flash.begin()) Serial.println("No flash memory found");

  flash.readByteArray(0, values, count);
  if (values[0] == 255) {  // that is how empty flash looks
    drawTitle("Nothing recorded yet");
  } else {
    drawTitle("Recorded before");
    for (int i = 0; i < count; i++) drawPart(i);
  }
}

void loop() {
  if (digitalRead(button) == LOW) {
    drawTitle("Recording...");
    for (int i = 0; i < count; i++) {
      values[i] = min(analogRead(knob) / 16, 254);
      drawPart(i);
      delay(10);
    }
    flash.eraseSector(0);  // flash must be empty before it is written
    flash.writeByteArray(0, values, count);
    tft.fillRect(0, 0, 240, 25, ILI9341_BLACK);
    tft.setCursor(5, 5);
    tft.print("Saved");
    Serial.println("Saved");
  }
  delay(20);
}
)");
  addTft(d, board, "ili9341", -10);
  const ItemId flash = addModule(d, "w25q80", 14);
  plusAndGround(d, board, flash, false);
  lane(d, board, kPin4, flash, 2, kMoreLane);
  lane(d, board, kPin19, flash, 3, kMisoLane);
  lane(d, board, kPin23, flash, 4, kMosiLane);
  lane(d, board, kPin18, flash, 5, kSckLane);
  addKnob(d, board);
  const ItemId button = d.addAnalog("pushcontact", {kModules + 3, 25}, 0, {}, "Record");
  lane(d, board, kPin15, button, 0, kModules - 2);
  d.toGround(button, 1, {kModules + 10, 28});
  return d.doc;
}

Document calculator() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A calculator. A is +, B is -, C is x, D is :, # is = and * clears.
#include <Keypad.h>
#include <LiquidCrystal.h>

char keys[4][4] = {{'1', '2', '3', '+'}, {'4', '5', '6', '-'}, {'7', '8', '9', 'x'}, {'*', '0', '=', ':'}};
byte rowPins[4] = {13, 12, 14, 27};
byte columnPins[4] = {26, 25, 33, 32};
Keypad pad = Keypad(makeKeymap(keys), rowPins, columnPins, 4, 4);

LiquidCrystal lcd(23, 22, 21, 19, 18, 5);  // RS, E, D4, D5, D6, D7

String text = "";    // the number that is typed now
double first = 0;
char sign = ' ';     // what to do with both numbers

void setup() {
  lcd.begin(16, 2);
  lcd.print("Calculator");
}

double result(double a, double b) {
  switch (sign) {
    case '+': return a + b;
    case '-': return a - b;
    case 'x': return a * b;
    case ':': return a / b;
  }
  return b;
}

void showLine(int row, String line) {
  lcd.setCursor(0, row);
  lcd.print(line);
  for (int i = line.length(); i < 16; i++) lcd.print(' ');
}

void loop() {
  char key = pad.getKey();
  if (!key) return;

  if (key == '*') {
    text = "";
    first = 0;
    sign = ' ';
    showLine(0, "");
    showLine(1, "0");
  } else if (isDigit(key)) {
    if (text.length() < 9) text += key;
    showLine(1, text);
  } else {
    if (key != '=' && text == "") {  // only another sign
      sign = key;
    } else {
      double second = text.toDouble();
      if (sign == ':' && second == 0) {
        showLine(1, "Not by zero!");
        text = "";
        return;
      }
      first = result(first, second);
      sign = key == '=' ? ' ' : key;
      text = "";
    }
    String shown = first == (long)first ? String((long)first) : String(first, 4);
    showLine(0, sign == ' ' ? String("= ") + shown : shown + " " + sign);
    showLine(1, sign == ' ' ? shown : String(""));
    if (sign == ' ') first = 0;
  }
}
)");
  // Each wire has one corner, and none of them cross.
  const ItemId pad = d.addAnalog("keypad", {-34, -16});
  for (std::uint32_t i = 0; i < 8; ++i) path(d, pad, i, board, 12 - i, {{-41 + 2 * static_cast<int>(i), 10 - 2 * static_cast<int>(i)}});
  const ItemId lcd = d.addAnalog("lcd1602p", {26, -34});
  const std::pair<std::uint32_t, std::uint32_t> wires[] = {{kPin23, 3}, {kPin22, 5}, {kPin21, 10}, {kPin19, 11}, {kPin18, 12}, {kPin5, 13}};
  for (const auto &[from, to] : wires) {
    const int x = edit::routeEnd(d.doc, WireEnd::ofPin(lcd, to)).point.x, y = edit::routeEnd(d.doc, WireEnd::ofPin(board, from)).point.y;
    path(d, board, from, lcd, to, {{x, y}});
  }
  for (const auto &[pin, x] : {std::pair{0u, 11}, {4u, 19}, {15u, 41}}) path(d, lcd, pin, d.addAnalog("ground", {x, -24}), 0, {});
  path(d, board, kFiveVoltPin, lcd, 1, {{-11, 14}, {-11, -17}, {13, -17}});
  path(d, board, kFiveVoltPin, lcd, 14, {{-11, 14}, {-11, -17}, {39, -17}});
  const ItemId contrast = d.addAnalog("potentiometer", {4, -22}, 3, {10'000}, "Contrast");
  path(d, contrast, 2, lcd, 2, {{15, -22}});
  path(d, board, kFiveVoltPin, contrast, 0, {{-11, 14}, {-11, -17}, {4, -17}});
  path(d, contrast, 1, d.addAnalog("ground", {-1, -29}), 0, {{4, -31}, {-1, -31}});
  edit::setData(d.doc, contrast, {90});
  return d.doc;
}

Document weatherInColours() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// The temperature as a bar whose colour goes from blue to red.
#include <Wire.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Adafruit_BME280.h>

Adafruit_ST7735 tft(5, 16, 17);  // CS, DC, RST
Adafruit_BME280 air;
int before = -1;

void setup() {
  Serial.begin(115200);
  if (!air.begin(0x76)) Serial.println("No BME280 found");
  tft.initR(INITR_BLACKTAB);
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_CYAN);
  tft.setCursor(8, 6);
  tft.print("Temperature");
  tft.drawRoundRect(48, 48, 32, 104, 6, ST77XX_WHITE);
}

void loop() {
  float celsius = air.readTemperature();
  int height = constrain(map((int)(celsius * 10), -100, 500, 0, 98), 0, 98);  // -10 to 50 degrees
  if (height != before) {
    before = height;
    int warm = height * 255 / 98;
    uint16_t colour = tft.color565(warm, 40, 255 - warm);
    tft.fillRect(51, 51, 26, 98 - height, ST77XX_BLACK);
    tft.fillRect(51, 149 - height, 26, height, colour);

    // The second colour paints over the old number.
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    tft.setTextSize(2);
    tft.setCursor(20, 22);
    tft.printf("%5.1f %c", celsius, 'C');
  }
  delay(200);
}
)");
  addTft(d, board, "st7735", -8);
  addWithI2c(d, board, "bme280", 12);
  return d.doc;
}

Document clockWithHands() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A clock with hands. Only what moves is drawn again, so nothing flickers.
#include <Wire.h>
#include <SPI.h>
#include <RTClib.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

Adafruit_ST7789 tft(5, 16, 17);  // CS, DC, RST
RTC_DS3231 rtc;
int before = -1;

// The end of a hand. 60 parts are once around, and 0 is at the top.
void hand(float part, int length, uint16_t colour) {
  float angle = part * TWO_PI / 60;
  tft.drawLine(120, 120, 120 + sin(angle) * length, 120 - cos(angle) * length, colour);
}

void setup() {
  Serial.begin(115200);
  if (!rtc.begin()) Serial.println("No clock found");
  tft.init(240, 240);
  tft.fillScreen(ST77XX_BLACK);
  tft.drawCircle(120, 120, 118, ST77XX_WHITE);
  for (int i = 0; i < 12; i++) {
    float angle = i * TWO_PI / 12;
    tft.fillCircle(120 + sin(angle) * 106, 120 - cos(angle) * 106, i % 3 ? 2 : 5, ST77XX_YELLOW);
  }
}

void draw(int now, bool visible) {  // seconds since midnight
  hand(now % 60, 95, visible ? ST77XX_RED : ST77XX_BLACK);
  hand(now % 3600 / 60.0, 85, visible ? ST77XX_WHITE : ST77XX_BLACK);
  hand(now % 43200 / 720.0, 55, visible ? ST77XX_CYAN : ST77XX_BLACK);
}

void loop() {
  DateTime time = rtc.now();
  int now = time.hour() * 3600 + time.minute() * 60 + time.second();
  if (now != before) {
    if (before >= 0) draw(before, false);
    draw(now, true);
    before = now;
  }
  delay(50);
}
)");
  addTft(d, board, "st7789", -8);
  d.doc.components.at(addWithI2c(d, board, "ds3231", 13)).values = {2027, 1, 1, 10, 9};
  return d.doc;
}

Document movingText() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Text that moves over four matrices with 8 x 8 LEDs each.
#include <SPI.h>
#include <MD_Parola.h>
#include <MD_MAX72xx.h>

const int knob = 34;
MD_Parola text(MD_MAX72XX::FC16_HW, 5, 4);  // kind of module, CS, how many

void setup() {
  text.begin();
  text.setIntensity(5);  // 0 to 15
  text.displayClear();
  text.displayScroll("Hello from the ESP32!", PA_LEFT, PA_SCROLL_LEFT, 40);
}

void loop() {
  text.setSpeed(map(analogRead(knob), 0, 4095, 100, 10));  // milliseconds for each step
  if (text.displayAnimate()) text.displayReset();  // once more from the right
}
)");
  addShifted(d, board, "max7219x4", -9);
  addKnob(d, board);
  return d.doc;
}

Document dice() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// An electronic die on a matrix of 8 x 8 LEDs.
#include <LedControl.h>

const int button = 4;
LedControl matrix(23, 18, 5);  // DIN, CLK, CS

// Each row of dots is a byte. The points of a die have 2 x 2 dots.
const byte faces[6][8] = {
  {0b00000000, 0b00000000, 0b00000000, 0b00011000, 0b00011000, 0b00000000, 0b00000000, 0b00000000},
  {0b11000000, 0b11000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000011, 0b00000011},
  {0b11000000, 0b11000000, 0b00000000, 0b00011000, 0b00011000, 0b00000000, 0b00000011, 0b00000011},
  {0b11000011, 0b11000011, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b11000011, 0b11000011},
  {0b11000011, 0b11000011, 0b00000000, 0b00011000, 0b00011000, 0b00000000, 0b11000011, 0b11000011},
  {0b11000011, 0b11000011, 0b00000000, 0b11000011, 0b11000011, 0b00000000, 0b11000011, 0b11000011},
};

int number = 1;

void show(int n) {
  for (int row = 0; row < 8; row++) matrix.setRow(0, row, faces[n - 1][row]);
}

void setup() {
  Serial.begin(115200);
  pinMode(button, INPUT_PULLUP);
  matrix.shutdown(0, false);  // it sleeps after power on
  matrix.setIntensity(0, 6);
  show(number);
}

void loop() {
  if (digitalRead(button) == LOW) {
    while (digitalRead(button) == LOW) {  // rolls as long as it is held
      number = random(1, 7);
      show(number);
      delay(60);
    }
    Serial.printf("You have a %d\n", number);
  }
  delay(20);
}
)");
  addShifted(d, board, "max7219", -5);
  addButton(d, board, 21, "Roll");
  return d.doc;
}

Document rainbow() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A rainbow runs over a strip and a ring. The knob sets how bright it is.
#include <FastLED.h>

const int knob = 34;
const int count = 24;  // 8 of the strip, then 16 of the ring
CRGB leds[count];
uint8_t hue = 0;

void setup() {
  FastLED.addLeds<WS2812B, 4, GRB>(leds, count);
}

void loop() {
  fill_rainbow(leds, count, hue, 256 / count);
  FastLED.setBrightness(map(analogRead(knob), 0, 4095, 5, 120));
  FastLED.show();  // only now the LEDs change
  hue += 3;
  delay(20);
}
)");
  const ItemId strip = addModule(d, "ws2812strip", -9), ring = addModule(d, "ws2812ring", 13);
  for (const ItemId part : {strip, ring}) plusAndGround(d, board, part, true);
  lane(d, board, kPin4, strip, 2, kMoreLane - 2);
  path(d, strip, 3, ring, 2, {{62, -9}, {62, 1}, {kMoreLane, 1}, {kMoreLane, 13}});
  addKnob(d, board);
  return d.doc;
}

Document settingsThatStay() {
  return buttonAndLight(R"(// The board remembers how fast it blinks, also after a reset.
#include <Preferences.h>

const int led = 2;
const int button = 15;
const int pauses[] = {1000, 500, 200, 50};

Preferences settings;
int choice = 0;
int before = HIGH;
unsigned long last = 0;

void setup() {
  Serial.begin(115200);
  pinMode(led, OUTPUT);
  pinMode(button, INPUT_PULLUP);

  settings.begin("blink");  // a name for all values of this program
  int starts = settings.getInt("starts", 0) + 1;  // 0 if it is not there yet
  settings.putInt("starts", starts);
  choice = settings.getInt("choice", 0);
  Serial.printf("Start number %d, pause %d ms\n", starts, pauses[choice]);
}

void loop() {
  int now = digitalRead(button);
  if (before == HIGH && now == LOW) {
    choice = (choice + 1) % 4;
    settings.putInt("choice", choice);  // only when it changes: flash wears out
    Serial.printf("Pause %d ms\n", pauses[choice]);
  }
  before = now;
  if (millis() - last >= pauses[choice]) {
    last = millis();
    digitalWrite(led, !digitalRead(led));
  }
  delay(20);
}
)");
}

// --- Electronics courses ---

Document clipper() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {0, 12}, 0, {5, 1000, 0}), in = d.addAnalog("voltmeter", {10, 12}, 1, {}, "In");
  const ItemId r = d.addAnalog("resistor", {19, 4}, 0, {1000}, "R"), diode = d.addAnalog("diode", {28, 12}, 1);
  const ItemId out = d.addAnalog("voltmeter", {40, 12}, 1, {}, "Out");
  d.wire(source, 0, in, 0);
  d.wire(in, 0, r, 0);
  d.wire(r, 1, diode, 0);
  d.wire(r, 1, out, 0);
  d.toGround(source, 1, {0, 21});
  d.toGround(in, 1, {10, 21});
  d.toGround(diode, 1, {28, 21});
  d.toGround(out, 1, {40, 21});
  return d.doc;
}
Document twoLevels() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {0, 14}, 0, {8, 1000, 0}), in = d.addAnalog("voltmeter", {10, 14}, 1, {}, "In");
  const ItemId r = d.addAnalog("resistor", {19, 4}, 0, {1000}, "R");
  const ItemId upper = d.addAnalog("diode", {28, 11}, 1), high = d.addAnalog("vsource", {28, 20}, 0, {3}, "V1");
  const ItemId lower = d.addAnalog("diode", {38, 11}, 3), low = d.addAnalog("vsource", {38, 20}, 2, {2}, "V2");
  const ItemId out = d.addAnalog("voltmeter", {50, 14}, 1, {}, "Out");
  d.wire(source, 0, in, 0);
  d.wire(in, 0, r, 0);
  d.wire(r, 1, upper, 0);
  d.wire(upper, 0, lower, 1);
  d.wire(lower, 1, out, 0);
  d.wire(upper, 1, high, 0);
  d.wire(lower, 0, low, 1); // turned around: its + is below
  d.toGround(source, 1, {0, 29});
  d.toGround(in, 1, {10, 29});
  d.toGround(high, 1, {28, 29});
  d.toGround(low, 0, {38, 29});
  d.toGround(out, 1, {50, 29});
  return d.doc;
}
Document clamper() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {0, 12}, 0, {5, 1000, 0}), in = d.addAnalog("voltmeter", {10, 12}, 1, {}, "In");
  const ItemId c = d.addAnalog("capacitor", {19, 4}, 0, {1e-5}, "C"), diode = d.addAnalog("diode", {28, 12}, 3);
  const ItemId load = d.addAnalog("resistor", {36, 12}, 1, {100'000}, "Load"), out = d.addAnalog("voltmeter", {52, 12}, 1, {}, "Out");
  d.wire(source, 0, in, 0);
  d.wire(in, 0, c, 0);
  d.wire(c, 1, diode, 1);
  d.wire(c, 1, load, 0);
  d.wire(load, 0, out, 0);
  d.toGround(source, 1, {0, 21});
  d.toGround(in, 1, {10, 21});
  d.toGround(diode, 0, {28, 21});
  d.toGround(load, 1, {36, 21});
  d.toGround(out, 1, {52, 21});
  return d.doc;
}
Document doubler() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {0, 12}, 0, {5, 1000, 0}), in = d.addAnalog("voltmeter", {10, 12}, 1, {}, "In");
  const ItemId c1 = d.addAnalog("capacitor", {19, 4}, 0, {1e-5}, "C1"), down = d.addAnalog("diode", {28, 12}, 3);
  const ItemId along = d.addAnalog("diode", {37, 4}), c2 = d.addAnalog("capacitor", {46, 12}, 1, {1e-5}, "C2");
  const ItemId load = d.addAnalog("resistor", {56, 12}, 1, {100'000}, "Load"), out = d.addAnalog("voltmeter", {68, 12}, 1, {}, "Out");
  d.wire(source, 0, in, 0);
  d.wire(in, 0, c1, 0);
  d.wire(c1, 1, down, 1);
  d.wire(c1, 1, along, 0);
  d.wire(along, 1, c2, 0);
  d.wire(c2, 0, load, 0);
  d.wire(load, 0, out, 0);
  d.toGround(source, 1, {0, 21});
  d.toGround(in, 1, {10, 21});
  d.toGround(down, 0, {28, 21});
  d.toGround(c2, 1, {46, 21});
  d.toGround(load, 1, {56, 21});
  d.toGround(out, 1, {68, 21});
  return d.doc;
}
Document follower() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {-6, 16}, 0, {1, 1000, 6}), in = d.addAnalog("voltmeter", {11, 16}, 1, {}, "In");
  const ItemId supply = d.addAnalog("vsource", {44, 6}, 0, {12}), t = d.addAnalog("npn", {24, 9});
  const ItemId re = d.addAnalog("resistor", {25, 18}, 1, {1000}, "RE"), out = d.addAnalog("voltmeter", {36, 18}, 1, {}, "Out");
  d.wire(source, 0, in, 0);
  d.wire(in, 0, t, 0);
  d.wire(t, 1, supply, 0);
  d.wire(t, 2, re, 0);
  d.wire(t, 2, out, 0);
  d.toGround(source, 1, {-6, 25});
  d.toGround(in, 1, {11, 25});
  d.toGround(re, 1, {25, 25});
  d.toGround(out, 1, {36, 25});
  d.toGround(supply, 1, {44, 13});
  return d.doc;
}
Document currentMirror() {
  Drawing d;
  const ItemId supply = d.addAnalog("vsource", {0, 9}, 0, {12});
  const ItemId set = d.addAnalog("resistor", {12, 4}, 1, {11'000}, "R"), reference = d.addAnalog("ammeter", {12, 12}, 1, {}, "Reference");
  const ItemId load = d.addAnalog("resistor", {30, 4}, 1, {4700}, "Load"), copy = d.addAnalog("ammeter", {30, 12}, 1, {}, "Copy");
  const ItemId left = d.addAnalog("npn", {11, 22}), right = d.addAnalog("npn", {29, 22});
  d.wire(supply, 0, set, 0);
  d.wire(supply, 0, load, 0);
  d.wire(set, 1, reference, 0);
  d.wire(reference, 1, left, 1);
  d.wire(reference, 1, left, 0);
  d.wire(left, 0, right, 0);
  d.wire(load, 1, copy, 0);
  d.wire(copy, 1, right, 1);
  d.toGround(supply, 1, {0, 30});
  d.toGround(left, 2, {10, 30});
  d.toGround(right, 2, {30, 30});
  return d.doc;
}
// An op-amp with its supply of +12 V and -12 V, which every op-amp needs.
ItemId addOpamp(Drawing &d, Point at) {
  const ItemId amp = d.addAnalog("opamp", at);
  const ItemId plus = d.addAnalog("vsource", {at.x + 24, at.y - 8}, 0, {12}, "V+"), minus = d.addAnalog("vsource", {at.x + 24, at.y + 12}, 2, {12}, "V-"); // turned: + is below
  d.wire(amp, 3, plus, 0);
  d.toGround(plus, 1, {at.x + 24, at.y - 1});
  d.wire(amp, 4, minus, 1);
  d.toGround(minus, 0, {at.x + 24, at.y + 19});
  return amp;
}
Document inverting() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {-34, 8}, 0, {0.5, 1000, 0}), in = d.addAnalog("voltmeter", {-20, 8}, 1, {}, "In");
  const ItemId rin = d.addAnalog("resistor", {-12, -1}, 0, {1000}, "Rin"), rf = d.addAnalog("resistor", {7, -9}, 0, {10'000}, "Rf");
  const ItemId amp = addOpamp(d, {0, 0}), out = d.addAnalog("voltmeter", {14, 8}, 1, {}, "Out");
  d.wire(source, 0, in, 0);
  d.wire(in, 0, rin, 0);
  d.wire(rin, 1, amp, 1);
  d.wire(rin, 1, rf, 0);
  d.wire(rf, 1, amp, 2);
  d.wire(amp, 2, out, 0);
  d.toGround(amp, 0, {-6, 8});
  d.toGround(source, 1, {-34, 17});
  d.toGround(in, 1, {-20, 17});
  d.toGround(out, 1, {14, 17});
  return d.doc;
}
Document nonInverting() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {-30, 10}, 0, {0.5, 1000, 0}), in = d.addAnalog("voltmeter", {-16, 10}, 1, {}, "In");
  const ItemId amp = addOpamp(d, {0, 0}), rf = d.addAnalog("resistor", {7, -9}, 0, {10'000}, "Rf");
  const ItemId r = d.addAnalog("resistor", {-10, -9}, 0, {1000}, "R"), out = d.addAnalog("voltmeter", {14, 8}, 1, {}, "Out");
  d.wire(source, 0, in, 0);
  d.wire(in, 0, amp, 0);
  d.wire(r, 1, amp, 1);
  d.wire(r, 1, rf, 0);
  d.wire(rf, 1, amp, 2);
  d.wire(amp, 2, out, 0);
  d.toGround(r, 0, {-17, -3});
  d.toGround(source, 1, {-30, 19});
  d.toGround(in, 1, {-16, 19});
  d.toGround(out, 1, {14, 17});
  return d.doc;
}
Document summing() {
  Drawing d;
  const ItemId first = d.addAnalog("vsource", {-32, 6}, 0, {1}, "V1"), second = d.addAnalog("vsource", {-24, 14}, 0, {2}, "V2");
  const ItemId r1 = d.addAnalog("resistor", {-14, -5}, 0, {10'000}, "R1"), r2 = d.addAnalog("resistor", {-14, 1}, 0, {10'000}, "R2");
  const ItemId amp = addOpamp(d, {0, 0}), rf = d.addAnalog("resistor", {7, -9}, 0, {10'000}, "Rf");
  const ItemId out = d.addAnalog("voltmeter", {14, 8}, 1, {}, "Out");
  d.wire(first, 0, r1, 0);
  d.wire(second, 0, r2, 0);
  d.wire(r1, 1, amp, 1);
  d.wire(r2, 1, amp, 1);
  d.wire(r1, 1, rf, 0);
  d.wire(rf, 1, amp, 2);
  d.wire(amp, 2, out, 0);
  d.toGround(amp, 0, {-6, 8});
  d.toGround(first, 1, {-32, 21});
  d.toGround(second, 1, {-24, 21});
  d.toGround(out, 1, {14, 17});
  return d.doc;
}
Document integrator() {
  Drawing d;
  const ItemId source = d.addAnalog("square", {-38, 8}, 0, {1, -1, 1000}), in = d.addAnalog("voltmeter", {-21, 8}, 1, {}, "In");
  const ItemId rin = d.addAnalog("resistor", {-12, -1}, 0, {10'000}, "R"), c = d.addAnalog("capacitor", {7, -7}, 0, {1e-7}, "C");
  const ItemId rf = d.addAnalog("resistor", {7, -15}, 0, {100'000}, "Rf");
  const ItemId amp = addOpamp(d, {0, 0}), out = d.addAnalog("voltmeter", {14, 8}, 1, {}, "Out");
  d.wire(source, 0, in, 0);
  d.wire(in, 0, rin, 0);
  d.wire(rin, 1, amp, 1);
  d.wire(rin, 1, c, 0);
  d.wire(c, 1, amp, 2);
  d.wire(c, 0, rf, 0);
  d.wire(c, 1, rf, 1);
  d.wire(amp, 2, out, 0);
  d.toGround(amp, 0, {-6, 8});
  d.toGround(source, 1, {-38, 17});
  d.toGround(in, 1, {-21, 17});
  d.toGround(out, 1, {14, 17});
  return d.doc;
}
Document twoThresholds() { // a Schmitt trigger
  Drawing d;
  const ItemId source = d.addAnalog("sine", {-32, 4}, 0, {3, 100, 0}), in = d.addAnalog("voltmeter", {-18, 4}, 1, {}, "In");
  const ItemId amp = addOpamp(d, {0, 0}), rf = d.addAnalog("resistor", {7, 9}, 2, {10'000}, "Rf");
  const ItemId r = d.addAnalog("resistor", {-7, 15}, 1, {2200}, "R"), out = d.addAnalog("voltmeter", {19, 8}, 1, {}, "Out");
  d.wire(source, 0, in, 0);
  d.wire(in, 0, amp, 1);
  d.wire(amp, 0, r, 0);
  d.wire(r, 0, rf, 1);
  d.wire(rf, 0, amp, 2);
  d.wire(amp, 2, out, 0);
  d.toGround(r, 1, {-7, 22});
  d.toGround(source, 1, {-32, 13});
  d.toGround(in, 1, {-18, 13});
  d.toGround(out, 1, {19, 17});
  return d.doc;
}

// --- Boards in a network ---

ItemId addNamed(Drawing &d, const char *type, Point at, std::map<std::string, std::string> texts = {}, std::vector<double> values = {}) {
  const ItemId id = d.addAnalog(type, at, 0, std::move(values));
  for (auto &[key, text] : texts) d.doc.components.at(id).texts[key] = std::move(text);
  return id;
}

Document weatherThroughMqtt() {
  Drawing d;
  const ItemId sender = addBoard(d, {0, 0}, R"(// Measures the weather and sends it to the MQTT broker. Whoever wants it can have it.
#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_BME280.h>

WiFiClient net;
PubSubClient mqtt(net);
Adafruit_BME280 air;

void setup() {
  Serial.begin(115200);
  if (!air.begin(0x76)) Serial.println("No BME280 found.");
  WiFi.begin("lab", "secret123");
  while (WiFi.status() != WL_CONNECTED) delay(200);
  mqtt.setServer("broker", 1883);
}

void loop() {
  if (!mqtt.connected()) {
    Serial.println("Connecting to the broker ...");
    if (!mqtt.connect("weather")) {
      delay(2000);
      return;
    }
  }
  mqtt.loop();
  // true: the broker keeps the last value for those who come later.
  mqtt.publish("garden/temperature", String(air.readTemperature(), 1).c_str(), true);
  mqtt.publish("garden/humidity", String(air.readHumidity(), 0).c_str(), true);
  delay(1000);
}
)");
  addOnBus(d, sender, "bme280", -9);
  const ItemId receiver = addBoard(d, {66, 0}, R"(// Hears what the broker gets. A lamp for the switch of the dashboard, and a warning if it is hot.
#include <WiFi.h>
#include <PubSubClient.h>

const int lamp = 2;
WiFiClient net;
PubSubClient mqtt(net);

// Called by mqtt.loop() for each message.
void received(char *topic, byte *payload, unsigned int length) {
  String text;
  for (unsigned int i = 0; i < length; i++) text += (char)payload[i];
  Serial.printf("%s: %s\n", topic, text.c_str());
  if (strcmp(topic, "garden/lamp") == 0) digitalWrite(lamp, text == "on");
  if (strcmp(topic, "garden/temperature") == 0)
    mqtt.publish("garden/note", text.toFloat() > 30 ? "too hot" : "all good");
}

void setup() {
  Serial.begin(115200);
  pinMode(lamp, OUTPUT);
  WiFi.begin("lab", "secret123");
  while (WiFi.status() != WL_CONNECTED) delay(200);
  mqtt.setServer("broker", 1883);
  mqtt.setCallback(received);
}

void loop() {
  if (!mqtt.connected()) {
    if (mqtt.connect("lamp")) mqtt.subscribe("garden/#");  // everything that begins with garden/
    else delay(2000);
  }
  mqtt.loop();
  delay(10);
}
)");
  addLight(d, receiver);
  addNamed(d, "router", {-26, -10});
  addNamed(d, "mqtt_broker", {-26, 8});
  addNamed(d, "dash_curve", {38, 9}, {{"topic", "garden/temperature"}, {"title", "Temperature"}, {"unit", "°C"}});
  addNamed(d, "dash_gauge", {112, -10}, {{"topic", "garden/temperature"}, {"title", "Temperature"}, {"unit", "°C"}}, {-20, 50});
  addNamed(d, "dash_value", {112, 0}, {{"topic", "garden/humidity"}, {"title", "Humidity"}, {"unit", "%"}});
  addNamed(d, "dash_value", {112, 8}, {{"topic", "garden/note"}, {"title", "Note"}});
  addNamed(d, "dash_switch", {112, 16}, {{"topic", "garden/lamp"}, {"title", "Lamp"}, {"on", "on"}, {"off", "off"}});
  return d.doc;
}

Document lampInTheBrowser() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// A lamp with a page of its own. Open it in the browser below: 192.168.1.100
#include <WiFi.h>
#include <WebServer.h>

const int lamp = 2;
WebServer server(80);
int brightness = 0;

void showPage() {
  String page = "<h1>Lamp</h1><p>It shines with <b>" + String(brightness) + " %</b>.</p>";
  page += "<p><a href=\"/on\"><button>On</button></a> <a href=\"/off\"><button>Off</button></a></p>";
  page += "<form action=\"/set\">Brightness: <input type=\"range\" name=\"value\" min=\"0\" max=\"100\" value=\"" + String(brightness) + "\"><input type=\"submit\" value=\"Set\"></form>";
  server.send(200, "text/html", page);
}

void shine(int percent) {
  brightness = constrain(percent, 0, 100);
  analogWrite(lamp, map(brightness, 0, 100, 0, 255));
  Serial.printf("Brightness %d %%\n", brightness);
  server.sendHeader("Location", "/");  // back to the page
  server.send(303);
}

void setup() {
  Serial.begin(115200);
  pinMode(lamp, OUTPUT);
  WiFi.begin("lab", "secret123");
  while (WiFi.status() != WL_CONNECTED) delay(200);
  Serial.print("Open http://");
  Serial.println(WiFi.localIP());

  server.on("/", showPage);
  server.on("/on", []() { shine(100); });
  server.on("/off", []() { shine(0); });
  server.on("/set", []() { shine(server.arg("value").toInt()); });
  server.begin();
}

void loop() {
  server.handleClient();
}
)");
  addLight(d, board);
  addNamed(d, "router", {-26, -8});
  return d.doc;
}

Document umbrellaLamp() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Asks a web server for the weather. The LED says: take an umbrella!
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

const int umbrella = 2;

void setup() {
  Serial.begin(115200);
  pinMode(umbrella, OUTPUT);
  WiFi.begin("lab", "secret123");
  while (WiFi.status() != WL_CONNECTED) delay(200);
}

void loop() {
  HTTPClient http;
  http.begin("http://weather/today");
  int code = http.GET();
  if (code == HTTP_CODE_OK) {
    JsonDocument today;
    DeserializationError error = deserializeJson(today, http.getString());
    if (error) {
      Serial.printf("This is no JSON: %s\n", error.c_str());
    } else {
      const char *sky = today["sky"];
      int rain = today["rain"];
      Serial.printf("%s, %.1f C, rain %d %%\n", sky, today["temperature"].as<float>(), rain);
      digitalWrite(umbrella, rain >= 50);
    }
  } else {
    Serial.printf("No answer: %d %s\n", code, http.errorToString(code).c_str());
  }
  http.end();
  delay(3000);
}
)");
  addLight(d, board);
  addNamed(d, "router", {-26, -10});
  const ItemId web = addNamed(d, "web_server", {-26, 8}, {{"name", "weather"}, {"/today", "{\n  \"sky\": \"clouds\",\n  \"temperature\": 14.5,\n  \"rain\": 80\n}"}});
  d.doc.components.at(web).texts.erase("/data");
  return d.doc;
}

Document clockFromTheNetwork() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Gets the date and time through the Wi-Fi, so it needs no clock chip and no setting.
#include <WiFi.h>
#include <TM1637Display.h>
#include "time.h"

TM1637Display digits(18, 19);  // CLK, DIO

void setup() {
  Serial.begin(115200);
  digits.setBrightness(5);
  WiFi.begin("lab", "secret123");
  while (WiFi.status() != WL_CONNECTED) delay(200);
  configTime(3 * 3600, 0, "pool.ntp.org");  // three hours ahead of UTC, no summer time
}

void loop() {
  struct tm now;
  if (!getLocalTime(&now)) {
    Serial.println("No time yet. Is Internet switched on in the router?");
    return;
  }
  Serial.println(&now, "%A, %d %B %Y %H:%M:%S");
  digits.showNumberDecEx(now.tm_hour * 100 + now.tm_min, now.tm_sec % 2 ? 0b01000000 : 0, true);
  delay(1000);
}
)");
  const ItemId digits = addModule(d, "tm1637", 6);
  plusAndGround(d, board, digits, false, 2, 3);
  lane(d, board, kPin18, digits, 0, kSckLane);
  lane(d, board, kPin19, digits, 1, kMisoLane);
  addNamed(d, "router", {-26, -8});
  return d.doc;
}

Document remoteButton() {
  Drawing d;
  const ItemId sender = addBoard(d, {0, 0}, R"(// The button switches the lamp of the other board. ESP-NOW needs no router.
#include <WiFi.h>
#include <esp_now.h>

const int button = 4;
uint8_t everybody[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

struct Message {
  bool light;
  int number;
};
Message message = {false, 0};
int before = HIGH;

void setup() {
  Serial.begin(115200);
  pinMode(button, INPUT_PULLUP);
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) Serial.println("ESP-NOW does not start.");
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, everybody, 6);
  esp_now_add_peer(&peer);
}

void loop() {
  int now = digitalRead(button);
  if (before == HIGH && now == LOW) {
    message.light = !message.light;
    message.number++;
    esp_now_send(everybody, (uint8_t *)&message, sizeof(message));
    Serial.printf("Sent number %d\n", message.number);
  }
  before = now;
  delay(20);
}
)");
  addButton(d, sender, 7, "Button");
  const ItemId receiver = addBoard(d, {66, 0}, R"(// Waits for the messages of the other board.
#include <WiFi.h>
#include <esp_now.h>

const int lamp = 2;

struct Message {  // the same as in the other program
  bool light;
  int number;
};

void received(const esp_now_recv_info_t *info, const uint8_t *data, int length) {
  Message message;
  memcpy(&message, data, sizeof(message));
  digitalWrite(lamp, message.light);
  Serial.printf("Number %d: the lamp is %s\n", message.number, message.light ? "on" : "off");
}

void setup() {
  Serial.begin(115200);
  pinMode(lamp, OUTPUT);
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) Serial.println("ESP-NOW does not start.");
  esp_now_register_recv_cb(received);
}

void loop() {
  delay(1000);
}
)");
  addLight(d, receiver);
  return d.doc;
}

// --- Radio and industrial links ---

// VCC, GND, SCK, MISO, MOSI, NSS, RST, DIO0: LoRa.setPins(5, 17, 2)
void addRadio(Drawing &d, ItemId board, int y) {
  const ItemId id = addModule(d, "sx1276", y);
  plusAndGround(d, board, id, false);
  lane(d, board, kPin18, id, 2, kSckLane);
  lane(d, board, kPin19, id, 3, kMisoLane);
  lane(d, board, kPin23, id, 4, kMosiLane);
  lane(d, board, kPin5, id, 5, kCsLane);
  lane(d, board, kPin17, id, 6, kRstLane);
  lane(d, board, kPin2, id, 7, kDcLane);
}

Document loraGateway() {
  Drawing d;
  const ItemId node = addBoard(d, {0, 0}, R"(// A sensor node far away: it measures and sends through LoRa. No Wi-Fi is needed here.
#include <SPI.h>
#include <LoRa.h>
#include <Wire.h>
#include <Adafruit_BME280.h>

Adafruit_BME280 air;

void setup() {
  Serial.begin(115200);
  if (!air.begin(0x76)) Serial.println("No BME280 found.");
  LoRa.setPins(5, 17, 2);  // NSS, RST, DIO0
  if (!LoRa.begin(433E6)) Serial.println("No LoRa radio found.");
}

void loop() {
  String message = String(air.readTemperature(), 1) + ";" + String(air.readHumidity(), 0);
  LoRa.beginPacket();
  LoRa.print(message);
  LoRa.endPacket();
  Serial.println("sent " + message);
  delay(2000);
}
)");
  addWithI2c(d, node, "bme280", -10);
  addRadio(d, node, 8);
  const ItemId gateway = addBoard(d, {0, 44}, R"(// The gateway: what comes through LoRa goes on through Wi-Fi to the MQTT broker.
#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <PubSubClient.h>

WiFiClient net;
PubSubClient mqtt(net);

void setup() {
  Serial.begin(115200);
  WiFi.begin("lab", "secret123");
  while (WiFi.status() != WL_CONNECTED) delay(200);
  mqtt.setServer("broker", 1883);
  LoRa.setPins(5, 17, 2);
  if (!LoRa.begin(433E6)) Serial.println("No LoRa radio found.");
}

void loop() {
  if (!mqtt.connected() && !mqtt.connect("gateway")) {
    delay(2000);
    return;
  }
  mqtt.loop();
  if (LoRa.parsePacket()) {
    String message;
    while (LoRa.available()) message += (char)LoRa.read();
    Serial.printf("%s at %d dBm\n", message.c_str(), LoRa.packetRssi());
    int cut = message.indexOf(';');
    if (cut > 0) {
      mqtt.publish("field/temperature", message.substring(0, cut).c_str(), true);
      mqtt.publish("field/humidity", message.substring(cut + 1).c_str(), true);
    }
  }
  delay(10);
}
)");
  addRadio(d, gateway, 44);
  addNamed(d, "router", {-26, 34});
  addNamed(d, "mqtt_broker", {-26, 52});
  addNamed(d, "dash_value", {52, 38}, {{"topic", "field/temperature"}, {"title", "Temperature"}, {"unit", "°C"}});
  addNamed(d, "dash_value", {52, 48}, {{"topic", "field/humidity"}, {"title", "Humidity"}, {"unit", "%"}});
  return d.doc;
}

Document cardDoor() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Reads RFID cards. Only one of them switches the LED of the board on.
#include <SPI.h>
#include <MFRC522.h>

MFRC522 reader(5, 22);  // SDA, RST
const int lamp = 2;

void setup() {
  Serial.begin(115200);
  pinMode(lamp, OUTPUT);
  SPI.begin();
  reader.PCD_Init();
  Serial.println("Hold a card to the reader.");
}

void loop() {
  if (!reader.PICC_IsNewCardPresent() || !reader.PICC_ReadCardSerial()) {
    delay(50);
    return;
  }
  Serial.print("Card:");
  for (int i = 0; i < reader.uid.size; i++) Serial.printf(" %02X", reader.uid.uidByte[i]);
  bool known = reader.uid.uidByte[0] == 0xDE && reader.uid.uidByte[1] == 0xAD;
  Serial.println(known ? "  welcome" : "  unknown");
  digitalWrite(lamp, known);
  reader.PICC_HaltA();
}
)");
  // VCC, GND, RST, SCK, MISO, MOSI, SDA
  const ItemId reader = addModule(d, "mfrc522", 16);
  plusAndGround(d, board, reader, false);
  lane(d, board, kPin22, reader, 2, kRstLane);
  lane(d, board, kPin18, reader, 3, kSckLane);
  lane(d, board, kPin19, reader, 4, kMisoLane);
  lane(d, board, kPin23, reader, 5, kMosiLane);
  lane(d, board, kPin5, reader, 6, kCsLane);
  return d.doc;
}

Document whereAmI() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Where is this board? The GPS receiver knows it, if it sees four satellites.
#include <TinyGPSPlus.h>

TinyGPSPlus gps;

void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, 16, 17);  // RX, TX
}

void loop() {
  while (Serial2.available()) {
    if (gps.encode(Serial2.read()) && gps.location.isUpdated()) {
      Serial.printf("%.5f, %.5f  %d satellites\n", gps.location.lat(), gps.location.lng(), (int)gps.satellites.value());
    }
  }
}
)");
  // VCC, GND, RX, TX
  const ItemId gps = addModule(d, "neo6m", 0);
  plusAndGround(d, board, gps, false);
  lane(d, board, kPin17, gps, 2, kSckLane);
  lane(d, board, kPin16, gps, 3, kMisoLane);
  return d.doc;
}

Document remoteLamp() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// The remote control: the key 1 switches the LED on, the key 0 off.
#include <IRremote.hpp>

const int lamp = 2;

void setup() {
  Serial.begin(115200);
  pinMode(lamp, OUTPUT);
  IrReceiver.begin(4);
}

void loop() {
  if (!IrReceiver.decode()) return;
  int code = IrReceiver.decodedIRData.command;
  Serial.printf("code 0x%02X\n", code);
  if (code == 0x0C) digitalWrite(lamp, HIGH);
  if (code == 0x16) digitalWrite(lamp, LOW);
  IrReceiver.resume();
}
)");
  // VCC, GND, OUT
  const ItemId receiver = addModule(d, "irreceiver", 0);
  plusAndGround(d, board, receiver, false);
  lane(d, board, kPin4, receiver, 2, kSckLane);
  return d.doc;
}

Document bluetoothLamp() {
  Drawing d;
  addBoard(d, {0, 0}, R"(// A lamp that a phone can switch. Open Network > Phone (Bluetooth), connect and write on or off.
#include <BLEDevice.h>

const int lamp = 2;

class Heard : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *value) {
    String text = value->getValue();
    digitalWrite(lamp, text == "on");
    Serial.println("The phone wrote " + text);
  }
};

void setup() {
  Serial.begin(115200);
  pinMode(lamp, OUTPUT);
  BLEDevice::init("lamp");
  BLEServer *server = BLEDevice::createServer();
  BLEService *service = server->createService("180A");
  BLECharacteristic *value = service->createCharacteristic("2A57", BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE);
  value->setCallbacks(new Heard());
  value->setValue("off");
  service->start();
  BLEDevice::startAdvertising();
}

void loop() {}
)");
  return d.doc;
}

Document modbusThermometer() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Asks a sensor over two wires, as machines and buildings do: RS-485 with Modbus.
#include <ModbusMaster.h>

const int sending = 4;  // DE and RE of the driver
ModbusMaster node;

void before() { digitalWrite(sending, HIGH); }
void after() { digitalWrite(sending, LOW); }

void setup() {
  Serial.begin(115200);
  pinMode(sending, OUTPUT);
  Serial2.begin(9600, SERIAL_8N1, 16, 17);
  node.begin(1, Serial2);  // the address of the sensor
  node.preTransmission(before);
  node.postTransmission(after);
}

void loop() {
  uint8_t state = node.readHoldingRegisters(0, 2);
  if (state == node.ku8MBSuccess)
    Serial.printf("%.1f C, %.1f %%\n", node.getResponseBuffer(0) / 10.0, node.getResponseBuffer(1) / 10.0);
  else
    Serial.printf("No answer, code 0x%02X\n", state);
  delay(1000);
}
)");
  // VCC, GND, DI, DE, RE, RO at the left, A and B at the right
  const ItemId driver = addModule(d, "max485", 0);
  plusAndGround(d, board, driver, true);
  lane(d, board, kPin17, driver, 2, kSckLane);
  lane(d, board, kPin4, driver, 3, kMosiLane);
  lane(d, board, kPin4, driver, 4, kMosiLane);
  // The driver answers with 5 V, or with nothing at all while it sends. The diode lets
  // it only pull down, and the resistor pulls up to the 3.3 V of the board.
  const ItemId diode = d.addAnalog("schottky", {27, 10}, 0, {}, "D1"), up = d.addAnalog("resistor", {kMisoLane, 14}, 1, {10000}, "R1");
  path(d, diode, 1, driver, 5, {{30, edit::routeEnd(d.doc, WireEnd::ofPin(driver, 5)).point.y}});
  path(d, diode, 0, board, kPin16, {{kMisoLane, 10}, {kMisoLane, edit::routeEnd(d.doc, WireEnd::ofPin(board, kPin16)).point.y}});
  path(d, up, 0, diode, 0, {{kMisoLane, 10}});
  path(d, up, 1, board, kSupplyPin, {{12, 17}, {12, 14}});
  // Turned, so that A and B look to the driver.
  const ItemId sensor = d.addAnalog("modbussensor", {kModules + 26, 0}, 2);
  d.wire(driver, 6, sensor, 2);
  d.wire(driver, 7, sensor, 3);
  d.wire(sensor, 0, driver, 0);
  d.wire(sensor, 1, driver, 1);
  return d.doc;
}

Document canTwoBoards() {
  Drawing d;
  const ItemId first = addBoard(d, {0, 0}, R"(// Sends a number over CAN, the bus of cars.
#include <mcp2515.h>

MCP2515 can(5);
struct can_frame frame;

void setup() {
  Serial.begin(115200);
  if (can.reset() != MCP2515::ERROR_OK) Serial.println("No MCP2515 found.");
  can.setBitrate(CAN_500KBPS);
  can.setNormalMode();
  frame.can_id = 0x123;
  frame.can_dlc = 1;
}

void loop() {
  frame.data[0]++;
  can.sendMessage(&frame);
  delay(10);
  if (can.checkError()) Serial.println("Nobody answered.");
  delay(1000);
}
)");
  const ItemId second = addBoard(d, {0, 40}, R"(// Shows every frame that comes over CAN.
#include <mcp2515.h>

MCP2515 can(5);
struct can_frame frame;

void setup() {
  Serial.begin(115200);
  can.reset();
  can.setBitrate(CAN_500KBPS);
  can.setNormalMode();
}

void loop() {
  if (can.readMessage(&frame) == MCP2515::ERROR_OK) Serial.printf("0x%X: %d\n", (int)frame.can_id, frame.data[0]);
  delay(5);
}
)");
  // VCC, GND, SCK, MISO, MOSI, CS, INT at the left, CANH and CANL at the right
  std::vector<ItemId> chips;
  for (const auto &[board, y] : {std::pair{first, 16}, std::pair{second, 56}}) {
    const ItemId chip = addModule(d, "mcp2515", y);
    plusAndGround(d, board, chip, false);
    lane(d, board, kPin18, chip, 2, kSckLane);
    lane(d, board, kPin19, chip, 3, kMisoLane);
    lane(d, board, kPin23, chip, 4, kMosiLane);
    lane(d, board, kPin5, chip, 5, kCsLane);
    chips.push_back(chip);
  }
  for (const std::uint32_t pin : {7u, 8u}) {
    const int x = kModules + (pin == 7 ? 12 : 15);
    const int from = edit::routeEnd(d.doc, WireEnd::ofPin(chips[0], pin)).point.y, to = edit::routeEnd(d.doc, WireEnd::ofPin(chips[1], pin)).point.y;
    path(d, chips[0], pin, chips[1], pin, {{x, from}, {x, to}});
  }
  return d.doc;
}

// --- Power ---

Document batteryNode() {
  Drawing d;
  const ItemId board = addBoard(d, {0, 0}, R"(// Awake for two seconds, then eight seconds of deep sleep.
RTC_DATA_ATTR int times = 0;

void setup() {
  Serial.begin(115200);
  times++;
  Serial.printf("Awake for the %d. time\n", times);
  delay(2000);
  Serial.println("Sleeping");
  Serial.flush();
  esp_sleep_enable_timer_wakeup(8000000ULL);
  esp_deep_sleep_start();
}

void loop() {
}
)");
  d.doc.components.at(board).values = {0}; // no USB cable
  const ItemId cell = addModule(d, "lipo", 16);
  plusAndGround(d, board, cell, true);
  return d.doc;
}

Document solarCharger() {
  Drawing d;
  const ItemId sun = d.addAnalog("solar", {0, 0}), charger = d.addAnalog("tp4056", {18, 0}), cell = d.addAnalog("lipo", {36, 0}, 0, {0.05, 20});
  const ItemId meter = d.addAnalog("voltmeter", {48, 0}, 1, {}, "Cell"), ground = d.addAnalog("ground", {9, 12});
  d.wire(sun, 0, charger, 0);
  d.wire(sun, 1, charger, 1);
  d.wire(charger, 2, cell, 0);
  d.wire(charger, 3, cell, 1);
  d.wire(cell, 0, meter, 0);
  d.wire(cell, 1, meter, 1);
  d.wire(charger, 1, ground, 0);
  return d.doc;
}

// --- The 555, frequency response, transformer and JFET ---

Document timerBlinks() {
  Drawing d;
  const ItemId supply = d.addAnalog("vsource", {0, 14}, 0, {9});
  const ItemId r1 = d.addAnalog("resistor", {16, 7}, 1, {1'000}), r2 = d.addAnalog("resistor", {16, 15}, 1, {47'000});
  const ItemId c = d.addAnalog("capacitor", {16, 25}, 1, {10e-6});
  const ItemId timer = d.addAnalog("timer555", {30, 14});
  const ItemId series = d.addAnalog("resistor", {42, 14}, 0, {470}), led = d.addAnalog("lightdiode", {50, 20}, 1);
  d.wire(supply, 0, r1, 0);
  d.wire(r1, 0, timer, 7);
  d.wire(timer, 7, timer, 3);
  d.wire(r1, 1, r2, 0);
  d.wire(r1, 1, timer, 6);
  d.wire(r2, 1, timer, 5);
  d.wire(timer, 5, timer, 1);
  d.wire(r2, 1, c, 0);
  d.wire(timer, 2, series, 0);
  d.wire(series, 1, led, 0);
  d.toGround(supply, 1, {0, 22});
  d.toGround(c, 1, {16, 31});
  d.toGround(timer, 0, {28, 25});
  d.toGround(led, 1, {50, 27});
  return d.doc;
}

Document mainsAdapter() {
  Drawing d;
  const ItemId mains = d.addAnalog("sine", {0, 12}, 0, {325, 50, 0}, "Mains");
  const ItemId core = d.addAnalog("transformer", {18, 12}, 0, {10, 30, 0.999, 20, 0.1});
  const ItemId bridge = d.addAnalog("bridge", {34, 12});
  const ItemId c = d.addAnalog("capacitor", {46, 17}, 1, {1000e-6}), load = d.addAnalog("resistor", {53, 17}, 1, {220});
  const ItemId out = d.addAnalog("voltmeter", {61, 17}, 1, {}, "Out");
  d.wire(mains, 0, core, 0);
  d.wire(mains, 1, core, 1);
  d.wire(core, 2, bridge, 0);
  d.wire(core, 3, bridge, 1);
  d.wire(bridge, 2, c, 0);
  d.wire(c, 0, load, 0);
  d.wire(load, 0, out, 0);
  d.toGround(mains, 1, {0, 20});
  d.toGround(bridge, 3, {28, 20});
  d.toGround(c, 1, {46, 24});
  d.toGround(load, 1, {53, 24});
  d.toGround(out, 1, {61, 24});
  return d.doc;
}

Document dimmer() {
  Drawing d;
  const ItemId mains = d.addAnalog("sine", {0, 16}, 0, {24, 50, 0}, "Mains");
  const ItemId lamp = d.addAnalog("lamp", {14, 6}, 0, {24, 6}, "Lamp");
  const ItemId knob = d.addAnalog("potentiometer", {26, 10}, 0, {100e3}, "Dim");
  const ItemId c = d.addAnalog("capacitor", {36, 22}, 1, {100e-9});
  const ItemId d1 = d.addAnalog("diac", {42, 18}, 0, {12, 2e-3, 1});
  const ItemId t = d.addAnalog("triac", {52, 16});
  const ItemId out = d.addAnalog("voltmeter", {62, 18}, 1, {}, "Out");
  d.wire(mains, 0, lamp, 0);
  d.wire(lamp, 1, t, 0);
  d.wire(lamp, 1, knob, 0);
  d.wire(knob, 2, c, 0);
  d.wire(c, 0, d1, 0);
  d.wire(d1, 1, t, 2);
  d.wire(t, 0, out, 0);
  d.toGround(mains, 1, {0, 28});
  d.toGround(c, 1, {36, 28});
  d.toGround(t, 1, {52, 28});
  d.toGround(out, 1, {62, 28});
  return d.doc;
}
Document crystalFilter() {
  Drawing d;
  const ItemId source = d.addAnalog("sine", {0, 12}, 0, {1, 1e6, 0});
  const ItemId x = d.addAnalog("crystal", {14, 6}, 0, {1e6, 100, 20e-15, 5e-12});
  const ItemId load = d.addAnalog("resistor", {24, 12}, 1, {50});
  const ItemId out = d.addAnalog("voltmeter", {34, 12}, 1, {}, "Out");
  d.wire(source, 0, x, 0);
  d.wire(x, 1, load, 0);
  d.wire(load, 0, out, 0);
  d.toGround(source, 1, {0, 20});
  d.toGround(load, 1, {24, 20});
  d.toGround(out, 1, {34, 20});
  return d.doc;
}
Document scrLatch() {
  Drawing d;
  const ItemId supply = d.addAnalog("vsource", {0, 10}, 0, {12});
  const ItemId line = d.addAnalog("contact", {8, 4}, 0, {}, "Power"); // open it to let go
  const ItemId lamp = d.addAnalog("lamp", {20, 8}, 1, {12, 1.5}, "Lamp");
  const ItemId scr = d.addAnalog("scr", {20, 18});
  const ItemId gate = d.addAnalog("vsource", {4, 22}, 0, {5});
  const ItemId key = d.addAnalog("pushcontact", {8, 16}, 0, {}, "Fire");
  const ItemId r = d.addAnalog("resistor", {14, 20}, 0, {470});
  d.wire(supply, 0, line, 0);
  d.wire(line, 1, lamp, 0);
  d.wire(lamp, 1, scr, 0);
  d.wire(gate, 0, key, 0);
  d.wire(key, 1, r, 0);
  d.wire(r, 1, scr, 2);
  d.toGround(supply, 1, {0, 18});
  d.toGround(gate, 1, {4, 30});
  d.toGround(scr, 1, {20, 26});
  return d.doc;
}
Document ujtOscillator() {
  Drawing d;
  const ItemId supply = d.addAnalog("vsource", {0, 8}, 0, {12});
  const ItemId r = d.addAnalog("resistor", {10, 6}, 1, {100e3});
  const ItemId c = d.addAnalog("capacitor", {10, 18}, 1, {100e-9});
  const ItemId out = d.addAnalog("voltmeter", {20, 18}, 1, {}, "Out");
  const ItemId t = d.addAnalog("ujt", {34, 12}, 0, {0.63});
  d.wire(supply, 0, r, 0);
  d.wire(supply, 0, t, 2);
  d.wire(r, 1, c, 0);
  d.wire(c, 0, out, 0);
  d.wire(out, 0, t, 0);
  d.toGround(supply, 1, {0, 16});
  d.toGround(c, 1, {10, 24});
  d.toGround(out, 1, {20, 24});
  d.toGround(t, 1, {35, 20});
  return d.doc;
}
Document jfetAmplifier() {
  Drawing d;
  const ItemId supply = d.addAnalog("vsource", {0, 6}, 0, {12});
  const ItemId source = d.addAnalog("sine", {4, 20}, 0, {0.1, 1'000, 0});
  const ItemId in = d.addAnalog("capacitor", {14, 14}, 0, {1e-6}), gate = d.addAnalog("resistor", {24, 21}, 1, {1e6});
  const ItemId t = d.addAnalog("njfet", {31, 14});
  const ItemId drain = d.addAnalog("resistor", {32, 6}, 1, {3'300}), tail = d.addAnalog("resistor", {32, 21}, 1, {1'000});
  const ItemId past = d.addAnalog("capacitor", {39, 21}, 1, {100e-6});
  const ItemId out = d.addAnalog("voltmeter", {48, 18}, 1, {}, "Out");
  d.wire(source, 0, in, 0);
  d.wire(in, 1, gate, 0);
  d.wire(gate, 0, t, 0);
  d.wire(supply, 0, drain, 0);
  d.wire(drain, 1, t, 1);
  d.wire(t, 2, tail, 0);
  d.wire(tail, 0, past, 0);
  d.wire(t, 1, out, 0);
  d.toGround(supply, 1, {0, 14});
  d.toGround(source, 1, {4, 28});
  d.toGround(gate, 1, {24, 28});
  d.toGround(tail, 1, {32, 28});
  d.toGround(past, 1, {39, 28});
  d.toGround(out, 1, {48, 28});
  return d.doc;
}

const std::vector<Example> &examples() {
  static const char *const gates = QT_TRANSLATE_NOOP("Examples", "Gates");
  static const char *const memory = QT_TRANSLATE_NOOP("Examples", "Memory");
  static const char *const blocks = QT_TRANSLATE_NOOP("Examples", "Building blocks");
  static const char *const analog = QT_TRANSLATE_NOOP("Examples", "Analog");
  static const char *const mixed = QT_TRANSLATE_NOOP("Examples", "Digital with analog");
  static const char *const sensors = QT_TRANSLATE_NOOP("Examples", "Sensors and outputs");
  static const char *const boards = QT_TRANSLATE_NOOP("Examples", "Boards with a program");
  static const char *const modules = QT_TRANSLATE_NOOP("Examples", "Sensors with a program");
  static const char *const movement = QT_TRANSLATE_NOOP("Examples", "Movement, weight and weather with a program");
  static const char *const wires = QT_TRANSLATE_NOOP("Examples", "Serial ports, SPI and more pins");
  static const char *const displays = QT_TRANSLATE_NOOP("Examples", "Displays with a program");
  static const char *const storage = QT_TRANSLATE_NOOP("Examples", "Clocks and storage with a program");
  static const char *const motors = QT_TRANSLATE_NOOP("Examples", "Motors with a program");
  static const char *const network = QT_TRANSLATE_NOOP("Examples", "Boards in a network");
  static const char *const links = QT_TRANSLATE_NOOP("Examples", "Radio and industrial links");
  static const char *const diodes = QT_TRANSLATE_NOOP("Examples", "Electronics: diodes");
  static const char *const transistors = QT_TRANSLATE_NOOP("Examples", "Electronics: transistors");
  static const char *const opamps = QT_TRANSLATE_NOOP("Examples", "Electronics: op-amps");
  static const char *const timing = QT_TRANSLATE_NOOP("Examples", "Electronics: timing and signals");
  static const char *const series74 = QT_TRANSLATE_NOOP("Examples", "74 series");
  static const char *const series4000 = QT_TRANSLATE_NOOP("Examples", "4000 series");
  static const char *const supplies = QT_TRANSLATE_NOOP("Examples", "Batteries and power");
  static const std::vector<Example> all = {
      {gates, QT_TRANSLATE_NOOP("Examples", "Clock with enable"),
       QT_TRANSLATE_NOOP("Examples", "The AND gate lets the clock through only while Enable is on. Click Enable, then change the clock speed."), gatedClock},
      {gates, QT_TRANSLATE_NOOP("Examples", "Half adder"),
       QT_TRANSLATE_NOOP("Examples", "Adds two bits. Click A and B: 1 + 1 gives Sum 0 and Carry 1."), halfAdder},
      {gates, QT_TRANSLATE_NOOP("Examples", "Majority vote"),
       QT_TRANSLATE_NOOP("Examples", "The light is on when at least two of the three switches are on."), majority},
      {gates, QT_TRANSLATE_NOOP("Examples", "2-to-1 multiplexer"),
       QT_TRANSLATE_NOOP("Examples", "Select decides which input reaches the output: D0 when it is off, D1 when it is on."), multiplexer},
      {gates, QT_TRANSLATE_NOOP("Examples", "Full adder"),
       QT_TRANSLATE_NOOP("Examples", "Adds three bits. Chain several of them to add larger numbers."), fullAdder},
      {gates, QT_TRANSLATE_NOOP("Examples", "Shared bus"),
       QT_TRANSLATE_NOOP("Examples", "Two senders share one wire. With no sender it is Z; with both sending different values it is X."), bus},
      {gates, QT_TRANSLATE_NOOP("Examples", "Open collector"),
       QT_TRANSLATE_NOOP("Examples", "Each gate can only pull the line to 0 or let go. The resistor makes it 1 while both let go, that is while A and B are off."), openCollector},
      {memory, QT_TRANSLATE_NOOP("Examples", "Set-reset latch"),
       QT_TRANSLATE_NOOP("Examples", "Remembers one bit. It starts unknown (X): press Set or Reset, let go, and Q keeps its value."), latch},
      {memory, QT_TRANSLATE_NOOP("Examples", "Latch and flip-flop"),
       QT_TRANSLATE_NOOP("Examples", "Click D at different moments: the latch follows D while the clock is 1, the flip-flop only looks when the clock rises."), latchAndFlipFlop},
      {memory, QT_TRANSLATE_NOOP("Examples", "3-bit counter"),
       QT_TRANSLATE_NOOP("Examples", "Press Reset first, because flip-flops start unknown (X). Then it counts from 0 to 7: add up the numbers of the lights that are on."), counter},
      {memory, QT_TRANSLATE_NOOP("Examples", "4-bit shift register"),
       QT_TRANSLATE_NOOP("Examples", "Press Reset, then click Data: its value moves one place to the right with every clock."), shiftRegister},
      {blocks, QT_TRANSLATE_NOOP("Examples", "One of four"),
       QT_TRANSLATE_NOOP("Examples", "A decoder reads A1 and A0 as a number from 0 to 3 and turns on the light with that number."), oneOfFour},
      {blocks, QT_TRANSLATE_NOOP("Examples", "Stored number"),
       QT_TRANSLATE_NOOP("Examples", "Set a number with the switches, then press Store. The display keeps it until you press Store again. 10 to 15 are shown as A to F."), storedNumber},
      {blocks, QT_TRANSLATE_NOOP("Examples", "Counter with display"),
       QT_TRANSLATE_NOOP("Examples", "Press Reset first. The counter counts from 0 to 15 (F), and the decoder chooses the segments of each digit."), counterWithDisplay},
      {blocks, QT_TRANSLATE_NOOP("Examples", "Digits from a ROM"),
       QT_TRANSLATE_NOOP("Examples", "Click a key. The ROM holds the segments of each digit. Double-click it to draw digits of your own."), romDecoder},
      {blocks, QT_TRANSLATE_NOOP("Examples", "Letters one by one"),
       QT_TRANSLATE_NOOP("Examples", "The sequencer sends the next byte with every clock. Double-click it to write a text of your own."), letters},
      {blocks, QT_TRANSLATE_NOOP("Examples", "Traffic light"),
       QT_TRANSLATE_NOOP("Examples", "Each step of the sequencer turns on some of the lights. Double-click it to change the order or how long each one lasts."), trafficLight},
      {analog, QT_TRANSLATE_NOOP("Examples", "Voltage divider"),
       QT_TRANSLATE_NOOP("Examples", "R2 gets its share of the battery: 9 V × 2 kΩ / (1 kΩ + 2 kΩ) = 6 V. Double-click a resistor to change its value."), voltageDivider},
      {analog, QT_TRANSLATE_NOOP("Examples", "Ohm's law"),
       QT_TRANSLATE_NOOP("Examples", "Click the switch. The current is voltage divided by resistance: 9 V / 1 kΩ = 9 mA. Double-click R and try 2k."), ohmsLaw},
      {analog, QT_TRANSLATE_NOOP("Examples", "Adjustable voltage"),
       QT_TRANSLATE_NOOP("Examples", "Click along the potentiometer to move its slider. The voltmeter shows the part of the 10 V below the slider."), slider},
      {analog, QT_TRANSLATE_NOOP("Examples", "Wheatstone bridge"),
       QT_TRANSLATE_NOOP("Examples", "Move the slider until the voltmeter shows 0 V. Then both sides divide the voltage alike: R1 / R2 = R3 / the resistance in use."), bridge},
      {analog, QT_TRANSLATE_NOOP("Examples", "Charging a capacitor"),
       QT_TRANSLATE_NOOP("Examples", "Click Charge. After R × C = 1 second the capacitor has 63 % of 9 V, after 5 seconds almost all. Open Charge and close Discharge to empty it."), charging},
      {analog, QT_TRANSLATE_NOOP("Examples", "Current in a coil"),
       QT_TRANSLATE_NOOP("Examples", "A coil does not let its current jump: it rises and falls slowly while the voltage jumps. Try 1 mH and 50 mH."), coil},
      {analog, QT_TRANSLATE_NOOP("Examples", "Low-pass filter"),
       QT_TRANSLATE_NOOP("Examples", "Out is smaller than In and comes later. Double-click the source and try 100 Hz and 10k: high frequencies are held back. Simulation, Frequency response draws it."), lowPass},
      {analog, QT_TRANSLATE_NOOP("Examples", "Resonance"),
       QT_TRANSLATE_NOOP("Examples", "At 503 Hz coil and capacitor cancel each other and R gets the whole 5 V. Double-click the source and try 250 Hz or 1k."), resonance},
      {analog, QT_TRANSLATE_NOOP("Examples", "Ringing"),
       QT_TRANSLATE_NOOP("Examples", "Every jump makes coil and capacitor swing at 503 Hz. R takes the energy away: with 632 Ω or more nothing swings any more."), ringing},
      {analog, QT_TRANSLATE_NOOP("Examples", "LED and resistor"),
       QT_TRANSLATE_NOOP("Examples", "The LED keeps about 2 V, R gets the rest: (9 V - 2 V) / 470 Ω = 15 mA. Double-click R: with 2k it is darker, and 100 Ω is too little."), light},
      {diodes, QT_TRANSLATE_NOOP("Examples", "Half-wave rectifier"),
       QT_TRANSLATE_NOOP("Examples", "The diode lets only the upper half through and keeps 0.7 V. Click Smooth: the capacitor fills the gaps."), halfWave},
      {diodes, QT_TRANSLATE_NOOP("Examples", "Bridge rectifier"),
       QT_TRANSLATE_NOOP("Examples", "Four diodes turn the lower half around. Ground is at the minus output: move it to the source and half of the wave reads below 0 V. Click Smooth."), fullWave},
      {diodes, QT_TRANSLATE_NOOP("Examples", "Zener regulator"),
       QT_TRANSLATE_NOOP("Examples", "In moves from 9 V to 15 V, but the Zener diode holds Out near 5.1 V. Double-click Load and try 100 Ω: then nothing is left for the diode."), regulator},
      {diodes, QT_TRANSLATE_NOOP("Examples", "Diode clipper"),
       QT_TRANSLATE_NOOP("Examples", "The diode cuts off everything above 0.7 V. Turn the diode around and the lower half is cut instead."), clipper},
      {diodes, QT_TRANSLATE_NOOP("Examples", "Clipper with two levels"),
       QT_TRANSLATE_NOOP("Examples", "Each diode begins to conduct 0.7 V beyond its source: Out stays between -2.7 V and 3.7 V. Change V1 and V2."), twoLevels},
      {diodes, QT_TRANSLATE_NOOP("Examples", "Diode clamper"),
       QT_TRANSLATE_NOOP("Examples", "The capacitor charges once and then lifts the whole wave: the lower peak stays near -0.7 V. Turn the diode around to push it down."), clamper},
      {diodes, QT_TRANSLATE_NOOP("Examples", "Voltage doubler"),
       QT_TRANSLATE_NOOP("Examples", "Two diodes and two capacitors make about 8.6 V DC out of a wave with 5 V peaks: twice the peak, less two diodes."), doubler},
      {transistors, QT_TRANSLATE_NOOP("Examples", "Transistor as a switch"),
       QT_TRANSLATE_NOOP("Examples", "Click the switch. A small base current turns on the large one of the LED. Double-click RB and try 1M: then the transistor opens only a little."), transistorSwitch},
      {transistors, QT_TRANSLATE_NOOP("Examples", "Transistor amplifier"),
       QT_TRANSLATE_NOOP("Examples", "Out moves about 4.5 times as far as In, and the other way round. The gain is about RC / RE. Try 2k for RE."), amplifier},
      {transistors, QT_TRANSLATE_NOOP("Examples", "CMOS inverter"),
       QT_TRANSLATE_NOOP("Examples", "Click along the potentiometer. Near 0 V the upper transistor conducts, near 5 V the lower one. Only in the middle a current flows through both."), cmosInverter},
      {transistors, QT_TRANSLATE_NOOP("Examples", "Blinker with two transistors"),
       QT_TRANSLATE_NOOP("Examples", "Each transistor turns the other one off, until its capacitor is charged. Double-click C1 and try 47u."), blinker},
      {transistors, QT_TRANSLATE_NOOP("Examples", "Emitter follower"),
       QT_TRANSLATE_NOOP("Examples", "Out follows In, about 0.7 V lower. It does not amplify the voltage, but it can drive far more current than the source gives."), follower},
      {transistors, QT_TRANSLATE_NOOP("Examples", "Current mirror"),
       QT_TRANSLATE_NOOP("Examples", "R sets about 1 mA, and the right transistor copies it, whatever Load is. Try 1k and 8k for Load."), currentMirror},
      {opamps, QT_TRANSLATE_NOOP("Examples", "Inverting amplifier"),
       QT_TRANSLATE_NOOP("Examples", "Out = -In × Rf / Rin, here -10. Set the sine to 2 V: the op-amp cannot go beyond its supply and cuts the peaks."), inverting},
      {opamps, QT_TRANSLATE_NOOP("Examples", "Non-inverting amplifier"),
       QT_TRANSLATE_NOOP("Examples", "Out = In × (1 + Rf / R), here 11, with the same sign as In. Change R and Rf."), nonInverting},
      {opamps, QT_TRANSLATE_NOOP("Examples", "Summing amplifier"),
       QT_TRANSLATE_NOOP("Examples", "Out = -(V1 + V2) here, because all resistors are equal. Change one source or one resistor."), summing},
      {opamps, QT_TRANSLATE_NOOP("Examples", "Integrator"),
       QT_TRANSLATE_NOOP("Examples", "A square wave becomes a triangle. Rf keeps the output from drifting away. Try another value for C."), integrator},
      {opamps, QT_TRANSLATE_NOOP("Examples", "Schmitt trigger"),
       QT_TRANSLATE_NOOP("Examples", "Out jumps to the other side only when In passes about +2.2 V or -2.2 V, so noise between them does nothing. Change R."), twoThresholds},
      {mixed, QT_TRANSLATE_NOOP("Examples", "Gate drives an LED"),
       QT_TRANSLATE_NOOP("Examples", "Click A and B. The output of the AND gate gives only a small current to the base; the transistor switches the large one of the LED."), gateDrivesLed},
      {mixed, QT_TRANSLATE_NOOP("Examples", "Voltage becomes a level"),
       QT_TRANSLATE_NOOP("Examples", "Click along the potentiometer. Above 3 V the gate reads 1, below 2 V it reads 0, and in between it keeps what it had."), voltageToLevel},
      {mixed, QT_TRANSLATE_NOOP("Examples", "Oscillator with one gate"),
       QT_TRANSLATE_NOOP("Examples", "The gate charges C through R until it reads 1, then empties it until it reads 0. Double-click C and try 47u."), gateOscillator},
      {sensors, QT_TRANSLATE_NOOP("Examples", "Night light"),
       QT_TRANSLATE_NOOP("Examples", "Click the slider of the light sensor. Below 10 lx the comparator lets the transistor pull the relay, and the lamp of the other circuit goes on."), nightLight},
      {sensors, QT_TRANSLATE_NOOP("Examples", "Fan that starts when it is warm"),
       QT_TRANSLATE_NOOP("Examples", "Click the slider of the thermistor. The potentiometer sets the temperature at which the fan starts."), coolingFan},
      {sensors, QT_TRANSLATE_NOOP("Examples", "Alarm"),
       QT_TRANSLATE_NOOP("Examples", "Click Armed. Now a person in the room, or a door that opens and takes its magnet away, starts the buzzer."), alarm},
      {sensors, QT_TRANSLATE_NOOP("Examples", "Fuse"),
       QT_TRANSLATE_NOOP("Examples", "The lamp needs 0.2 A. Hold More: the fuse gets more than twice its current and melts. Reset puts in a new one."), fuseMelts},
      {sensors, QT_TRANSLATE_NOOP("Examples", "5 V from an alternating voltage"),
       QT_TRANSLATE_NOOP("Examples", "Rectifier, capacitor and regulator. Before goes up and down, After stays at 5 V. Double-click the capacitor and try 220u."), fiveVolts},
      {sensors, QT_TRANSLATE_NOOP("Examples", "Color mixer"),
       QT_TRANSLATE_NOOP("Examples", "Click along the three potentiometers and mix the light of the RGB LED. The further to the left, the brighter."), colorMixer},
      {sensors, QT_TRANSLATE_NOOP("Examples", "Motor with a transistor"),
       QT_TRANSLATE_NOOP("Examples", "Hold Go. The slider of the motor is its load: the more, the slower it turns. The diode takes the current when the transistor blocks."), motorSwitch},
      {boards, QT_TRANSLATE_NOOP("Examples", "Blink"),
       QT_TRANSLATE_NOOP("Examples", "The first program for every board. Click \"Edit in VS Code\" below, change a delay and save: the board takes it over at once."), blink},
      {boards, QT_TRANSLATE_NOOP("Examples", "Button and LED"),
       QT_TRANSLATE_NOOP("Examples", "Click the button: the program sees its pin go LOW and turns the LED on or off."), readButton},
      {boards, QT_TRANSLATE_NOOP("Examples", "Potentiometer and LED"),
       QT_TRANSLATE_NOOP("Examples", "Click along the potentiometer. The program measures its voltage, sets the brightness of the LED and prints both."), readPotentiometer},
      {boards, QT_TRANSLATE_NOOP("Examples", "Two tasks and a queue"),
       QT_TRANSLATE_NOOP("Examples", "One task reads the potentiometer, the other one blinks. Click along the potentiometer: the LED blinks faster or slower."), twoTasks},
      {modules, QT_TRANSLATE_NOOP("Examples", "Warning when it is warm"),
       QT_TRANSLATE_NOOP("Examples", "Click the upper slider of the DHT22. Above 28 °C the program turns on the LED of the board. Below you see what it prints."), tooWarm},
      {modules, QT_TRANSLATE_NOOP("Examples", "Weather station"),
       QT_TRANSLATE_NOOP("Examples", "Two sensors share two wires, SDA and SCL. Click their sliders and watch the values below."), weatherStation},
      {modules, QT_TRANSLATE_NOOP("Examples", "Search the I²C bus"),
       QT_TRANSLATE_NOOP("Examples", "Every sensor on the two wires has its own address. Double-click one to give it another address; the next search finds it there."), findOnBus},
      {modules, QT_TRANSLATE_NOOP("Examples", "Two thermometers on one wire"),
       QT_TRANSLATE_NOOP("Examples", "Each DS18B20 has its own number, so one pin is enough. The resistor keeps the wire HIGH; without it nobody is found."), twoThermometers},
      {modules, QT_TRANSLATE_NOOP("Examples", "Parking aid"),
       QT_TRANSLATE_NOOP("Examples", "Move the slider closer than 100 cm. The sensor answers with 5 V, too much for the board: R1 and R2 make 3.3 V out of it."), parkingAid},
      {modules, QT_TRANSLATE_NOOP("Examples", "Spirit level"),
       QT_TRANSLATE_NOOP("Examples", "Click along Roll and Pitch. The program finds both angles from the direction of gravity."), spiritLevel},
      {modules, QT_TRANSLATE_NOOP("Examples", "Energy meter"),
       QT_TRANSLATE_NOOP("Examples", "Click the switch. The INA219 measures voltage and current of the lamp, and the program adds up the energy."), energyMeter},
      {movement, QT_TRANSLATE_NOOP("Examples", "Kitchen scale"),
       QT_TRANSLATE_NOOP("Examples", "Wait for \"Ready\", then click along the slider of the load cell. The HX711 measures a voltage of a few millivolts."), kitchenScale},
      {movement, QT_TRANSLATE_NOOP("Examples", "Distance with a laser"),
       QT_TRANSLATE_NOOP("Examples", "Click along the slider of the VL53L0X. Closer than 30 cm the LED of the board goes on."), laserDistance},
      {movement, QT_TRANSLATE_NOOP("Examples", "Compass on an OLED"),
       QT_TRANSLATE_NOOP("Examples", "Turn the HMC5883L with its slider: the needle on the display still points to the north."), compassOnOled},
      {movement, QT_TRANSLATE_NOOP("Examples", "Rotary encoder"),
       QT_TRANSLATE_NOOP("Examples", "Click the arrows below the knob: each click is one step. A click on the knob itself presses its button, another one lets it go."), knobWithSteps},
      {movement, QT_TRANSLATE_NOOP("Examples", "Wind and rain"),
       QT_TRANSLATE_NOOP("Examples", "Click along both sliders. The program counts how often the contacts close."), windAndRain},
      {wires, QT_TRANSLATE_NOOP("Examples", "Air quality"),
       QT_TRANSLATE_NOOP("Examples", "Two sensors with a serial port each. Click their sliders. \"Messages on the wires\" below shows every byte."), airQuality},
      {wires, QT_TRANSLATE_NOOP("Examples", "Two boards talk"),
       QT_TRANSLATE_NOOP("Examples", "Click along the knob of the first board: the LED of the second one follows. The TX of one goes to the RX of the other."), twoBoards},
      {wires, QT_TRANSLATE_NOOP("Examples", "Oven with a thermocouple"),
       QT_TRANSLATE_NOOP("Examples", "Click along the slider of the MAX6675. Below 195 °C the heater goes on, above 205 °C it goes off."), oven},
      {wires, QT_TRANSLATE_NOOP("Examples", "Three knobs on SPI"),
       QT_TRANSLATE_NOOP("Examples", "Click along the knobs. The MCP3008 measures them, and the program shows them as bars."), threeKnobs},
      {wires, QT_TRANSLATE_NOOP("Examples", "Running light with a PCF8574"),
       QT_TRANSLATE_NOOP("Examples", "Two wires are enough for four LEDs and a button. Hold the button: the light runs the other way."), morePins},
      {wires, QT_TRANSLATE_NOOP("Examples", "Two equal sensors"),
       QT_TRANSLATE_NOOP("Examples", "Both have the address 0x38, so they cannot share a bus. The TCA9548A connects them one after the other."), equalSensors},
      {wires, QT_TRANSLATE_NOOP("Examples", "Code lock"),
       QT_TRANSLATE_NOOP("Examples", "Touch the keys 3, 1, 4: click one, and the next. The LED of the board goes on."), codeLock},
      {displays, QT_TRANSLATE_NOOP("Examples", "Weather on an OLED"),
       QT_TRANSLATE_NOOP("Examples", "Click the sliders of the BME280 and watch the display. Both share the wires SDA and SCL."), weatherOnOled},
      {displays, QT_TRANSLATE_NOOP("Examples", "Curve on an OLED"),
       QT_TRANSLATE_NOOP("Examples", "Click along the knob: the display draws its voltage like an oscilloscope."), curveOnOled},
      {displays, QT_TRANSLATE_NOOP("Examples", "Thermometer on an LCD"),
       QT_TRANSLATE_NOOP("Examples", "The first signs of both lines are drawn by the program. Turn the contrast down and up to see what happens."), thermometerOnLcd},
      {displays, QT_TRANSLATE_NOOP("Examples", "Overview on a large LCD"),
       QT_TRANSLATE_NOOP("Examples", "Four lines show all values at the same time. An LCD needs 5 V, the sensor gets 3.3 V."), overviewOnLcd},
      {displays, QT_TRANSLATE_NOOP("Examples", "Weather in colours"),
       QT_TRANSLATE_NOOP("Examples", "Click along the first slider of the BME280: the bar grows and goes from blue to red. The display is an ST7735 with SPI."), weatherInColours},
      {displays, QT_TRANSLATE_NOOP("Examples", "Calculator"),
       QT_TRANSLATE_NOOP("Examples", "Click the keys: A is +, B is -, C is times, D is divided by, # is = and * clears. This LCD has a wire for each signal, and its contrast is set by a potentiometer."), calculator},
      {displays, QT_TRANSLATE_NOOP("Examples", "Moving text"),
       QT_TRANSLATE_NOOP("Examples", "Four LED matrices with a MAX7219 each. Click along the knob to change the speed."), movingText},
      {displays, QT_TRANSLATE_NOOP("Examples", "Electronic die"),
       QT_TRANSLATE_NOOP("Examples", "Hold the button to roll, let it go to stop."), dice},
      {displays, QT_TRANSLATE_NOOP("Examples", "Rainbow on 24 LEDs"),
       QT_TRANSLATE_NOOP("Examples", "DOUT of the strip goes to DIN of the ring, so one pin is enough for all. Click along the knob to make them brighter."), rainbow},
      {storage, QT_TRANSLATE_NOOP("Examples", "Weather station with an SD card"),
       QT_TRANSLATE_NOOP("Examples", "A line for every five seconds. Click Reset: the lines are still on the card. \"Stored data\" below shows the file."), weatherOnCard},
      {storage, QT_TRANSLATE_NOOP("Examples", "Settings that stay"),
       QT_TRANSLATE_NOOP("Examples", "Press the button to blink faster, then click Reset: the board still knows the speed, and counts its starts."), settingsThatStay},
      {storage, QT_TRANSLATE_NOOP("Examples", "Counter that remembers"),
       QT_TRANSLATE_NOOP("Examples", "Press the button for each visitor, then click Reset: the AT24C32 kept the number."), counterThatRemembers},
      {storage, QT_TRANSLATE_NOOP("Examples", "Recorder with a flash memory"),
       QT_TRANSLATE_NOOP("Examples", "Hold the button for a moment and click along the knob while it records. After a reset the curve comes back from the W25Q80."), recorder},
      {storage, QT_TRANSLATE_NOOP("Examples", "Clock with four digits"),
       QT_TRANSLATE_NOOP("Examples", "Hold the button to see minutes and seconds. Double-click the DS1307 to choose the time at which it begins."), clockWithDigits},
      {storage, QT_TRANSLATE_NOOP("Examples", "Clock with hands"),
       QT_TRANSLATE_NOOP("Examples", "A DS3231 and a display with 240 x 240 dots. Only the hands are drawn again, so nothing flickers."), clockWithHands},
      {motors, QT_TRANSLATE_NOOP("Examples", "Servo follows a knob"),
       QT_TRANSLATE_NOOP("Examples", "Click along the knob: the servo goes to the same angle. It gets 5 V, because 3.3 V are too little for it."), servoAndKnob},
      {motors, QT_TRANSLATE_NOOP("Examples", "Servo shows a distance"),
       QT_TRANSLATE_NOOP("Examples", "Move the slider of the HC-SR04: the servo points to the distance that the program measures."), servoAndDistance},
      {motors, QT_TRANSLATE_NOOP("Examples", "Robot arm with a PCA9685"),
       QT_TRANSLATE_NOOP("Examples", "Two wires are enough for up to 16 servos. They have a battery of their own, and its minus is connected to the GND of the board."), robotArm},
      {motors, QT_TRANSLATE_NOOP("Examples", "Robot that avoids walls"),
       QT_TRANSLATE_NOOP("Examples", "Move the slider of the distance sensor below 25 cm: one of the wheels turns back."), wheelsAndWalls},
      {motors, QT_TRANSLATE_NOOP("Examples", "Brushless motor with a knob"),
       QT_TRANSLATE_NOOP("Examples", "Wait for \"Ready\", then click along the knob. Without two seconds of standstill first, the motor does not start."), brushlessAndKnob},
      {motors, QT_TRANSLATE_NOOP("Examples", "Motor forwards and backwards"),
       QT_TRANSLATE_NOOP("Examples", "Click along the knob: the middle is stop, the ends are full speed in both directions. The slider of the motor is its load."), motorWithDriver},
      {motors, QT_TRANSLATE_NOOP("Examples", "Stepper motor 28BYJ-48"),
       QT_TRANSLATE_NOOP("Examples", "A quarter turn there and back, step by step. Move the slider far to the right: with too much load it loses steps."), stepperWithDarlingtons},
      {motors, QT_TRANSLATE_NOOP("Examples", "Stepper motor with an A4988"),
       QT_TRANSLATE_NOOP("Examples", "Two turns there and back, starting and stopping softly. The program only gives steps and a direction, the A4988 does the rest."), stepperWithA4988},
      {network, QT_TRANSLATE_NOOP("Examples", "Weather through MQTT"),
       QT_TRANSLATE_NOOP("Examples", "One board sends the weather, the other one hears it. Click the slider of the BME280 and the switch \"Lamp\" of the dashboard, or switch the broker off."), weatherThroughMqtt},
      {network, QT_TRANSLATE_NOOP("Examples", "Lamp in the browser"),
       QT_TRANSLATE_NOOP("Examples", "Wait for the address, then choose \"Network\" and \"Browser\" below, type 192.168.1.100 and press Open. The page belongs to the board."), lampInTheBrowser},
      {network, QT_TRANSLATE_NOOP("Examples", "Umbrella lamp"),
       QT_TRANSLATE_NOOP("Examples", "The board reads the weather from a web server. Double-click the server and change the rain to 10."), umbrellaLamp},
      {network, QT_TRANSLATE_NOOP("Examples", "Clock from the network"),
       QT_TRANSLATE_NOOP("Examples", "Every simulation begins on 1 January 2027 at 12:00 UTC, so results stay the same. The program adds three hours. Double-click it to switch Internet off, then click Reset."), clockFromTheNetwork},
      {network, QT_TRANSLATE_NOOP("Examples", "Remote button with ESP-NOW"),
       QT_TRANSLATE_NOOP("Examples", "Click the button of the left board: the lamp of the right one goes on. Both talk without a router."), remoteButton},
      {links, QT_TRANSLATE_NOOP("Examples", "Sensor node and gateway with LoRa"),
       QT_TRANSLATE_NOOP("Examples", "The node sends through LoRa, the gateway passes it on through MQTT. Click along the sliders of the BME280, or move a radio far away."), loraGateway},
      {links, QT_TRANSLATE_NOOP("Examples", "Door with RFID cards"),
       QT_TRANSLATE_NOOP("Examples", "Click along the slider of the reader: 0 is no card, 1 to 3 are three cards. Only the first one is welcome."), cardDoor},
      {links, QT_TRANSLATE_NOOP("Examples", "Position from GPS"),
       QT_TRANSLATE_NOOP("Examples", "Fewer than four satellites give no position. Double-click the receiver to choose where it is."), whereAmI},
      {links, QT_TRANSLATE_NOOP("Examples", "Remote control for a lamp"),
       QT_TRANSLATE_NOOP("Examples", "Click a key of the remote: the slider of the receiver says which one. 2 is the key 1, 1 is the key 0."), remoteLamp},
      {links, QT_TRANSLATE_NOOP("Examples", "Lamp over Bluetooth"),
       QT_TRANSLATE_NOOP("Examples", "Open Network, then Phone (Bluetooth). Connect to \"lamp\" and write on or off."), bluetoothLamp},
      {links, QT_TRANSLATE_NOOP("Examples", "Sensor on RS-485 with Modbus"),
       QT_TRANSLATE_NOOP("Examples", "Two wires, A and B, carry the question and the answer. Click along the sliders of the sensor. D1 keeps the 5 V of the driver away from the board."), modbusThermometer},
      {links, QT_TRANSLATE_NOOP("Examples", "Two boards on CAN"),
       QT_TRANSLATE_NOOP("Examples", "Each board has an MCP2515. CANH goes to CANH, CANL to CANL."), canTwoBoards},
      {supplies, QT_TRANSLATE_NOOP("Examples", "A node that sleeps on its battery"),
       QT_TRANSLATE_NOOP("Examples", "The board has no USB cable. Run, then open Simulation, Power report: it tells how long the battery lasts."), batteryNode},
      {supplies, QT_TRANSLATE_NOOP("Examples", "Charging a battery with a solar cell"),
       QT_TRANSLATE_NOOP("Examples", "A TP4056 charges a small cell. Move the slider of the solar cell to change the sunlight."), solarCharger},
      {timing, QT_TRANSLATE_NOOP("Examples", "A 555 that blinks an LED"),
       QT_TRANSLATE_NOOP("Examples", "R1, R2 and C decide how fast: T = 0.693 (R1 + 2 R2) C. Change the capacitor and watch."), timerBlinks},
      {timing, QT_TRANSLATE_NOOP("Examples", "Mains adapter with a transformer"),
       QT_TRANSLATE_NOOP("Examples", "A transformer makes 325 V into about 11 V of amplitude, a bridge and a capacitor make about 9 V steady of it. Change the turns ratio."), mainsAdapter},
      {timing, QT_TRANSLATE_NOOP("Examples", "JFET amplifier"),
       QT_TRANSLATE_NOOP("Examples", "A small wave at the gate becomes about nine times larger at the drain. See it also in Simulation, Frequency response."), jfetAmplifier},
      {timing, QT_TRANSLATE_NOOP("Examples", "An SCR that stays on"),
       QT_TRANSLATE_NOOP("Examples", "Close Power, then press Fire: the lamp lights and stays lit. Open Power to stop it."), scrLatch},
      {timing, QT_TRANSLATE_NOOP("Examples", "Lamp dimmer with a triac"),
       QT_TRANSLATE_NOOP("Examples", "A capacitor fills through Dim until the diac fires the triac, in each half wave. Move Dim."), dimmer},
      {timing, QT_TRANSLATE_NOOP("Examples", "Unijunction oscillator"),
       QT_TRANSLATE_NOOP("Examples", "The capacitor fills until the transistor fires and empties it. Watch the curve of Out."), ujtOscillator},
      {timing, QT_TRANSLATE_NOOP("Examples", "A quartz crystal"),
       QT_TRANSLATE_NOOP("Examples", "Open Simulation, Frequency response, and set From 999000 Hz and To 1003000 Hz: a peak at 1 MHz and a dip just above."), crystalFilter},
      {series74, QT_TRANSLATE_NOOP("Examples", "One NAND of a 7400"),
       QT_TRANSLATE_NOOP("Examples", "The pins are where they are on the real chip. Y is off only while A and B are both on."), firstChip},
      {series74, QT_TRANSLATE_NOOP("Examples", "Counter from 0 to 9"),
       QT_TRANSLATE_NOOP("Examples", "Turn on Run. The 74161 counts, the NAND gate sees the 9 and lets the next clock load 0, and the 7447 drives the display."), decadeCounter},
      {series74, QT_TRANSLATE_NOOP("Examples", "Adding with a 74283"),
       QT_TRANSLATE_NOOP("Examples", "Set two numbers with the switches A and B. The display shows the sum, and the LED stands for 16 more."), addition},
      {series74, QT_TRANSLATE_NOOP("Examples", "Counter from 00 to 99"),
       QT_TRANSLATE_NOOP("Examples", "Turn on Run. The first 74160 lets the second one count only while it shows 9."), twoDigits},
      {series4000, QT_TRANSLATE_NOOP("Examples", "Running light with a 4017"),
       QT_TRANSLATE_NOOP("Examples", "Press Reset first. Each clock lights the next LED, one of ten."), runningLight},
  };
  return all;
}

} // namespace app
