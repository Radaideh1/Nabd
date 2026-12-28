// SPDX-License-Identifier: GPL-3.0-or-later
#include "circuit.h"
#include "io/circuit.h"

#include <stdexcept>

using test::registry;
using io::WireEnd;

namespace {

// Two switches (1, 2), AND (3), LED (4). Junction 5 joins both switches to the
// first input of the gate; the second input is open.
io::Document example() {
  io::Document doc;
  doc.components[1] = {.type = "switch", .position = {0, 0}, .rotation = 0, .params = {}};
  doc.components[2] = {.type = "switch", .position = {0, 9}, .rotation = 0, .params = {}};
  doc.components[3] = {.type = "and", .position = {9, 0}, .rotation = 0, .params = {}};
  doc.components[4] = {.type = "led", .position = {20, 0}, .rotation = 0, .params = {}};
  doc.junctions[5] = {{4, 4}};
  doc.wires[6] = {WireEnd::ofPin(1, 0), WireEnd::ofJunction(5), {}};
  doc.wires[7] = {WireEnd::ofPin(2, 0), WireEnd::ofJunction(5), {}};
  doc.wires[8] = {WireEnd::ofJunction(5), WireEnd::ofPin(3, 0), {}};
  doc.wires[9] = {WireEnd::ofPin(3, 2), WireEnd::ofPin(4, 0), {}};
  doc.nextId = 10;
  return doc;
}

} // namespace

TEST_CASE("the circuit of a document has the drawn connections") {
  const io::Circuit c = io::findCircuit(example(), registry());
  constexpr std::uint32_t open = io::Circuit::kOpen;
  REQUIRE(c.parts.size() == 4);
  CHECK(c.netCount == 2);
  CHECK(c.parts[0].nets == std::vector<std::uint32_t>{0});
  CHECK(c.parts[1].nets == std::vector<std::uint32_t>{0});
  CHECK(c.parts[2].nets == std::vector<std::uint32_t>{0, open, 1});
  CHECK(c.parts[3].nets == std::vector<std::uint32_t>{1});
  CHECK(c.wireNets == std::map<io::ItemId, std::uint32_t>{{6, 0}, {7, 0}, {8, 0}, {9, 1}});
  CHECK(c.junctionNets.at(5) == 0);
  CHECK(c.partOf(3) == 2u);
  CHECK_FALSE(c.partOf(5));

  core::Simulator sim(io::buildNetlist(c, registry()));
  sim.setInput(core::ComponentId{0}, core::Logic::One);
  sim.settle(100);
  CHECK(sim.net(core::NetId{0}) == core::Logic::X); // the switches disagree
  sim.setInput(core::ComponentId{0}, core::Logic::Zero);
  sim.settle(100);
  CHECK(sim.net(core::NetId{1}) == core::Logic::Zero);
}

TEST_CASE("the circuit does not depend on how it is drawn") {
  const io::Circuit before = io::findCircuit(example(), registry());
  io::Document doc = example();
  doc.components[3].position = {50, 50};
  doc.components[3].rotation = 2;
  // The same connections without the junction, with other wires.
  doc.junctions.clear();
  doc.wires.clear();
  doc.wires[20] = {WireEnd::ofPin(4, 0), WireEnd::ofPin(3, 2), {{1, 1}}};
  doc.wires[21] = {WireEnd::ofPin(3, 0), WireEnd::ofPin(2, 0), {}};
  doc.wires[22] = {WireEnd::ofPin(2, 0), WireEnd::ofPin(1, 0), {}};
  CHECK(io::findCircuit(doc, registry()).parts == before.parts);

  doc.wires.erase(21);
  CHECK_FALSE(io::findCircuit(doc, registry()).parts == before.parts);
}

TEST_CASE("documents that make no sense are rejected") {
  io::Document doc = example();
  doc.components[1].type = "nothing";
  CHECK_THROWS_AS(io::findCircuit(doc, registry()), std::invalid_argument);
  doc = example();
  doc.wires[6].a.pin = 1;
  CHECK_THROWS_AS(io::findCircuit(doc, registry()), std::invalid_argument);
  doc = example();
  doc.junctions.clear();
  CHECK_THROWS_AS(io::findCircuit(doc, registry()), std::invalid_argument);
}

