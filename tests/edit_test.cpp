// SPDX-License-Identifier: GPL-3.0-or-later
#include "analog/part_type.h"
#include "core/components.h"
#include "document_check.h"
#include "edit.h"
#include "editor.h"
#include "io/circuit.h"
#include "io/project_file.h"
#include "symbols.h"

#include <catch2/catch_test_macros.hpp>

#include <random>
#include <string>

using namespace app;
using namespace app::edit;

namespace {

WireEnd pin(ItemId id, std::uint32_t p) { return WireEnd::ofPin(id, p); }

void wire(Document &doc, WireEnd a, WireEnd b) {
  addWire(doc, a, b, route(doc, routeEnd(doc, a), routeEnd(doc, b)));
}

// Connects a pin to the middle of an existing wire.
void branch(Document &doc, ItemId wireId, Point at, WireEnd to) {
  const WireEnd from = splitWire(doc, wireId, at);
  addWire(doc, from, to, route(doc, {at, {}}, routeEnd(doc, to)));
}

} // namespace

TEST_CASE("every component of the engine has a matching symbol", "[edit]") {
  core::Registry registry;
  core::registerComponents(registry);
  CHECK(symbols().size() == 396);
  for (const Symbol &s : symbols()) {
    CAPTURE(s.type);
    for (std::uint32_t inputs = 2; inputs <= (s.variableInputs ? 8u : 2u); ++inputs) {
      const core::Params params{.inputs = inputs};
      const auto pins = s.pins(params);
      REQUIRE(pins.size() == io::pinCount({.type = s.type, .params = params}, registry));
      for (std::size_t a = 0; a < pins.size(); ++a)
        for (std::size_t b = 0; b < a; ++b) CHECK(pins[a].position != pins[b].position);
    }
  }
}

TEST_CASE("every analog part has a symbol and usable values", "[edit]") {
  Document doc;
  core::Registry registry;
  core::registerComponents(registry);
  for (const analog::PartType &type : analog::partTypes()) {
    CAPTURE(type.id);
    REQUIRE(findSymbol(std::string(type.id)));
    const ItemId id = addComponent(doc, std::string(type.id), {0, 0});
    CHECK(doc.components.at(id).values.size() == type.parameters.size());
    CHECK((findSymbol(std::string(type.id))->numberAt != nullptr) == (type.setting == analog::Setting::Slider || type.setting == analog::Setting::Keys));
  }
  CHECK((io::fromJson(io::toJson(doc), registry) == doc));
}

TEST_CASE("moving a component keeps its wires connected", "[edit]") {
  Document doc;
  const ItemId a = addComponent(doc, "switch", {0, 0}), b = addComponent(doc, "led", {20, 0});
  wire(doc, pin(a, 0), pin(b, 0));
  const ItemId id = doc.wires.begin()->first;
  CHECK(doc.wires.at(id).bends.empty());
  for (const Point delta : {Point{0, 5}, Point{-30, 3}, Point{4, -8}, Point{26, 0}}) {
    moveItems(doc, {b}, delta);
    CHECK(problem(doc) == "");
    CHECK(wirePath(doc, doc.wires.at(id)).back() == pinPosition(doc.components.at(b), 0));
    CHECK(connected(doc, pin(a, 0), pin(b, 0)));
  }
  // Moving both ends moves the wire as it is.
  moveItems(doc, {b}, {0, 7});
  const Path before = wirePath(doc, doc.wires.at(id));
  moveItems(doc, {a, b}, {3, 4});
  const Path after = wirePath(doc, doc.wires.at(id));
  REQUIRE(after.size() == before.size());
  for (std::size_t i = 0; i < before.size(); ++i) CHECK(after[i] == before[i] + Point{3, 4});
}

TEST_CASE("a branch makes a junction, and deleting it heals the wire", "[edit]") {
  Document doc;
  const ItemId a = addComponent(doc, "switch", {0, 0}), b = addComponent(doc, "led", {20, 0}),
               c = addComponent(doc, "led", {20, 10});
  wire(doc, pin(a, 0), pin(b, 0));
  const Document straight = doc;
  branch(doc, doc.wires.begin()->first, {10, 0}, pin(c, 0));
  CHECK(problem(doc) == "");
  CHECK(doc.junctions.size() == 1);
  CHECK(doc.wires.size() == 3);
  CHECK(connected(doc, pin(b, 0), pin(c, 0)));

  removeItems(doc, {c});
  CHECK(problem(doc) == "");
  CHECK(doc.junctions.empty());
  REQUIRE(doc.wires.size() == 1);
  CHECK(connected(doc, pin(a, 0), pin(b, 0)));
  CHECK(wirePath(doc, doc.wires.begin()->second).size() == 2);
}

