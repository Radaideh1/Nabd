// SPDX-License-Identifier: GPL-3.0-or-later
#include "examples.h"

#include "edit.h"

#include <QCoreApplication>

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

} // namespace

const std::vector<Example> &examples() {
  static const std::vector<Example> all = {
      {QT_TRANSLATE_NOOP("Examples", "Clock with enable"),
       QT_TRANSLATE_NOOP("Examples", "The AND gate lets the clock through only while Enable is on. Click Enable, then change the clock speed."), gatedClock},
      {QT_TRANSLATE_NOOP("Examples", "Half adder"),
       QT_TRANSLATE_NOOP("Examples", "Adds two bits. Click A and B: 1 + 1 gives Sum 0 and Carry 1."), halfAdder},
      {QT_TRANSLATE_NOOP("Examples", "Majority vote"),
       QT_TRANSLATE_NOOP("Examples", "The light is on when at least two of the three switches are on."), majority},
      {QT_TRANSLATE_NOOP("Examples", "2-to-1 multiplexer"),
       QT_TRANSLATE_NOOP("Examples", "Select decides which input reaches the output: D0 when it is off, D1 when it is on."), multiplexer},
      {QT_TRANSLATE_NOOP("Examples", "Full adder"),
       QT_TRANSLATE_NOOP("Examples", "Adds three bits. Chain several of them to add larger numbers."), fullAdder},
      {QT_TRANSLATE_NOOP("Examples", "Set-reset latch"),
       QT_TRANSLATE_NOOP("Examples", "Remembers one bit. It starts unknown (X): press Set or Reset, let go, and Q keeps its value."), latch},
      {QT_TRANSLATE_NOOP("Examples", "Latch and flip-flop"),
       QT_TRANSLATE_NOOP("Examples", "Click D at different moments: the latch follows D while the clock is 1, the flip-flop only looks when the clock rises."), latchAndFlipFlop},
      {QT_TRANSLATE_NOOP("Examples", "3-bit counter"),
       QT_TRANSLATE_NOOP("Examples", "Press Reset first, because flip-flops start unknown (X). Then it counts from 0 to 7: add up the numbers of the lights that are on."), counter},
      {QT_TRANSLATE_NOOP("Examples", "4-bit shift register"),
       QT_TRANSLATE_NOOP("Examples", "Press Reset, then click Data: its value moves one place to the right with every clock."), shiftRegister},
      {QT_TRANSLATE_NOOP("Examples", "Shared bus"),
       QT_TRANSLATE_NOOP("Examples", "Two senders share one wire. With no sender it is Z; with both sending different values it is X."), bus},
  };
  return all;
}

} // namespace app
