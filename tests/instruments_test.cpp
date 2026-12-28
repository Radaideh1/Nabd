// SPDX-License-Identifier: GPL-3.0-or-later
#include "circuit.h"

#include "io/circuit.h"

#include <random>

using namespace test;

namespace {

std::string read(const Simulator &sim, const std::vector<NetId> &nets) {
  std::string text;
  for (const NetId net : nets) text += "01ZX"[static_cast<int>(sim.net(net))];
  return text;
}
std::string bits(unsigned number, int count) {
  std::string text;
  for (int i = 0; i < count; ++i) text += (number >> i & 1) != 0 ? '1' : '0';
  return text;
}
std::vector<NetId> nets(Circuit &c, int count) {
  std::vector<NetId> list;
  for (int i = 0; i < count; ++i) list.push_back(c.net());
  return list;
}

} // namespace

TEST_CASE("a pull-up or pull-down gives way to every output") {
  for (const Logic level : {L1, L0}) {
    Circuit c;
    const NetId net = c.net();
    const auto a = c.input(LZ);
    const auto enable = c.input(L0);
    c.add("tristate", {a.net, enable.net, net});
    c.add(level == L1 ? "pullup" : "pulldown", {net});
    const NetId copy = c.gate("buffer", {net});
    Simulator sim = c.simulator();
    settle(sim);
    CHECK(sim.net(net) == level);
    CHECK(sim.net(copy) == level);
    sim.setInput(enable.id, L1);
    for (const Logic v : {L0, L1}) {
      sim.setInput(a.id, v);
      settle(sim);
      CHECK(sim.net(net) == v);
      CHECK(sim.net(copy) == v);
    }
    sim.setInput(a.id, LX);
    settle(sim);
    CHECK(sim.net(net) == LX);
    sim.setInput(enable.id, L0);
    settle(sim);
    CHECK(sim.net(net) == level);
  }
  Circuit c; // up against down
  const NetId net = c.net();
  c.add("pullup", {net});
  c.add("pulldown", {net});
  Simulator sim = c.simulator();
  settle(sim);
  CHECK(sim.net(net) == LX);
}

TEST_CASE("open collector gates") {
  for (const auto &[open, plain] : {std::pair{"andoc", "and"}, {"nandoc", "nand"}, {"xoroc", "xor"}, {"xnoroc", "xnor"}})
    for (const Logic a : kAll)
      for (const Logic b : kAll) {
        Circuit c;
        const NetId x = c.input(a).net, y = c.input(b).net;
        const NetId q = c.gate(open, {x, y}), expected = c.gate(plain, {x, y});
        Simulator sim = c.simulator();
        settle(sim);
        CAPTURE(open, a, b);
        CHECK(sim.net(q) == (sim.net(expected) == L1 ? LZ : sim.net(expected)));
      }
  // Wired AND: the wire is 1 only if all outputs let go.
  Circuit c;
  const auto a = c.input(), b = c.input();
  const NetId wire = c.net();
  c.gateTo(wire, "notoc", {a.net});
  c.gateTo(wire, "notoc", {b.net});
  c.add("pullup", {wire});
  Simulator sim = c.simulator();
  for (unsigned n = 0; n < 4; ++n) {
    sim.setInput(a.id, fromBool((n & 1) != 0));
    sim.setInput(b.id, fromBool((n & 2) != 0));
    settle(sim);
    CHECK(sim.net(wire) == fromBool(n == 0)); // NOR
  }
}

TEST_CASE("De Morgan gates do the same as the usual ones") {
  for (const auto &[other, plain] : {std::pair{"anddm", "and"}, {"ordm", "or"}, {"nanddm", "nand"}, {"nordm", "nor"}})
    for (const Logic a : kAll)
      for (const Logic b : kAll) {
        Circuit c;
        const NetId x = c.input(a).net, y = c.input(b).net;
        const NetId q = c.gate(other, {x, y}), expected = c.gate(plain, {x, y});
        Simulator sim = c.simulator();
        settle(sim);
        CAPTURE(other, a, b);
        CHECK(sim.net(q) == sim.net(expected));
      }
  for (const Logic a : kAll) {
    Circuit c;
    const NetId x = c.input(a).net;
    const NetId q = c.gate("notdm", {x});
    const auto enable = c.input(L0);
    const NetId bus = c.net();
    c.add("tristaten", {x, enable.net, bus}); // enabled by 0
    Simulator sim = c.simulator();
    settle(sim);
    CHECK(sim.net(q) == invert(a));
    CHECK(sim.net(bus) == asInput(a));
    sim.setInput(enable.id, L1);
    settle(sim);
    CHECK(sim.net(bus) == LZ);
  }
}

