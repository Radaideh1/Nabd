// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "io/document.h"

#include <optional>
#include <set>
#include <span>
#include <vector>

// Edits of a document, as plain functions without any user interface. After
// each of them every wire is horizontal or vertical in all parts, every wire
// end exists, and every junction joins at least three wire ends.
namespace app::edit {

using io::Document;
using io::ItemId;
using io::Point;
using io::WireEnd;
using Path = std::vector<Point>;
using Ids = std::set<ItemId>;

// --- Geometry ---
std::uint32_t pinCount(const io::Component &component);
Point pinPosition(const io::Component &component, std::uint32_t pin);
Point endPosition(const Document &doc, const WireEnd &end);
// Unit step that leads away from the pin; {0, 0} for a junction.
Point endDirection(const Document &doc, const WireEnd &end);
Path wirePath(const Document &doc, const io::Wire &wire);
// Number of the part (path[i] to path[i + 1]) that contains the point.
std::optional<std::size_t> segmentAt(const Path &path, Point p);
// How much the path seems connected to things it is not connected to: the
// length on top of other wires, plus corners that touch them, plus pins and
// junctions it runs over. Plain crossings do not count. Wires that meet the
// path at one of its ends are not counted either. Should be 0.
int clashes(const Document &doc, const Path &path, ItemId exceptWire = 0);

struct RouteEnd {
  Point point = {};
  Point direction = {}; // away from the pin, or {0, 0}
};
RouteEnd routeEnd(const Document &doc, const WireEnd &end);
// A short path with few corners that leaves both ends in their own direction
// and, where one of the simple shapes allows it, keeps off other wires and
// components. `heading` is the direction of a line that already arrives at
// `from`; the path does not turn back over it.
Path route(const Document &doc, RouteEnd from, RouteEnd to, Point heading = {}, ItemId exceptWire = 0);
// Drops repeated points and points in the middle of a straight line.
Path simplified(const Path &path);

// Places where lines of one net run in three or more directions. Wires meet
// end to end only at a pin or junction; a pin itself is one of the directions.
std::vector<Point> branchPoints(const std::vector<Path> &pathsOfNet);

// True when the two ends belong to the same net.
bool connected(const Document &doc, const WireEnd &a, const WireEnd &b);

// --- Edits ---
ItemId addComponent(Document &doc, const std::string &type, Point position);
// Joins two ends along the path. Does nothing when they are the same end.
void addWire(Document &doc, const WireEnd &a, const WireEnd &b, const Path &path);
// Returns an end at that point of the wire, with a new junction if needed.
// The caller must then connect a wire to it.
WireEnd splitWire(Document &doc, ItemId wire, Point at);
// Moves components and junctions; wires to other items are stretched.
void moveItems(Document &doc, const Ids &items, Point delta);
// Moves one part of a wire sideways.
void moveSegment(Document &doc, ItemId wire, std::size_t segment, Point delta);
void rotateItems(Document &doc, const Ids &items, int quarterTurns);
// Sets the number of inputs of those components that support it.
void setInputs(Document &doc, const Ids &items, std::uint32_t inputs);
void setLabel(Document &doc, ItemId component, const std::string &label);
void setData(Document &doc, ItemId component, std::vector<std::uint8_t> data);
void setValues(Document &doc, ItemId component, std::vector<double> values);
// Also removes the wires of removed components, and stubs left behind.
void removeItems(Document &doc, const Ids &items);
// Wires pins of the given components to other pins at the same place.
void connectTouchingPins(Document &doc, const Ids &components);

// Makes a document from a file keep the promises above: straightens wires that
// do not fit the symbols (any more) and tidies junctions. Changes nothing in a
// document that is already in order. All wire ends must exist.
void repair(Document &doc);

// The given components with all wiring between them.
Document extract(const Document &doc, const Ids &items);
// Inserts a copy with new ids and returns these.
Ids insert(Document &doc, const Document &part, Point offset);

} // namespace app::edit