TEST_CASE("outputs that share a net are found") {
  // Joins the outputs of the given parts, then reports.
  const auto joined = [](const std::vector<std::string> &types) {
    io::Document doc;
    for (const std::string &type : types) {
      const io::ItemId id = doc.nextId++;
      doc.components[id] = {.type = type, .position = {0, 0}, .rotation = 0, .params = {}};
      const core::PinLayout pins = registry().get(type).pins({});
      const WireEnd end = WireEnd::ofPin(id, pins.outputs == 0 ? 0 : pins.inputs);
      doc.junctions[1000] = {{5, 5}};
      doc.wires[100 + id] = {end, WireEnd::ofJunction(1000), {}};
    }
    return io::hasJoinedOutputs(io::findCircuit(doc, registry()), registry());
  };
  CHECK_FALSE(joined({}));
  CHECK_FALSE(joined({"switch"}));
  CHECK_FALSE(joined({"led", "led"}));
  CHECK_FALSE(joined({"and", "led", "led"}));
  CHECK_FALSE(joined({"tristate", "tristate", "tristate", "led"}));
  CHECK(joined({"switch", "switch"}));
  CHECK(joined({"const0", "const0"})); // also while they agree
  CHECK(joined({"switch", "tristate"}));
  CHECK(joined({"tristate", "led", "switch"}));
  CHECK(joined({"led", "clock", "led", "xor"}));

  CHECK(io::hasJoinedOutputs(io::findCircuit(example(), registry()), registry()));
  io::Document doc = example();
  doc.wires.erase(7); // the second switch is alone again
  CHECK_FALSE(io::hasJoinedOutputs(io::findCircuit(doc, registry()), registry()));
}

TEST_CASE("analog parts are kept apart from the digital circuit") {
  io::Document doc = example();
  const io::Circuit before = io::findCircuit(doc, registry());
  CHECK(before.digitalNets == before.netCount);
  const io::ItemId first = 1000;
  doc.components[first] = {.type = "battery", .position = {90, 0}, .params = {}, .values = {9, 0}};
  doc.components[first + 1] = {.type = "resistor", .position = {99, 0}, .params = {}, .values = {1000}};
  doc.components[first + 2] = {.type = "contact", .position = {99, 9}, .params = {.initial = core::Logic::One}};
  doc.wires[first + 3] = {WireEnd::ofPin(first, 0), WireEnd::ofPin(first + 1, 0), {}};
  const io::Circuit c = io::findCircuit(doc, registry());
  CHECK(c.parts == before.parts);
  CHECK(c.digitalNets == before.netCount);
  CHECK(c.netCount == before.netCount + 1);
  CHECK(c.wireNets.at(first + 3) == before.netCount);
  REQUIRE(c.analogParts.size() == 3);
  CHECK(c.analogParts[0].nets == std::vector<std::uint32_t>{before.netCount, analog::Part::kOpen});
  CHECK(c.analogParts[1].values == std::vector<double>{1000});
  CHECK(c.analogParts[2].setting == 1);
  CHECK(c.analogPartOf(first + 1) == 1u);
  CHECK_FALSE(c.analogPartOf(first + 3));
  CHECK_FALSE(c.partOf(first));
  CHECK(c.sharedNets().empty());
  io::buildNetlist(c, registry());
  CHECK(io::hasJoinedOutputs(c, registry()) == io::hasJoinedOutputs(before, registry()));

  // A wire to a digital part.
  const io::ItemId digital = doc.components.begin()->first;
  doc.wires[first + 4] = {WireEnd::ofPin(first + 1, 1), WireEnd::ofPin(digital, 0), {}};
  const io::Circuit both = io::findCircuit(doc, registry());
  REQUIRE(both.sharedNets().size() == 1);
  CHECK(both.sharedNets()[0] == both.analogParts[1].nets[1]);

  // The two sorts of types never share a name.
  for (const analog::PartType &type : analog::partTypes()) CHECK_FALSE(registry().find(type.id));
}