TEST_CASE("key pad and pulser") {
  Circuit c;
  const std::vector<NetId> digit = nets(c, 4), pulse = nets(c, 2);
  const ComponentId key = c.add("hexkey", digit, {.data = {9}}), pulser = c.add("pulser", pulse);
  Simulator sim = c.simulator();
  settle(sim);
  CHECK(read(sim, digit) == bits(9, 4));
  for (const unsigned n : {0u, 15u, 6u}) {
    sim.setNumber(key, n);
    settle(sim);
    CHECK(read(sim, digit) == bits(n, 4));
  }
  CHECK(read(sim, pulse) == "01");
  const Tick start = sim.now();
  sim.setInput(pulser, L1); // and held
  sim.runUntil(start + 1, 1000);
  CHECK(read(sim, pulse) == "10");
  sim.runUntil(start + kPulseLength, 1000);
  CHECK(read(sim, pulse) == "10");
  sim.runUntil(start + kPulseLength + 1, 1000);
  CHECK(read(sim, pulse) == "01");
  sim.runUntil(start + 1000, 1000);
  CHECK(read(sim, pulse) == "01"); // only one
  sim.setInput(pulser, L0);
  sim.runUntil(start + 1010, 1000);
  CHECK(read(sim, pulse) == "01");
  sim.setInput(pulser, L1);
  sim.setInput(key, L1); // both ways to set a value are the same
  sim.runUntil(start + 1020, 1000);
  CHECK(read(sim, pulse) == "10");
  CHECK_THROWS_AS(c.add("hexkey", digit, {.data = {16}}), std::invalid_argument);
}

TEST_CASE("data sequencer") {
  for (const std::vector<std::uint8_t> &data : {std::vector<std::uint8_t>{0x01, 0x80, 0xFF}, {}, {7}}) {
    CAPTURE(data.size());
    Circuit c;
    const auto clock = c.input(), reset = c.input();
    const std::vector<NetId> q = nets(c, 8);
    std::vector<NetId> pins{clock.net, reset.net};
    pins.insert(pins.end(), q.begin(), q.end());
    c.add("sequencer", pins, {.data = data});
    Simulator sim = c.simulator();
    settle(sim);
    const auto expected = [&](std::size_t i) { return bits(data.empty() ? 0 : data[i % data.size()], 8); };
    for (std::size_t i = 0; i < 7; ++i) {
      CHECK(read(sim, q) == expected(i));
      sim.setInput(clock.id, L1);
      settle(sim);
      CHECK(read(sim, q) == expected(i + 1));
      sim.setInput(clock.id, L0);
      settle(sim);
      CHECK(read(sim, q) == expected(i + 1));
    }
    sim.setInput(reset.id, L1);
    settle(sim);
    CHECK(read(sim, q) == expected(0));
    sim.setInput(clock.id, L1); // reset is stronger
    settle(sim);
    CHECK(read(sim, q) == expected(0));
  }
}

TEST_CASE("ROM") {
  std::vector<std::uint8_t> data;
  for (unsigned i = 0; i < 20; ++i) data.push_back(static_cast<std::uint8_t>(i * 13 + 5));
  Circuit c;
  std::vector<Circuit::Input> in;
  std::vector<NetId> pins;
  for (int i = 0; i < 6; ++i) pins.push_back(in.emplace_back(c.input()).net);
  const std::vector<NetId> q = nets(c, 8);
  pins.insert(pins.end(), q.begin(), q.end());
  c.add("rom", pins, {.data = data});
  Simulator sim = c.simulator();
  const auto address = [&](unsigned n) {
    for (unsigned i = 0; i < 5; ++i) sim.setInput(in[i].id, fromBool((n >> i & 1) != 0));
    settle(sim);
  };
  for (unsigned n = 0; n < 32; ++n) {
    address(n);
    CHECK(read(sim, q) == bits(n < data.size() ? data[n] : 0, 8)); // the rest is 0
  }
  address(2); // 31 = 11111000 with the lowest bit first
  sim.setInput(in[0].id, LX); // or 3: 44 = 00110100
  settle(sim);
  CHECK(read(sim, q) == "XX11XX00");
  sim.setInput(in[5].id, L1);
  settle(sim);
  CHECK(read(sim, q) == "ZZZZZZZZ");
}