TEST_CASE("crossing wires are not connected", "[edit]") {
  Document doc;
  const ItemId a = addComponent(doc, "switch", {0, 0}), b = addComponent(doc, "led", {20, 0});
  const ItemId c = addComponent(doc, "switch", {10, -10}), d = addComponent(doc, "led", {10, 10});
  rotateItems(doc, {c}, 1);
  rotateItems(doc, {d}, 1);
  wire(doc, pin(a, 0), pin(b, 0));
  wire(doc, pin(c, 0), pin(d, 0));
  CHECK(connected(doc, pin(a, 0), pin(b, 0)));
  CHECK(connected(doc, pin(c, 0), pin(d, 0)));
  CHECK_FALSE(connected(doc, pin(a, 0), pin(c, 0)));
}

TEST_CASE("automatic paths do not lie on other wires or cross components", "[edit]") {
  Document doc;
  const ItemId a = addComponent(doc, "switch", {0, 0}), b = addComponent(doc, "led", {30, 0});
  wire(doc, pin(a, 0), pin(b, 0));
  CHECK(clashes(doc, {{5, -5}, {5, 5}}) == 0);           // crossing is fine
  CHECK(clashes(doc, {{5, -5}, {5, 0}, {9, 0}, {9, 5}}) == 6); // 4 steps and 2 corners on the wire
  CHECK(clashes(doc, {{2, -5}, {2, 5}}) == 2);           // over a pin and the end of the wire there
  CHECK(clashes(doc, {{5, 0}, {5, 5}}) == 0);            // starts on the wire: a branch

  // Pulled down to the level of the first wire, the second one gets out of it.
  const ItemId c = addComponent(doc, "switch", {8, -10}), d = addComponent(doc, "led", {20, -10});
  wire(doc, pin(c, 0), pin(d, 0));
  const ItemId second = doc.wires.rbegin()->first;
  moveItems(doc, {d}, {0, 14});
  moveSegment(doc, second, 1, {3, 0});
  moveItems(doc, {c}, {0, 6});
  CHECK(problem(doc) == "");
  CHECK(clashes(doc, wirePath(doc, doc.wires.at(second)), second) == 0);

  // A gate stands in the straight way between two pins.
  Document blocked;
  const ItemId from = addComponent(blocked, "switch", {0, 0}), to = addComponent(blocked, "led", {30, 0});
  addComponent(blocked, "not", {15, 0});
  wire(blocked, pin(from, 0), pin(to, 0));
  CHECK_FALSE(segmentAt(wirePath(blocked, blocked.wires.begin()->second), {15, 0}));
}

TEST_CASE("pins that touch become connected and stay so when pulled apart", "[edit]") {
  Document doc;
  const ItemId a = addComponent(doc, "switch", {0, 0}), b = addComponent(doc, "led", {4, 0});
  REQUIRE(pinPosition(doc.components.at(a), 0) == pinPosition(doc.components.at(b), 0));
  connectTouchingPins(doc, {b});
  connectTouchingPins(doc, {b}); // only once
  CHECK(doc.wires.size() == 1);
  moveItems(doc, {b}, {10, 6});
  CHECK(problem(doc) == "");
  CHECK(connected(doc, pin(a, 0), pin(b, 0)));
}

TEST_CASE("changing the number of inputs keeps the other wires", "[edit]") {
  Document doc;
  const ItemId s = addComponent(doc, "switch", {0, 0}), g = addComponent(doc, "and", {15, 0}),
               led = addComponent(doc, "led", {30, 0});
  wire(doc, pin(s, 0), pin(g, 0));
  wire(doc, pin(g, 2), pin(led, 0));
  setInputs(doc, {g, s}, 4);
  CHECK(problem(doc) == "");
  CHECK(connected(doc, pin(s, 0), pin(g, 0)));
  CHECK(connected(doc, pin(g, 4), pin(led, 0)));
  wire(doc, pin(s, 0), pin(g, 3));
  setInputs(doc, {g}, 3);
  CHECK(problem(doc) == "");
  CHECK(doc.wires.size() == 2); // only the wire on the lost input is gone
  CHECK(connected(doc, pin(g, 3), pin(led, 0)));
  setInputs(doc, {g}, 100);
  CHECK(doc.components.at(g).params.inputs == 8);
}

TEST_CASE("a copy contains the wiring between the copied components", "[edit]") {
  Document doc;
  const ItemId a = addComponent(doc, "switch", {0, 0}), b = addComponent(doc, "led", {20, 0}),
               c = addComponent(doc, "led", {20, 10});
  wire(doc, pin(a, 0), pin(b, 0));
  branch(doc, doc.wires.begin()->first, {10, 0}, pin(c, 0));

  const Document part = extract(doc, {a, c});
  CHECK(problem(part) == "");
  CHECK(part.components.size() == 2);
  CHECK(connected(part, pin(a, 0), pin(c, 0)));

  const std::size_t wires = doc.wires.size();
  const Ids added = insert(doc, part, {5, 5});
  CHECK(problem(doc) == "");
  CHECK(added.size() == 3);
  CHECK(doc.wires.size() == wires + 1);
}

