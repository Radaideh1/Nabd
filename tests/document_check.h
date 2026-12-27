// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "edit.h"

#include <map>
#include <string>

// The promises made in edit.h. Returns the first broken one.
inline std::string problem(const app::edit::Document &doc) {
  using namespace app::edit;
  std::map<ItemId, int> joined;
  for (const auto &[id, w] : doc.wires) {
    const std::string name = "wire " + std::to_string(id) + ": ";
    for (const WireEnd &e : {w.a, w.b}) {
      if (e.kind == WireEnd::Kind::Junction) {
        if (!doc.junctions.contains(e.item)) return name + "junction is missing";
        ++joined[e.item];
      } else if (!doc.components.contains(e.item) || e.pin >= pinCount(doc.components.at(e.item))) {
        return name + "pin is missing";
      }
    }
    if (w.a == w.b) return name + "both ends are the same";
    const Path path = wirePath(doc, w);
    for (std::size_t i = 0; i + 1 < path.size(); ++i)
      if (path[i].x != path[i + 1].x && path[i].y != path[i + 1].y) return name + "is not orthogonal";
    if (path != simplified(path)) return name + "has needless bends";
    if (id >= doc.nextId) return name + "id was not reserved";
  }
  for (const auto &[id, j] : doc.junctions)
    if (joined[id] < 3) return "junction " + std::to_string(id) + " joins less than three";
  return {};
}
