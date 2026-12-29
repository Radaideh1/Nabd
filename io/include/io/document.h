// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/component_type.h"

#include <compare>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace io {

// Positions are whole grid steps; x grows to the right and y grows down.
struct Point {
  int x = 0;
  int y = 0;
  auto operator<=>(const Point &) const = default;
  friend Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
  friend Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
};

// Components, junctions and wires share one series of ids. 0 is never used.
using ItemId = std::uint32_t;

struct Component {
  std::string type = {}; // id in core::Registry or of an analog::PartType
  Point position = {};
  int rotation = 0; // quarter turns clockwise, 0 to 3
  core::Params params = {};
  std::string label = {}; // name given by the user, UTF-8
  // Analog parts: one for each analog::Parameter. Their switches use
  // params.initial, their sliders params.data with a number of percent.
  std::vector<double> values = {};
  // Boards: the program, and the file it comes from. The project keeps the text
  // too, so that it runs where the file is missing. UTF-8.
  std::string code = {};
  std::string codeFile = {}; // empty if there is none
  std::map<std::string, std::string> moreCode = {}; // its other files by their names, see isCodeName()
  // What it keeps without power, in bytes that only the part itself understands.
  std::vector<std::uint8_t> memory = {};
  // Parts of the network: names, passwords, topics and pages, see NetworkPart. UTF-8.
  std::map<std::string, std::string> texts = {};
  bool operator==(const Component &) const = default;
};

// A place where three or more wires meet.
struct Junction {
  Point position = {};
  bool operator==(const Junction &) const = default;
};

struct WireEnd {
  enum class Kind : std::uint8_t { Pin, Junction };
  Kind kind = Kind::Pin;
  ItemId item = 0;
  std::uint32_t pin = 0; // numbered as in core::PinLayout; 0 for a junction
  auto operator<=>(const WireEnd &) const = default;

  static WireEnd ofPin(ItemId component, std::uint32_t pin) { return {Kind::Pin, component, pin}; }
  static WireEnd ofJunction(ItemId junction) { return {Kind::Junction, junction, 0}; }
};

// The line runs from `a` through the bends to `b`, horizontal or vertical in
// every part. Wires connect only through their ends, never by crossing.
struct Wire {
  WireEnd a, b;
  std::vector<Point> bends = {};
  bool operator==(const Wire &) const = default;
};

// What the user draws and what a project file contains.
struct Document {
  std::map<ItemId, Component> components = {};
  std::map<ItemId, Junction> junctions = {};
  std::map<ItemId, Wire> wires = {};
  ItemId nextId = 1;
  bool operator==(const Document &) const = default;
};

} // namespace io