TEST_CASE("RAM") {
  Circuit c;
  std::vector<Circuit::Input> data, address;
  std::vector<NetId> pins;
  for (int i = 0; i < 8; ++i) pins.push_back(data.emplace_back(c.input(LZ)).net);
  for (int i = 0; i < 10; ++i) pins.push_back(address.emplace_back(c.input()).net);
  const std::vector<NetId> bus(pins.begin(), pins.begin() + 8);
  const auto select = c.input(L0), write = c.input(L1), output = c.input(L0);
  for (const auto &i : {select, write, output}) pins.push_back(i.net);
  c.add("ram", pins);
  Simulator sim = c.simulator();
  const auto at = [&](unsigned n) {
    for (unsigned i = 0; i < 10; ++i) sim.setInput(address[i].id, fromBool((n >> i & 1) != 0));
    settle(sim);
  };
  const auto put = [&](unsigned n, unsigned byte) {
    at(n);
    sim.setInput(write.id, L0);
    settle(sim);
    for (unsigned i = 0; i < 8; ++i) sim.setInput(data[i].id, fromBool((byte >> i & 1) != 0));
    settle(sim);
    sim.setInput(write.id, L1);
    settle(sim); // for a moment both drive the bus with the same value
    for (const auto &d : data) sim.setInput(d.id, LZ);
    settle(sim);
  };
  at(5);
  CHECK(read(sim, bus) == "XXXXXXXX"); // nobody knows what is in it
  std::map<unsigned, unsigned> model;
  std::mt19937 rng(3);
  for (int i = 0; i < 300; ++i) {
    const unsigned n = rng() % 1024;
    put(n, model[n] = rng() % 256);
  }
  int wrong = 0;
  for (const auto &[n, byte] : model) {
    at(n);
    wrong += read(sim, bus) != bits(byte, 8);
  }
  CHECK(wrong == 0);
  sim.setInput(output.id, L1);
  settle(sim);
  CHECK(read(sim, bus) == "ZZZZZZZZ");
  sim.setInput(output.id, L0);
  sim.setInput(select.id, L1);
  settle(sim);
  CHECK(read(sim, bus) == "ZZZZZZZZ");
  put(7, 0xFF); // not selected: nothing is written
  sim.setInput(select.id, L0);
  put(8, 0x0F);
  put(9, 0x0E);
  at(8);
  CHECK(read(sim, bus) == bits(0x0F, 8));
  sim.setInput(address[0].id, LX); // 8 or 9
  settle(sim);
  CHECK(read(sim, bus) == "X1110000");
}

TEST_CASE("outputs that can be Z may be wired together") {
  const auto joined = [](const std::vector<std::pair<std::string, std::uint32_t>> &ends) {
    io::Document doc;
    doc.junctions[1000] = {{5, 5}};
    for (const auto &[type, pin] : ends) {
      const io::ItemId id = doc.nextId++;
      doc.components[id] = {.type = type, .position = {0, 0}, .rotation = 0, .params = {}};
      doc.wires[100 + id] = {io::WireEnd::ofPin(id, pin), io::WireEnd::ofJunction(1000), {}};
    }
    const io::Circuit circuit = io::findCircuit(doc, registry());
    (void)io::buildNetlist(circuit, registry());
    return io::hasJoinedOutputs(circuit, registry());
  };
  const auto pinOf = [](std::string_view id, int number) {
    for (const Chip &chip : chips())
      if (chip.id == id) return std::pair{std::string(id), chip.pins[static_cast<std::size_t>(number) - 1].index};
    throw std::invalid_argument("no such chip");
  };
  CHECK_FALSE(joined({{"nandoc", 2}, {"notoc", 1}, {"pullup", 0}}));
  CHECK_FALSE(joined({{"switch", 0}, {"pullup", 0}}));       // a switch with a resistor
  CHECK(joined({{"nandoc", 2}, {"nand", 2}, {"pullup", 0}})); // one of them always drives
  CHECK_FALSE(joined({pinOf("74244", 18), pinOf("74374", 2), pinOf("7403", 3)}));
  CHECK_FALSE(joined({pinOf("74245", 2), pinOf("74245", 18), {"ram", 0}, {"rom", 6}}));
  CHECK(joined({pinOf("7400", 3), pinOf("7408", 3)}));
  CHECK_FALSE(joined({pinOf("74181", 14), pinOf("74181", 14)})); // only this one is open
  CHECK(joined({pinOf("74181", 9), pinOf("74181", 9)}));
}