// Random edits keep every promise of edit.h, and all of them can be undone.
static void checkRandomEdits(std::uint32_t firstSeed) {
  for (std::uint32_t seed = firstSeed; seed < firstSeed + 5; ++seed) {
    std::mt19937 rng(seed);
    const auto pick = [&rng](std::size_t n) { return static_cast<int>(rng() % n); };
    Editor editor;
    std::vector<Document> history{editor.document()};
    for (int step = 0; step < 120; ++step) {
      Document doc = editor.document();
      std::vector<ItemId> all, wires, withPins; // parts of the network have no pins
      for (const auto &[id, c] : doc.components) {
        all.push_back(id);
        if (pinCount(c) > 0) withPins.push_back(id);
      }
      for (const auto &[id, w] : doc.wires) wires.push_back(id);
      Ids some;
      for (const ItemId id : all)
        if (pick(4) == 0) some.insert(id);
      for (const auto &[id, j] : doc.junctions)
        if (pick(4) == 0) some.insert(id);
      const Point delta{pick(21) - 10, pick(21) - 10};
      const auto anyPin = [&] {
        const ItemId id = withPins[static_cast<std::size_t>(pick(withPins.size()))];
        return pin(id, static_cast<std::uint32_t>(pick(pinCount(doc.components.at(id)))));
      };

      const int action = pick(12);
      if (all.size() < 3 || withPins.empty() || action == 0) {
        const Symbol &s = symbols()[static_cast<std::size_t>(pick(symbols().size()))];
        connectTouchingPins(doc, {addComponent(doc, s.type, {pick(60), pick(40)})});
      } else if (action <= 3) {
        wire(doc, anyPin(), anyPin());
      } else if (action <= 5 && !wires.empty()) {
        const ItemId w = wires[static_cast<std::size_t>(pick(wires.size()))];
        const Path path = wirePath(doc, doc.wires.at(w));
        const std::size_t i = static_cast<std::size_t>(pick(path.size() - 1));
        branch(doc, w, {(path[i].x + path[i + 1].x) / 2, (path[i].y + path[i + 1].y) / 2}, anyPin());
      } else if (action == 6 && !wires.empty()) {
        moveSegment(doc, wires[static_cast<std::size_t>(pick(wires.size()))], static_cast<std::size_t>(pick(3)), delta);
      } else if (action == 7) {
        rotateItems(doc, some, 1 + pick(3));
      } else if (action == 8) {
        setInputs(doc, some, static_cast<std::uint32_t>(2 + pick(7)));
      } else if (action == 9 && all.size() < 30) {
        insert(doc, extract(doc, some), delta);
      } else if (action == 10 && pick(3) == 0) {
        if (!wires.empty()) some.insert(wires[0]);
        removeItems(doc, some);
      } else {
        moveItems(doc, some, delta);
        connectTouchingPins(doc, some);
      }
      CAPTURE(seed, step, action);
      REQUIRE(problem(doc) == "");

      const int before = editor.undoStack().count();
      editor.apply("edit", doc);
      if (editor.undoStack().count() != before) history.push_back(editor.document());
    }
    CAPTURE(seed);
    REQUIRE(history.size() > 60);
    for (std::size_t i = history.size() - 1; i > 0; --i) {
      editor.undoStack().undo();
      REQUIRE((editor.document() == history[i - 1]));
    }
    CHECK_FALSE(editor.undoStack().canUndo());
    for (std::size_t i = 1; i < history.size(); ++i) {
      editor.undoStack().redo();
      REQUIRE((editor.document() == history[i]));
    }
  }
}

// Eight parts, so that ctest can run them side by side.
TEST_CASE("random edits, part 1", "[random1]") { checkRandomEdits(0); }
TEST_CASE("random edits, part 2", "[random2]") { checkRandomEdits(5); }
TEST_CASE("random edits, part 3", "[random3]") { checkRandomEdits(10); }
TEST_CASE("random edits, part 4", "[random4]") { checkRandomEdits(15); }
TEST_CASE("random edits, part 5", "[random5]") { checkRandomEdits(20); }
TEST_CASE("random edits, part 6", "[random6]") { checkRandomEdits(25); }
TEST_CASE("random edits, part 7", "[random7]") { checkRandomEdits(30); }
TEST_CASE("random edits, part 8", "[random8]") { checkRandomEdits(35); }

TEST_CASE("lines of one net get a dot where they branch", "[edit]") {
  CHECK(branchPoints({{{0, 0}, {10, 0}}, {{0, 0}, {4, 0}, {4, 5}}}) == std::vector<Point>{{4, 0}});
  // Two wires that leave one pin in different directions; the pin is the third.
  CHECK(branchPoints({{{0, 0}, {10, 0}}, {{10, 0}, {10, 5}}}) == std::vector<Point>{{10, 0}});
  CHECK(branchPoints({{{0, 0}, {10, 0}}, {{0, 0}, {10, 0}}}).empty()); // on top of each other
  CHECK(branchPoints({{{0, 0}, {10, 0}, {10, 5}}, {{20, 0}, {30, 0}}}).empty()); // just a corner
  CHECK(branchPoints({{{0, 0}, {10, 0}}}).empty());
}
