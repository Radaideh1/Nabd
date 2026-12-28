// SPDX-License-Identifier: GPL-3.0-or-later
#include "examples.h"

#include "core/chips.h"
#include "edit.h"

#include <QCoreApplication>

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

const std::vector<Example> &examples() {
  static const char *const gates = QT_TRANSLATE_NOOP("Examples", "Gates");
  static const char *const memory = QT_TRANSLATE_NOOP("Examples", "Memory");
  static const char *const blocks = QT_TRANSLATE_NOOP("Examples", "Building blocks");
  static const char *const analog = QT_TRANSLATE_NOOP("Examples", "Analog");
  static const char *const mixed = QT_TRANSLATE_NOOP("Examples", "Digital with analog");
  static const char *const series74 = QT_TRANSLATE_NOOP("Examples", "74 series");
  static const char *const series4000 = QT_TRANSLATE_NOOP("Examples", "4000 series");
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
       QT_TRANSLATE_NOOP("Examples", "Out is smaller than In and comes later. Double-click the source and try 100 Hz and 10k: high frequencies are held back."), lowPass},
      {analog, QT_TRANSLATE_NOOP("Examples", "Resonance"),
       QT_TRANSLATE_NOOP("Examples", "At 503 Hz coil and capacitor cancel each other and R gets the whole 5 V. Double-click the source and try 250 Hz or 1k."), resonance},
      {analog, QT_TRANSLATE_NOOP("Examples", "Ringing"),
       QT_TRANSLATE_NOOP("Examples", "Every jump makes coil and capacitor swing at 503 Hz. R takes the energy away: with 632 Ω or more nothing swings any more."), ringing},
      {analog, QT_TRANSLATE_NOOP("Examples", "LED and resistor"),
       QT_TRANSLATE_NOOP("Examples", "The LED keeps about 2 V, R gets the rest: (9 V - 2 V) / 470 Ω = 15 mA. Double-click R: with 2k it is darker, and 100 Ω is too little."), light},
      {analog, QT_TRANSLATE_NOOP("Examples", "Half-wave rectifier"),
       QT_TRANSLATE_NOOP("Examples", "The diode lets only the upper half through and keeps 0.7 V. Click Smooth: the capacitor fills the gaps."), halfWave},
      {analog, QT_TRANSLATE_NOOP("Examples", "Bridge rectifier"),
       QT_TRANSLATE_NOOP("Examples", "Four diodes turn the lower half around. Click Smooth: the ripple is half as large as with one diode. Try 1000u for C."), fullWave},
      {analog, QT_TRANSLATE_NOOP("Examples", "Zener regulator"),
       QT_TRANSLATE_NOOP("Examples", "In moves from 9 V to 15 V, but the Zener diode holds Out near 5.1 V. Double-click Load and try 100 Ω: then nothing is left for the diode."), regulator},
      {analog, QT_TRANSLATE_NOOP("Examples", "Transistor as a switch"),
       QT_TRANSLATE_NOOP("Examples", "Click the switch. A small base current turns on the large one of the LED. Double-click RB and try 1M: then the transistor opens only a little."), transistorSwitch},
      {analog, QT_TRANSLATE_NOOP("Examples", "Transistor amplifier"),
       QT_TRANSLATE_NOOP("Examples", "Out moves about 4.5 times as far as In, and the other way round. The gain is about RC / RE. Try 2k for RE."), amplifier},
      {analog, QT_TRANSLATE_NOOP("Examples", "CMOS inverter"),
       QT_TRANSLATE_NOOP("Examples", "Click along the potentiometer. Near 0 V the upper transistor conducts, near 5 V the lower one. Only in the middle a current flows through both."), cmosInverter},
      {analog, QT_TRANSLATE_NOOP("Examples", "Blinker with two transistors"),
       QT_TRANSLATE_NOOP("Examples", "Each transistor turns the other one off, until its capacitor is charged. Double-click C1 and try 47u."), blinker},
      {mixed, QT_TRANSLATE_NOOP("Examples", "Gate drives an LED"),
       QT_TRANSLATE_NOOP("Examples", "Click A and B. The output of the AND gate gives only a small current to the base; the transistor switches the large one of the LED."), gateDrivesLed},
      {mixed, QT_TRANSLATE_NOOP("Examples", "Voltage becomes a level"),
       QT_TRANSLATE_NOOP("Examples", "Click along the potentiometer. Above 3 V the gate reads 1, below 2 V it reads 0, and in between it keeps what it had."), voltageToLevel},
      {mixed, QT_TRANSLATE_NOOP("Examples", "Oscillator with one gate"),
       QT_TRANSLATE_NOOP("Examples", "The gate charges C through R until it reads 1, then empties it until it reads 0. Double-click C and try 47u."), gateOscillator},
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
