// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/chips.h"
#include "symbol_drawing.h"

#include <string>
#include <string_view>
#include <utility>

namespace app {
namespace {

using core::Params;
using io::Point;

// --- Chips, seen from above: pin 1 at the top left ---

template <std::size_t I> const core::Chip &chip() { return core::chips()[I]; }

template <std::size_t I> QRectF chipBody(const Params &) {
  const double half = static_cast<double>(chip<I>().pins.size()) / 2;
  return {-6, -half, 12, 2 * half};
}

Point chipPin(std::size_t place, std::size_t count) { // place 0 is pin 1
  const int side = static_cast<int>(count) / 2, i = static_cast<int>(place);
  return i < side ? Point{-7, 2 * i - (side - 1)} : Point{7, (side - 1) - 2 * (i - side)};
}

template <std::size_t I> std::vector<PinShape> chipPins(const Params &) {
  const auto package = chip<I>().pins;
  std::vector<PinShape> pins(package.size());
  for (std::size_t i = 0; i < package.size(); ++i) {
    const Point at = chipPin(i, package.size());
    pins[package[i].index] = {at, at.x < 0 ? kLeft : kRight};
  }
  return pins;
}

template <std::size_t I>
void drawChip(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  const QRectF body = chipBody<I>(p);
  g.setBrush(colors.fill);
  g.drawRect(body);
  g.drawArc(QRectF(-0.8, body.top() - 0.8, 1.6, 1.6), 180 * 16, 180 * 16); // the notch
  // The names turn with the chip, or they would not fit beside each other.
  const int turn = state.rotation >= 2 ? 2 : 0;
  const auto package = chip<I>().pins;
  for (std::size_t i = 0; i < package.size(); ++i) {
    const Point at = chipPin(i, package.size());
    const int out = at.x < 0 ? -1 : 1;
    line(g, at.x, at.y, at.x - out, at.y);
    drawText(g, std::to_string(i + 1).c_str(), QPointF(at.x - 0.45 * out, at.y - 0.65), turn, 7);
    const double width = 0.62 * static_cast<double>(std::string_view(package[i].name).size());
    drawText(g, package[i].name, QPointF(at.x - out * (1.4 + width / 2), at.y), turn, 11, package[i].activeLow);
  }
  drawText(g, chip<I>().id, {0, 0}, turn, 15);
}

template <std::size_t I> void chipIcon(QPainter &g, const SymbolColors &colors) {
  for (const double y : {-1.5, -0.5, 0.5, 1.5}) line(g, -3.3, y, 3.3, y);
  g.setBrush(colors.fill);
  g.drawRect(QRectF(-2.7, -2.2, 5.4, 4.4));
  g.drawArc(QRectF(-0.5, -2.7, 1, 1), 180 * 16, 180 * 16);
  drawText(g, chip<I>().id, {0, 0.2}, 0, std::string_view(chip<I>().id).size() > 4 ? 15 : 18);
}

struct ChipName {
  const char *type, *name, *keywords, *category;
};
constexpr const char *kGates = QT_TRANSLATE_NOOP("Symbols", "74 series: gates");
constexpr const char *kOpenGates = QT_TRANSLATE_NOOP("Symbols", "74 series: open-collector gates");
constexpr const char *kBuffers = QT_TRANSLATE_NOOP("Symbols", "74 series: buffers and bus drivers");
constexpr const char *kFlipFlops = QT_TRANSLATE_NOOP("Symbols", "74 series: flip-flops and latches");
constexpr const char *kRegisters = QT_TRANSLATE_NOOP("Symbols", "74 series: registers and shift registers");
constexpr const char *kCounters = QT_TRANSLATE_NOOP("Symbols", "74 series: counters");
constexpr const char *kMultiplexers = QT_TRANSLATE_NOOP("Symbols", "74 series: multiplexers");
constexpr const char *kDecoders = QT_TRANSLATE_NOOP("Symbols", "74 series: decoders and encoders");
constexpr const char *kArithmetic = QT_TRANSLATE_NOOP("Symbols", "74 series: arithmetic");
constexpr const char *kCmosGates = QT_TRANSLATE_NOOP("Symbols", "4000 series: gates and buffers");
constexpr const char *kCmosMemory = QT_TRANSLATE_NOOP("Symbols", "4000 series: flip-flops, latches and registers");
constexpr const char *kCmosCounters = QT_TRANSLATE_NOOP("Symbols", "4000 series: counters");
constexpr const char *kCmosSelectors = QT_TRANSLATE_NOOP("Symbols", "4000 series: selectors and decoders");
constexpr const char *kCmosArithmetic = QT_TRANSLATE_NOOP("Symbols", "4000 series: arithmetic");

// In palette order.
constexpr ChipName kChipNames[] = {
    {"7400", QT_TRANSLATE_NOOP("Symbols", "7400 quad NAND"), "gate", kGates},
    {"7402", QT_TRANSLATE_NOOP("Symbols", "7402 quad NOR"), "gate", kGates},
    {"7404", QT_TRANSLATE_NOOP("Symbols", "7404 hex inverter"), "gate not", kGates},
    {"7408", QT_TRANSLATE_NOOP("Symbols", "7408 quad AND"), "gate", kGates},
    {"7410", QT_TRANSLATE_NOOP("Symbols", "7410 triple NAND, 3 inputs"), "gate", kGates},
    {"7411", QT_TRANSLATE_NOOP("Symbols", "7411 triple AND, 3 inputs"), "gate", kGates},
    {"7413", QT_TRANSLATE_NOOP("Symbols", "7413 dual NAND, 4 inputs, Schmitt trigger"), "gate", kGates},
    {"7414", QT_TRANSLATE_NOOP("Symbols", "7414 hex inverter, Schmitt trigger"), "gate not", kGates},
    {"7420", QT_TRANSLATE_NOOP("Symbols", "7420 dual NAND, 4 inputs"), "gate", kGates},
    {"7421", QT_TRANSLATE_NOOP("Symbols", "7421 dual AND, 4 inputs"), "gate", kGates},
    {"7425", QT_TRANSLATE_NOOP("Symbols", "7425 dual NOR, 4 inputs, with strobe"), "gate", kGates},
    {"7427", QT_TRANSLATE_NOOP("Symbols", "7427 triple NOR, 3 inputs"), "gate", kGates},
    {"7428", QT_TRANSLATE_NOOP("Symbols", "7428 quad NOR, strong outputs"), "gate buffer driver", kGates},
    {"7430", QT_TRANSLATE_NOOP("Symbols", "7430 NAND, 8 inputs"), "gate", kGates},
    {"7432", QT_TRANSLATE_NOOP("Symbols", "7432 quad OR"), "gate", kGates},
    {"7437", QT_TRANSLATE_NOOP("Symbols", "7437 quad NAND, strong outputs"), "gate buffer driver", kGates},
    {"7440", QT_TRANSLATE_NOOP("Symbols", "7440 dual NAND, 4 inputs, strong outputs"), "gate buffer driver", kGates},
    {"7486", QT_TRANSLATE_NOOP("Symbols", "7486 quad XOR"), "gate exclusive", kGates},
    {"74133", QT_TRANSLATE_NOOP("Symbols", "74133 NAND, 13 inputs"), "gate", kGates},
    {"7401", QT_TRANSLATE_NOOP("Symbols", "7401 quad NAND, open collector"), "gate", kOpenGates},
    {"7403", QT_TRANSLATE_NOOP("Symbols", "7403 quad NAND, open collector"), "gate", kOpenGates},
    {"7405", QT_TRANSLATE_NOOP("Symbols", "7405 hex inverter, open collector"), "gate not", kOpenGates},
    {"7406", QT_TRANSLATE_NOOP("Symbols", "7406 hex inverter, open collector, 30 V"), "gate not driver", kOpenGates},
    {"7407", QT_TRANSLATE_NOOP("Symbols", "7407 hex buffer, open collector, 30 V"), "driver", kOpenGates},
    {"7409", QT_TRANSLATE_NOOP("Symbols", "7409 quad AND, open collector"), "gate", kOpenGates},
    {"7412", QT_TRANSLATE_NOOP("Symbols", "7412 triple NAND, 3 inputs, open collector"), "gate", kOpenGates},
    {"7415", QT_TRANSLATE_NOOP("Symbols", "7415 triple AND, 3 inputs, open collector"), "gate", kOpenGates},
    {"7416", QT_TRANSLATE_NOOP("Symbols", "7416 hex inverter, open collector, 15 V"), "gate not driver", kOpenGates},
    {"7417", QT_TRANSLATE_NOOP("Symbols", "7417 hex buffer, open collector, 15 V"), "driver", kOpenGates},
    {"7422", QT_TRANSLATE_NOOP("Symbols", "7422 dual NAND, 4 inputs, open collector"), "gate", kOpenGates},
    {"7426", QT_TRANSLATE_NOOP("Symbols", "7426 quad NAND, open collector, 15 V"), "gate", kOpenGates},
    {"7433", QT_TRANSLATE_NOOP("Symbols", "7433 quad NOR, open collector"), "gate", kOpenGates},
    {"7438", QT_TRANSLATE_NOOP("Symbols", "7438 quad NAND, open collector, strong"), "gate buffer driver", kOpenGates},
    {"74136", QT_TRANSLATE_NOOP("Symbols", "74136 quad XOR, open collector"), "gate exclusive", kOpenGates},
    {"74266", QT_TRANSLATE_NOOP("Symbols", "74266 quad XNOR, open collector"), "gate exclusive", kOpenGates},
    {"74125", QT_TRANSLATE_NOOP("Symbols", "74125 quad tri-state buffer"), "bus driver three", kBuffers},
    {"74126", QT_TRANSLATE_NOOP("Symbols", "74126 quad tri-state buffer, active-high enable"), "bus driver three", kBuffers},
    {"74240", QT_TRANSLATE_NOOP("Symbols", "74240 octal tri-state buffer, inverting"), "bus driver three 8-bit", kBuffers},
    {"74241", QT_TRANSLATE_NOOP("Symbols", "74241 octal tri-state buffer, two enables"), "bus driver three 8-bit", kBuffers},
    {"74242", QT_TRANSLATE_NOOP("Symbols", "74242 quad bus transceiver, inverting"), "bus driver three bidirectional", kBuffers},
    {"74243", QT_TRANSLATE_NOOP("Symbols", "74243 quad bus transceiver"), "bus driver three bidirectional", kBuffers},
    {"74244", QT_TRANSLATE_NOOP("Symbols", "74244 octal tri-state buffer"), "bus driver three 8-bit", kBuffers},
    {"74245", QT_TRANSLATE_NOOP("Symbols", "74245 octal bus transceiver"), "bus driver three bidirectional 8-bit", kBuffers},
    {"7473", QT_TRANSLATE_NOOP("Symbols", "7473 dual JK flip-flop with clear"), "memory clock", kFlipFlops},
    {"7474", QT_TRANSLATE_NOOP("Symbols", "7474 dual D flip-flop"), "memory clock", kFlipFlops},
    {"7475", QT_TRANSLATE_NOOP("Symbols", "7475 4-bit latch"), "memory quad d", kFlipFlops},
    {"7476", QT_TRANSLATE_NOOP("Symbols", "7476 dual JK flip-flop"), "memory clock", kFlipFlops},
    {"74107", QT_TRANSLATE_NOOP("Symbols", "74107 dual JK flip-flop with clear"), "memory clock", kFlipFlops},
    {"74109", QT_TRANSLATE_NOOP("Symbols", "74109 dual JK flip-flop, inverted K"), "memory clock", kFlipFlops},
    {"74112", QT_TRANSLATE_NOOP("Symbols", "74112 dual JK flip-flop"), "memory clock", kFlipFlops},
    {"74113", QT_TRANSLATE_NOOP("Symbols", "74113 dual JK flip-flop with preset"), "memory clock", kFlipFlops},
    {"74256", QT_TRANSLATE_NOOP("Symbols", "74256 dual 4-bit addressable latch"), "memory demultiplexer", kFlipFlops},
    {"74259", QT_TRANSLATE_NOOP("Symbols", "74259 8-bit addressable latch"), "memory demultiplexer", kFlipFlops},
    {"74375", QT_TRANSLATE_NOOP("Symbols", "74375 4-bit latch"), "memory quad d", kFlipFlops},
    {"7495", QT_TRANSLATE_NOOP("Symbols", "7495 4-bit shift register, two clocks"), "serial parallel", kRegisters},
    {"7496", QT_TRANSLATE_NOOP("Symbols", "7496 5-bit shift register"), "clock serial parallel", kRegisters},
    {"74164", QT_TRANSLATE_NOOP("Symbols", "74164 8-bit shift register"), "clock serial in parallel out", kRegisters},
    {"74165", QT_TRANSLATE_NOOP("Symbols", "74165 8-bit shift register, parallel in"), "clock serial out load", kRegisters},
    {"74166", QT_TRANSLATE_NOOP("Symbols", "74166 8-bit shift register, clocked load"), "clock serial out parallel in", kRegisters},
    {"74173", QT_TRANSLATE_NOOP("Symbols", "74173 4-bit register, tri-state"), "memory clock bus quad d flip-flop", kRegisters},
    {"74174", QT_TRANSLATE_NOOP("Symbols", "74174 6-bit register"), "memory clock hex d flip-flop", kRegisters},
    {"74175", QT_TRANSLATE_NOOP("Symbols", "74175 4-bit register with inverted outputs"), "memory clock quad d flip-flop", kRegisters},
    {"74194", QT_TRANSLATE_NOOP("Symbols", "74194 universal shift register"), "clock left right 4-bit bidirectional", kRegisters},
    {"74195", QT_TRANSLATE_NOOP("Symbols", "74195 4-bit shift register, JK input"), "clock serial parallel", kRegisters},
    {"74273", QT_TRANSLATE_NOOP("Symbols", "74273 8-bit register"), "memory clock octal d flip-flop", kRegisters},
    {"74298", QT_TRANSLATE_NOOP("Symbols", "74298 4-bit register with two inputs"), "memory clock multiplexer", kRegisters},
    {"74373", QT_TRANSLATE_NOOP("Symbols", "74373 8-bit latch, tri-state"), "memory octal bus", kRegisters},
    {"74374", QT_TRANSLATE_NOOP("Symbols", "74374 8-bit register, tri-state"), "memory clock octal bus d flip-flop", kRegisters},
    {"74377", QT_TRANSLATE_NOOP("Symbols", "74377 8-bit register with enable"), "memory clock octal d flip-flop", kRegisters},
    {"74378", QT_TRANSLATE_NOOP("Symbols", "74378 6-bit register with enable"), "memory clock hex d flip-flop", kRegisters},
    {"74595", QT_TRANSLATE_NOOP("Symbols", "74595 8-bit shift register with storage"), "clock serial in parallel out latch", kRegisters},
    {"7490", QT_TRANSLATE_NOOP("Symbols", "7490 decade counter, ripple"), "clock count bcd", kCounters},
    {"7492", QT_TRANSLATE_NOOP("Symbols", "7492 divide-by-12 counter, ripple"), "clock count", kCounters},
    {"7493", QT_TRANSLATE_NOOP("Symbols", "7493 4-bit counter, ripple"), "clock count binary", kCounters},
    {"74160", QT_TRANSLATE_NOOP("Symbols", "74160 decade counter"), "clock count bcd", kCounters},
    {"74161", QT_TRANSLATE_NOOP("Symbols", "74161 4-bit counter"), "clock count binary", kCounters},
    {"74162", QT_TRANSLATE_NOOP("Symbols", "74162 decade counter, clocked clear"), "clock count bcd synchronous reset", kCounters},
    {"74163", QT_TRANSLATE_NOOP("Symbols", "74163 4-bit counter, clocked clear"), "clock count binary synchronous reset", kCounters},
    {"74168", QT_TRANSLATE_NOOP("Symbols", "74168 decade up/down counter, clocked load"), "clock count bcd synchronous", kCounters},
    {"74169", QT_TRANSLATE_NOOP("Symbols", "74169 4-bit up/down counter, clocked load"), "clock count binary synchronous", kCounters},
    {"74190", QT_TRANSLATE_NOOP("Symbols", "74190 decade up/down counter"), "clock count bcd", kCounters},
    {"74191", QT_TRANSLATE_NOOP("Symbols", "74191 4-bit up/down counter"), "clock count binary", kCounters},
    {"74192", QT_TRANSLATE_NOOP("Symbols", "74192 decade up/down counter, two clocks"), "count bcd", kCounters},
    {"74193", QT_TRANSLATE_NOOP("Symbols", "74193 4-bit up/down counter, two clocks"), "count binary", kCounters},
    {"74197", QT_TRANSLATE_NOOP("Symbols", "74197 4-bit counter with load, ripple"), "clock count binary preset", kCounters},
    {"74290", QT_TRANSLATE_NOOP("Symbols", "74290 decade counter, ripple"), "clock count bcd", kCounters},
    {"74293", QT_TRANSLATE_NOOP("Symbols", "74293 4-bit counter, ripple"), "clock count binary", kCounters},
    {"74568", QT_TRANSLATE_NOOP("Symbols", "74568 decade up/down counter, tri-state"), "clock count bcd bus", kCounters},
    {"74569", QT_TRANSLATE_NOOP("Symbols", "74569 4-bit up/down counter, tri-state"), "clock count binary bus", kCounters},
    {"74151", QT_TRANSLATE_NOOP("Symbols", "74151 multiplexer 8 to 1"), "mux", kMultiplexers},
    {"74153", QT_TRANSLATE_NOOP("Symbols", "74153 dual multiplexer 4 to 1"), "mux", kMultiplexers},
    {"74157", QT_TRANSLATE_NOOP("Symbols", "74157 quad multiplexer 2 to 1"), "mux", kMultiplexers},
    {"74158", QT_TRANSLATE_NOOP("Symbols", "74158 quad multiplexer 2 to 1, inverting"), "mux", kMultiplexers},
    {"74251", QT_TRANSLATE_NOOP("Symbols", "74251 multiplexer 8 to 1, tri-state"), "mux bus", kMultiplexers},
    {"74253", QT_TRANSLATE_NOOP("Symbols", "74253 dual multiplexer 4 to 1, tri-state"), "mux bus", kMultiplexers},
    {"74257", QT_TRANSLATE_NOOP("Symbols", "74257 quad multiplexer 2 to 1, tri-state"), "mux bus", kMultiplexers},
    {"74258", QT_TRANSLATE_NOOP("Symbols", "74258 quad multiplexer 2 to 1, tri-state, inverting"), "mux bus", kMultiplexers},
    {"74352", QT_TRANSLATE_NOOP("Symbols", "74352 dual multiplexer 4 to 1, inverting"), "mux", kMultiplexers},
    {"74353", QT_TRANSLATE_NOOP("Symbols", "74353 dual multiplexer 4 to 1, tri-state, inverting"), "mux bus", kMultiplexers},
    {"7442", QT_TRANSLATE_NOOP("Symbols", "7442 decoder BCD to decimal"), "demultiplexer 4 to 10", kDecoders},
    {"7445", QT_TRANSLATE_NOOP("Symbols", "7445 decoder BCD to decimal, open collector"), "demultiplexer 4 to 10 driver", kDecoders},
    {"7447", QT_TRANSLATE_NOOP("Symbols", "7447 7-segment decoder, active low"), "display driver bcd common anode", kDecoders},
    {"7448", QT_TRANSLATE_NOOP("Symbols", "7448 7-segment decoder"), "display driver bcd common cathode", kDecoders},
    {"74138", QT_TRANSLATE_NOOP("Symbols", "74138 decoder 3 to 8"), "demultiplexer", kDecoders},
    {"74139", QT_TRANSLATE_NOOP("Symbols", "74139 dual decoder 2 to 4"), "demultiplexer", kDecoders},
    {"74147", QT_TRANSLATE_NOOP("Symbols", "74147 priority encoder 10 to 4"), "keyboard bcd", kDecoders},
    {"74148", QT_TRANSLATE_NOOP("Symbols", "74148 priority encoder 8 to 3"), "octal", kDecoders},
    {"74154", QT_TRANSLATE_NOOP("Symbols", "74154 decoder 4 to 16"), "demultiplexer", kDecoders},
    {"74155", QT_TRANSLATE_NOOP("Symbols", "74155 dual decoder 2 to 4, common address"), "demultiplexer 3 to 8", kDecoders},
    {"74247", QT_TRANSLATE_NOOP("Symbols", "74247 7-segment decoder, active low, tails"), "display driver bcd common anode", kDecoders},
    {"74248", QT_TRANSLATE_NOOP("Symbols", "74248 7-segment decoder, tails"), "display driver bcd common cathode", kDecoders},
    {"7483", QT_TRANSLATE_NOOP("Symbols", "7483 4-bit adder"), "sum carry", kArithmetic},
    {"7485", QT_TRANSLATE_NOOP("Symbols", "7485 4-bit comparator"), "magnitude compare greater equal less", kArithmetic},
    {"74181", QT_TRANSLATE_NOOP("Symbols", "74181 4-bit arithmetic logic unit"), "alu add subtract function", kArithmetic},
    {"74182", QT_TRANSLATE_NOOP("Symbols", "74182 carry look-ahead for four 74181"), "alu fast adder", kArithmetic},
    {"74280", QT_TRANSLATE_NOOP("Symbols", "74280 parity generator, 9 bits"), "odd even check xor", kArithmetic},
    {"74283", QT_TRANSLATE_NOOP("Symbols", "74283 4-bit adder"), "sum carry", kArithmetic},
    {"4000", QT_TRANSLATE_NOOP("Symbols", "4000 dual NOR, 3 inputs, and inverter"), "gate not", kCmosGates},
    {"4001", QT_TRANSLATE_NOOP("Symbols", "4001 quad NOR"), "gate", kCmosGates},
    {"4002", QT_TRANSLATE_NOOP("Symbols", "4002 dual NOR, 4 inputs"), "gate", kCmosGates},
    {"4011", QT_TRANSLATE_NOOP("Symbols", "4011 quad NAND"), "gate", kCmosGates},
    {"4012", QT_TRANSLATE_NOOP("Symbols", "4012 dual NAND, 4 inputs"), "gate", kCmosGates},
    {"4023", QT_TRANSLATE_NOOP("Symbols", "4023 triple NAND, 3 inputs"), "gate", kCmosGates},
    {"4025", QT_TRANSLATE_NOOP("Symbols", "4025 triple NOR, 3 inputs"), "gate", kCmosGates},
    {"4030", QT_TRANSLATE_NOOP("Symbols", "4030 quad XOR"), "gate exclusive", kCmosGates},
    {"4041", QT_TRANSLATE_NOOP("Symbols", "4041 quad buffer, true and complement"), "driver not", kCmosGates},
    {"4049", QT_TRANSLATE_NOOP("Symbols", "4049 hex inverting buffer"), "gate not driver", kCmosGates},
    {"4050", QT_TRANSLATE_NOOP("Symbols", "4050 hex buffer"), "driver", kCmosGates},
    {"4068", QT_TRANSLATE_NOOP("Symbols", "4068 NAND and AND, 8 inputs"), "gate", kCmosGates},
    {"4069", QT_TRANSLATE_NOOP("Symbols", "4069 hex inverter"), "gate not", kCmosGates},
    {"4070", QT_TRANSLATE_NOOP("Symbols", "4070 quad XOR"), "gate exclusive", kCmosGates},
    {"4071", QT_TRANSLATE_NOOP("Symbols", "4071 quad OR"), "gate", kCmosGates},
    {"4072", QT_TRANSLATE_NOOP("Symbols", "4072 dual OR, 4 inputs"), "gate", kCmosGates},
    {"4073", QT_TRANSLATE_NOOP("Symbols", "4073 triple AND, 3 inputs"), "gate", kCmosGates},
    {"4075", QT_TRANSLATE_NOOP("Symbols", "4075 triple OR, 3 inputs"), "gate", kCmosGates},
    {"4077", QT_TRANSLATE_NOOP("Symbols", "4077 quad XNOR"), "gate exclusive", kCmosGates},
    {"4078", QT_TRANSLATE_NOOP("Symbols", "4078 NOR and OR, 8 inputs"), "gate", kCmosGates},
    {"4081", QT_TRANSLATE_NOOP("Symbols", "4081 quad AND"), "gate", kCmosGates},
    {"4082", QT_TRANSLATE_NOOP("Symbols", "4082 dual AND, 4 inputs"), "gate", kCmosGates},
    {"4085", QT_TRANSLATE_NOOP("Symbols", "4085 dual AND-OR-invert"), "gate combined", kCmosGates},
    {"4086", QT_TRANSLATE_NOOP("Symbols", "4086 wide AND-OR-invert"), "gate combined", kCmosGates},
    {"4093", QT_TRANSLATE_NOOP("Symbols", "4093 quad NAND, Schmitt trigger"), "gate", kCmosGates},
    {"4104", QT_TRANSLATE_NOOP("Symbols", "4104 quad level shifter, tri-state"), "driver voltage", kCmosGates},
    {"4502", QT_TRANSLATE_NOOP("Symbols", "4502 hex inverting buffer, tri-state"), "gate not bus driver three", kCmosGates},
    {"4013", QT_TRANSLATE_NOOP("Symbols", "4013 dual D flip-flop"), "memory clock", kCmosMemory},
    {"4014", QT_TRANSLATE_NOOP("Symbols", "4014 8-bit shift register, clocked load"), "clock serial out parallel in", kCmosMemory},
    {"4015", QT_TRANSLATE_NOOP("Symbols", "4015 dual 4-bit shift register"), "clock serial in parallel out", kCmosMemory},
    {"4021", QT_TRANSLATE_NOOP("Symbols", "4021 8-bit shift register, direct load"), "clock serial out parallel in", kCmosMemory},
    {"4027", QT_TRANSLATE_NOOP("Symbols", "4027 dual JK flip-flop"), "memory clock", kCmosMemory},
    {"4031", QT_TRANSLATE_NOOP("Symbols", "4031 64-bit shift register"), "clock serial delay", kCmosMemory},
    {"4035", QT_TRANSLATE_NOOP("Symbols", "4035 4-bit shift register, JK input"), "clock serial parallel", kCmosMemory},
    {"4042", QT_TRANSLATE_NOOP("Symbols", "4042 4-bit latch"), "memory quad d", kCmosMemory},
    {"4043", QT_TRANSLATE_NOOP("Symbols", "4043 quad SR latch, active high"), "memory set reset nor tri-state", kCmosMemory},
    {"4044", QT_TRANSLATE_NOOP("Symbols", "4044 quad SR latch, active low"), "memory set reset nand tri-state", kCmosMemory},
    {"4076", QT_TRANSLATE_NOOP("Symbols", "4076 4-bit register, tri-state"), "memory clock bus quad d flip-flop", kCmosMemory},
    {"4094", QT_TRANSLATE_NOOP("Symbols", "4094 8-bit shift register with storage"), "clock serial in parallel out latch tri-state", kCmosMemory},
    {"4508", QT_TRANSLATE_NOOP("Symbols", "4508 dual 4-bit latch, tri-state"), "memory bus", kCmosMemory},
    {"4517", QT_TRANSLATE_NOOP("Symbols", "4517 dual 64-bit shift register"), "clock serial delay", kCmosMemory},
    {"4017", QT_TRANSLATE_NOOP("Symbols", "4017 decade counter, ten outputs"), "clock count ring johnson", kCmosCounters},
    {"4018", QT_TRANSLATE_NOOP("Symbols", "4018 divide-by-2 to 10 counter"), "clock count johnson preset", kCmosCounters},
    {"4020", QT_TRANSLATE_NOOP("Symbols", "4020 14-bit counter, ripple"), "clock count binary divider", kCmosCounters},
    {"4022", QT_TRANSLATE_NOOP("Symbols", "4022 octal counter, eight outputs"), "clock count ring johnson", kCmosCounters},
    {"4024", QT_TRANSLATE_NOOP("Symbols", "4024 7-bit counter, ripple"), "clock count binary divider", kCmosCounters},
    {"4029", QT_TRANSLATE_NOOP("Symbols", "4029 up/down counter, binary or decade"), "clock count bcd preset", kCmosCounters},
    {"4040", QT_TRANSLATE_NOOP("Symbols", "4040 12-bit counter, ripple"), "clock count binary divider", kCmosCounters},
    {"4510", QT_TRANSLATE_NOOP("Symbols", "4510 decade up/down counter"), "clock count bcd preset", kCmosCounters},
    {"4516", QT_TRANSLATE_NOOP("Symbols", "4516 4-bit up/down counter"), "clock count binary preset", kCmosCounters},
    {"4518", QT_TRANSLATE_NOOP("Symbols", "4518 dual decade counter"), "clock count bcd", kCmosCounters},
    {"4520", QT_TRANSLATE_NOOP("Symbols", "4520 dual 4-bit counter"), "clock count binary", kCmosCounters},
    {"4522", QT_TRANSLATE_NOOP("Symbols", "4522 decade down counter"), "clock count bcd divide preset", kCmosCounters},
    {"4526", QT_TRANSLATE_NOOP("Symbols", "4526 4-bit down counter"), "clock count binary divide preset", kCmosCounters},
    {"4019", QT_TRANSLATE_NOOP("Symbols", "4019 quad selector AND-OR"), "multiplexer mux", kCmosSelectors},
    {"4028", QT_TRANSLATE_NOOP("Symbols", "4028 decoder BCD to decimal"), "demultiplexer 4 to 10", kCmosSelectors},
    {"4511", QT_TRANSLATE_NOOP("Symbols", "4511 7-segment decoder with latch"), "display driver bcd common cathode", kCmosSelectors},
    {"4512", QT_TRANSLATE_NOOP("Symbols", "4512 multiplexer 8 to 1, tri-state"), "mux bus", kCmosSelectors},
    {"4514", QT_TRANSLATE_NOOP("Symbols", "4514 decoder 4 to 16 with latch"), "demultiplexer", kCmosSelectors},
    {"4515", QT_TRANSLATE_NOOP("Symbols", "4515 decoder 4 to 16 with latch, active low"), "demultiplexer", kCmosSelectors},
    {"4532", QT_TRANSLATE_NOOP("Symbols", "4532 priority encoder 8 to 3"), "octal", kCmosSelectors},
    {"4539", QT_TRANSLATE_NOOP("Symbols", "4539 dual multiplexer 4 to 1"), "mux", kCmosSelectors},
    {"4543", QT_TRANSLATE_NOOP("Symbols", "4543 7-segment decoder with latch, both polarities"), "display driver bcd lcd", kCmosSelectors},
    {"4555", QT_TRANSLATE_NOOP("Symbols", "4555 dual decoder 2 to 4"), "demultiplexer", kCmosSelectors},
    {"4556", QT_TRANSLATE_NOOP("Symbols", "4556 dual decoder 2 to 4, active low"), "demultiplexer", kCmosSelectors},
    {"4008", QT_TRANSLATE_NOOP("Symbols", "4008 4-bit adder"), "sum carry", kCmosArithmetic},
    {"4585", QT_TRANSLATE_NOOP("Symbols", "4585 4-bit comparator"), "magnitude compare greater equal less", kCmosArithmetic},
};

template <std::size_t... I> void addChips(std::vector<Symbol> &all, std::index_sequence<I...>) {
  // One entry for each core::chips(), in that order.
  const Symbol shapes[] = {{chip<I>().id, "", "", "", false, chipPins<I>, chipBody<I>, drawChip<I>, chipIcon<I>}...};
  for (const ChipName &entry : kChipNames)
    for (const Symbol &shape : shapes)
      if (std::string_view(shape.type) == entry.type) {
        Symbol symbol = shape;
        symbol.name = entry.name;
        symbol.keywords = entry.keywords;
        symbol.category = entry.category;
        all.push_back(symbol);
      }
}

} // namespace

void addChipSymbols(std::vector<Symbol> &all) { addChips(all, std::make_index_sequence<std::size(kChipNames)>()); }

} // namespace app
