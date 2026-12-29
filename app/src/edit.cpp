// SPDX-License-Identifier: GPL-3.0-or-later
#include "edit.h"

#include "analog/part_type.h"
#include "core/basic_components.h"
#include "io/wireless.h"
#include "symbols.h"

#include <QTransform>

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <map>
#include <utility>

namespace app::edit {
namespace {

using Kind = WireEnd::Kind;

Point rotated(Point p, int quarterTurns) {
  for (int i = 0; i < (quarterTurns & 3); ++i) p = {-p.y, p.x};
  return p;
}

int length(Point a, Point b) { return std::abs(a.x - b.x) + std::abs(a.y - b.y); }
bool onSegment(Point a, Point b, Point p) { return length(a, p) + length(p, b) == length(a, b); }
int sign(int v) { return (v > 0) - (v < 0); }
bool contains(const Ids &ids, ItemId id) { return ids.count(id) != 0; }

void setPath(io::Wire &wire, const Path &path) {
  const Path p = simplified(path);
  wire.bends.assign(p.begin() + 1, p.end() - 1);
}

// Moves the first point; the shape of the rest is kept as far as possible.
Path withFront(Path path, Point front) {
  if (path.front() == front) return path;
  const bool horizontal = path[0].y == path[1].y;
  if (path.size() == 2) {
    const Point end = path[1];
    if (path[0] == end || front == end) return {front, {front.x, end.y}, end};
    if (horizontal) {
      const int x = (front.x + end.x) / 2;
      return {front, {x, front.y}, {x, end.y}, end};
    }
    const int y = (front.y + end.y) / 2;
    return {front, {front.x, y}, {end.x, y}, end};
  }
  (horizontal ? path[1].y : path[1].x) = horizontal ? front.y : front.x;
  path[0] = front;
  return path;
}

Path withEnds(Path path, Point front, Point back) {
  const Point delta = front - path.front();
  if (back - path.back() == delta) {
    for (Point &p : path) p = p + delta;
    return path;
  }
  path = simplified(withFront(std::move(path), front));
  std::reverse(path.begin(), path.end());
  path = withFront(std::move(path), back);
  std::reverse(path.begin(), path.end());
  return path;
}

// Removes wires that lead nowhere and junctions that join less than three.
void tidy(Document &doc) {
  for (bool changed = true; changed;) {
    changed = false;
    std::erase_if(doc.wires, [](const auto &w) { return w.second.a == w.second.b; });
    std::map<ItemId, std::vector<ItemId>> wiresAt;
    for (const auto &[id, wire] : doc.wires)
      for (const WireEnd &end : {wire.a, wire.b})
        if (end.kind == Kind::Junction) wiresAt[end.item].push_back(id);

    for (auto it = doc.junctions.begin(); it != doc.junctions.end();) {
      const WireEnd self = WireEnd::ofJunction(it->first);
      const std::vector<ItemId> &wires = wiresAt[it->first];
      if (wires.size() >= 3) {
        ++it;
        continue;
      }
      if (wires.size() == 1) doc.wires.erase(wires[0]);
      if (wires.size() == 2) {
        io::Wire &first = doc.wires.at(wires[0]);
        const io::Wire second = doc.wires.at(wires[1]);
        Path path = wirePath(doc, first), rest = wirePath(doc, second);
        if (first.a == self) std::reverse(path.begin(), path.end());
        if (second.b == self) std::reverse(rest.begin(), rest.end());
        path.insert(path.end(), rest.begin(), rest.end());
        first.a = first.a == self ? first.b : first.a;
        first.b = second.a == self ? second.b : second.a;
        setPath(first, path);
        doc.wires.erase(wires[1]);
      }
      doc.junctions.erase(it);
      changed = true;
      break; // the lists of wires are out of date now
    }
  }
}

} // namespace

std::uint32_t pinCount(const io::Component &c) {
  const Symbol *symbol = findSymbol(c.type);
  return symbol ? static_cast<std::uint32_t>(symbol->pins(c.params).size()) : 0;
}

Point pinPosition(const io::Component &c, std::uint32_t pin) {
  return c.position + rotated(findSymbol(c.type)->pins(c.params).at(pin).position, c.rotation);
}

Point endPosition(const Document &doc, const WireEnd &end) {
  return end.kind == Kind::Junction ? doc.junctions.at(end.item).position
                                    : pinPosition(doc.components.at(end.item), end.pin);
}

Point endDirection(const Document &doc, const WireEnd &end) {
  if (end.kind == Kind::Junction) return {};
  const io::Component &c = doc.components.at(end.item);
  return rotated(findSymbol(c.type)->pins(c.params).at(end.pin).direction, c.rotation);
}

Path wirePath(const Document &doc, const io::Wire &wire) {
  Path path{endPosition(doc, wire.a)};
  path.insert(path.end(), wire.bends.begin(), wire.bends.end());
  path.push_back(endPosition(doc, wire.b));
  return path;
}

std::optional<std::size_t> segmentAt(const Path &path, Point p) {
  for (std::size_t i = 0; i + 1 < path.size(); ++i)
    if (onSegment(path[i], path[i + 1], p)) return i;
  return std::nullopt;
}

Path simplified(const Path &path) {
  Path out;
  for (const Point p : path) {
    if (!out.empty() && out.back() == p) continue;
    // Also removes a line that goes back over itself.
    while (out.size() >= 2 && ((out.back().x == p.x && out[out.size() - 2].x == p.x) ||
                               (out.back().y == p.y && out[out.size() - 2].y == p.y)))
      out.pop_back();
    if (out.empty() || out.back() != p) out.push_back(p);
  }
  if (out.size() == 1) out.push_back(out.front()); // both ends at one place
  return out;
}

namespace {

// The rectangle around a path. Most wires are nowhere near each other, and
// comparing the rectangles first saves nearly all of the work.
struct Box {
  int left, top, right, bottom;

  Box(Point a, Point b) : left(a.x), top(a.y), right(b.x), bottom(b.y) {
    if (left > right) std::swap(left, right);
    if (top > bottom) std::swap(top, bottom);
  }
  explicit Box(const Path &path) : left(path[0].x), top(path[0].y), right(left), bottom(top) {
    for (const Point p : path) {
      left = std::min(left, p.x), right = std::max(right, p.x);
      top = std::min(top, p.y), bottom = std::max(bottom, p.y);
    }
  }
  bool contains(Point p) const { return p.x >= left && p.x <= right && p.y >= top && p.y <= bottom; }
  bool meets(const Box &o) const { return o.left <= right && o.right >= left && o.top <= bottom && o.bottom >= top; }
};

struct WireLine {
  ItemId id;
  Path path;
  Box box;
};

// Everything a path should keep away from. An edit that gives many wires new
// paths makes this once, and tells it each path that changes.
struct Surroundings {
  std::vector<WireLine> wires = {}; // in the order of their ids
  std::vector<Point> pins = {};
  std::vector<QRectF> bodies = {};

  explicit Surroundings(const Document &doc) {
    std::map<ItemId, std::vector<Point>> pinsOf;
    for (const auto &[id, c] : doc.components) {
      const Symbol *symbol = findSymbol(c.type);
      std::vector<Point> &own = pinsOf[id];
      for (const PinShape &pin : symbol->pins(c.params)) own.push_back(c.position + rotated(pin.position, c.rotation));
      pins.insert(pins.end(), own.begin(), own.end());
      const QRectF body = QTransform().rotate(90 * c.rotation).mapRect(symbol->body(c.params));
      bodies.push_back(body.translated(c.position.x, c.position.y).adjusted(-0.3, -0.3, 0.3, 0.3));
    }
    const auto place = [&](const WireEnd &end) {
      return end.kind == Kind::Junction ? doc.junctions.at(end.item).position : pinsOf.at(end.item).at(end.pin);
    };
    for (const auto &[id, wire] : doc.wires) {
      Path path{place(wire.a)};
      path.insert(path.end(), wire.bends.begin(), wire.bends.end());
      path.push_back(place(wire.b));
      const Box box(path);
      wires.push_back({id, std::move(path), box});
    }
  }
  const Path &path(ItemId wire) { return find(wire).path; }
  void change(ItemId wire, Path path) {
    WireLine &line = find(wire);
    line.box = Box(path);
    line.path = std::move(path);
  }

private:
  WireLine &find(ItemId wire) {
    return *std::lower_bound(wires.begin(), wires.end(), wire, [](const WireLine &line, ItemId id) { return line.id < id; });
  }
};

struct Clash {
  int own = 0;     // with wires that meet the path at one of its ends
  int foreign = 0; // with everything else
  int cost() const { return 50 * foreign + 2 * own; }
};

// It stops when the cost reaches `enough`, because then nobody wants the path.
Clash findClashes(const Surroundings &around, const Path &path, ItemId exceptWire, int enough = std::numeric_limits<int>::max()) {
  const auto shared = [](int a1, int a2, int b1, int b2) {
    return std::max(0, std::min(std::max(a1, a2), std::max(b1, b2)) - std::max(std::min(a1, a2), std::min(b1, b2)));
  };
  const auto isEnd = [&path](Point p) { return p == path.front() || p == path.back(); };
  Clash result;
  const Box box(path);
  for (const auto &[id, other, otherBox] : around.wires) {
    if (id == exceptWire || !box.meets(otherBox)) continue;
    int count = 0;
    bool own = false;
    for (std::size_t k = 0; k + 1 < other.size(); ++k) {
      const Point c = other[k], d = other[k + 1];
      const Box part(c, d);
      if (!box.meets(part)) continue;
      own = own || onSegment(c, d, path.front()) || onSegment(c, d, path.back());
      for (std::size_t i = 0; i + 1 < path.size(); ++i) {
        const Point a = path[i], b = path[i + 1];
        if (!part.meets(Box(a, b))) continue;
        if (a.y == b.y && c.y == d.y && a.y == c.y) count += shared(a.x, b.x, c.x, d.x);
        if (a.x == b.x && c.x == d.x && a.x == c.x) count += shared(a.y, b.y, c.y, d.y);
        if (i > 0 && onSegment(c, d, a)) ++count; // a corner of the path
        if (!isEnd(c) && onSegment(a, b, c)) ++count;
        if (k + 2 == other.size() && !isEnd(d) && onSegment(a, b, d)) ++count;
      }
    }
    (own ? result.own : result.foreign) += count;
    if (result.cost() >= enough) return result;
  }
  for (const Point pin : around.pins)
    if (box.contains(pin) && !isEnd(pin))
      for (std::size_t i = 0; i + 1 < path.size(); ++i) result.foreign += onSegment(path[i], path[i + 1], pin);
  return result;
}

Path findRoute(const Surroundings &around, RouteEnd from, RouteEnd to, Point heading, ItemId exceptWire) {
  Path best;
  int bestCost = std::numeric_limits<int>::max();
  std::map<Path, int> seen; // what each path cost before its clashes were counted
  const auto consider = [&](const Path &path, int cost) {
    Point last = heading;
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
      const Point a = path[i], b = path[i + 1];
      const Point d{sign(b.x - a.x), sign(b.y - a.y)};
      if (d == Point{}) continue;
      cost += length(a, b);
      if (last.x * d.x + last.y * d.y < 0) cost += 1000; // turns back on itself
      else if (last != Point{} && last != d) cost += 3;
      last = d;
    }
    // The cheap part decides first: most shapes need no closer look.
    if (cost >= bestCost) return;
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
      const Point a = path[i], b = path[i + 1];
      if (a == b) continue;
      for (const QRectF &body : around.bodies)
        if (std::max(a.x, b.x) > body.left() && std::min(a.x, b.x) < body.right() &&
            std::max(a.y, b.y) > body.top() && std::min(a.y, b.y) < body.bottom())
          cost += 100;
    }
    if (cost >= bestCost) return;
    Path tidy = simplified(path);
    // Many shapes are the same path in the end, and it can only win if it is cheaper now.
    const auto [before, isNew] = seen.emplace(tidy, cost);
    if (!isNew) {
      if (cost >= before->second) return;
      before->second = cost;
    }
    cost += findClashes(around, tidy, exceptWire, bestCost - cost).cost();
    if (cost >= bestCost) return;
    bestCost = cost;
    best = std::move(tidy);
  };

  // Leave each end by one step, or by another distance if that avoids a clash.
  // Without a direction there is only one way.
  const auto leads = [](const RouteEnd &end) {
    return end.direction == Point{} ? std::vector<int>{0} : std::vector<int>{1, 2, 3, 0};
  };
  const auto leadCost = [](const RouteEnd &end, int lead) { return lead == 0 && end.direction != Point{} ? 10 : 0; };
  for (const int fromLead : leads(from))
    for (const int toLead : leads(to)) {
      const Point s{from.point.x + fromLead * from.direction.x, from.point.y + fromLead * from.direction.y};
      const Point t{to.point.x + toLead * to.direction.x, to.point.y + toLead * to.direction.y};
      const int extra = leadCost(from, fromLead) + leadCost(to, toLead);
      const auto shape = [&](Point p, Point q) { consider({from.point, s, p, q, t, to.point}, extra); };
      shape({t.x, s.y}, {t.x, s.y});
      shape({s.x, t.y}, {s.x, t.y});
      const auto throughX = [&](int x) { shape({x, s.y}, {x, t.y}); };
      const auto throughY = [&](int y) { shape({s.x, y}, {t.x, y}); };
      for (const int shift : {0, -1, 1, -2, 2, -4, 4}) {
        throughX((s.x + t.x) / 2 + shift);
        throughY((s.y + t.y) / 2 + shift);
      }
      throughX(std::min(s.x, t.x) - 3);
      throughX(std::max(s.x, t.x) + 3);
      for (const int away : {4, 6}) {
        throughY(std::min(s.y, t.y) - away);
        throughY(std::max(s.y, t.y) + away);
      }
    }
  return best;
}

// Restores the wires after `change` has moved some of their ends.
template <typename Change> void keepingWires(Document &doc, Change change) {
  std::map<ItemId, Path> oldPaths;
  for (const auto &[id, wire] : doc.wires) oldPaths.emplace(id, wirePath(doc, wire));
  change();
  Surroundings around(doc);
  for (auto &[id, wire] : doc.wires) {
    const Point a = around.path(id).front(), b = around.path(id).back();
    const Path &old = oldPaths.at(id);
    if (old.front() == a && old.back() == b) continue;
    Path path = simplified(withEnds(old, a, b));
    // Keep the shape unless it now seems connected to something else.
    if (a - old.front() != b - old.back())
      if (const int before = findClashes(around, path, id).foreign) {
        Path other = findRoute(around, routeEnd(doc, wire.a), routeEnd(doc, wire.b), {}, id);
        if (findClashes(around, other, id).foreign < before) path = std::move(other);
      }
    setPath(wire, path);
    around.change(id, std::move(path));
  }
}

} // namespace

int clashes(const Document &doc, const Path &path, ItemId exceptWire) {
  return findClashes(Surroundings(doc), path, exceptWire).foreign;
}

RouteEnd routeEnd(const Document &doc, const WireEnd &end) { return {endPosition(doc, end), endDirection(doc, end)}; }

Path route(const Document &doc, RouteEnd from, RouteEnd to, Point heading, ItemId exceptWire) {
  return findRoute(Surroundings(doc), from, to, heading, exceptWire);
}

std::vector<Point> branchPoints(const std::vector<Path> &paths) {
  std::set<Point> corners, branches;
  if (paths.size() < 2) return {};
  for (const Path &path : paths) corners.insert(path.begin(), path.end());
  for (const Point p : corners) {
    std::set<Point> directions;
    std::size_t ends = 0;
    for (const Path &path : paths) {
      ends += (path.front() == p) + (path.back() == p);
      for (std::size_t i = 0; i + 1 < path.size(); ++i)
        if (onSegment(path[i], path[i + 1], p))
          for (const Point end : {path[i], path[i + 1]})
            if (end != p) directions.insert({sign(end.x - p.x), sign(end.y - p.y)});
    }
    if (directions.size() >= (ends >= 2 ? 2U : 3U)) branches.insert(p);
  }
  return {branches.begin(), branches.end()};
}

bool connected(const Document &doc, const WireEnd &a, const WireEnd &b) {
  std::multimap<WireEnd, WireEnd> links;
  for (const auto &[id, wire] : doc.wires) {
    links.emplace(wire.a, wire.b);
    links.emplace(wire.b, wire.a);
  }
  std::set<WireEnd> seen{a};
  std::vector<WireEnd> todo{a};
  while (!todo.empty()) {
    const WireEnd end = todo.back();
    todo.pop_back();
    if (end == b) return true;
    const auto [first, last] = links.equal_range(end);
    for (auto it = first; it != last; ++it)
      if (seen.insert(it->second).second) todo.push_back(it->second);
  }
  return false;
}

ItemId addComponent(Document &doc, const std::string &type, Point position) {
  const ItemId id = doc.nextId++;
  doc.components[id] = {.type = type, .position = position, .rotation = 0, .params = {}};
  // Something to see before the user writes a pattern.
  if (type == "sequencer") doc.components[id].params.data = {1, 2, 4, 8, 16, 32, 64, 128};
  if (const analog::PartType *part = analog::findPartType(type)) {
    for (const analog::Parameter &p : part->parameters) doc.components[id].values.push_back(p.standard);
    if (part->startsOn) doc.components[id].params.initial = core::Logic::One;
    doc.components[id].texts = io::standardTexts(part->id);
    for (std::size_t i = 0; i < part->sliders(); ++i) doc.components[id].params.data.push_back(static_cast<std::uint8_t>(part->quantityOf(i).start));
  }
  return id;
}

void addWire(Document &doc, const WireEnd &a, const WireEnd &b, const Path &path) {
  if (a != b) {
    io::Wire wire{a, b, {}};
    setPath(wire, path);
    doc.wires[doc.nextId++] = std::move(wire);
  }
  tidy(doc);
}

WireEnd splitWire(Document &doc, ItemId id, Point at) {
  io::Wire &first = doc.wires.at(id);
  const Path path = wirePath(doc, first);
  if (at == path.front()) return first.a;
  if (at == path.back()) return first.b;
  const auto segment = segmentAt(path, at);
  if (!segment) return first.a;

  const ItemId junction = doc.nextId++;
  doc.junctions[junction] = {at};
  const auto cut = path.begin() + static_cast<std::ptrdiff_t>(*segment) + 1;
  Path head(path.begin(), cut), tail{at};
  head.push_back(at);
  tail.insert(tail.end(), cut, path.end());

  const WireEnd end = WireEnd::ofJunction(junction);
  io::Wire second{end, first.b, {}};
  setPath(second, tail);
  first.b = end;
  setPath(first, head);
  doc.wires[doc.nextId++] = std::move(second);
  return end;
}

void moveItems(Document &doc, const Ids &items, Point delta) {
  keepingWires(doc, [&] {
    for (auto &[id, c] : doc.components)
      if (contains(items, id)) c.position = c.position + delta;
    for (auto &[id, j] : doc.junctions)
      if (contains(items, id)) j.position = j.position + delta;
  });
}

void moveSegment(Document &doc, ItemId id, std::size_t segment, Point delta) {
  io::Wire &wire = doc.wires.at(id);
  Path path = wirePath(doc, wire);
  if (segment + 1 >= path.size()) return;
  const Point front = path.front(), back = path.back();
  (path[segment].y == path[segment + 1].y ? delta.x : delta.y) = 0;
  path[segment] = path[segment] + delta;
  path[segment + 1] = path[segment + 1] + delta;
  if (path.back() != back) path.push_back(back);
  if (path.front() != front) path.insert(path.begin(), front);
  setPath(wire, path);
}

void rotateItems(Document &doc, const Ids &items, int quarterTurns) {
  std::vector<Point> places;
  for (const auto &[id, c] : doc.components)
    if (contains(items, id)) places.push_back(c.position);
  if (places.empty()) return;
  const auto [minX, maxX] = std::minmax_element(places.begin(), places.end(), [](Point a, Point b) { return a.x < b.x; });
  const auto [minY, maxY] = std::minmax_element(places.begin(), places.end(), [](Point a, Point b) { return a.y < b.y; });
  const Point center{(minX->x + maxX->x) / 2, (minY->y + maxY->y) / 2};
  const auto turn = [&](Point p) { return center + rotated(p - center, quarterTurns); };

  for (auto &[id, c] : doc.components)
    if (contains(items, id)) {
      c.position = turn(c.position);
      c.rotation = (c.rotation + quarterTurns) & 3;
    }
  for (auto &[id, j] : doc.junctions)
    if (contains(items, id)) j.position = turn(j.position);
  Surroundings around(doc);
  for (auto &[id, wire] : doc.wires) {
    const bool a = contains(items, wire.a.item), b = contains(items, wire.b.item);
    if (!a && !b) continue;
    if (a && b)
      for (Point &p : wire.bends) p = turn(p);
    else
      setPath(wire, findRoute(around, routeEnd(doc, wire.a), routeEnd(doc, wire.b), {}, id));
    around.change(id, wirePath(doc, wire));
  }
}

void setLabel(Document &doc, ItemId component, const std::string &label) {
  if (const auto it = doc.components.find(component); it != doc.components.end()) it->second.label = label;
}

void setData(Document &doc, ItemId component, std::vector<std::uint8_t> data) {
  if (const auto it = doc.components.find(component); it != doc.components.end()) it->second.params.data = std::move(data);
}

void setValues(Document &doc, ItemId component, std::vector<double> values) {
  if (const auto it = doc.components.find(component); it != doc.components.end()) it->second.values = std::move(values);
}

void setInputs(Document &doc, const Ids &items, std::uint32_t inputs) {
  inputs = std::clamp(inputs, core::kMinGateInputs, core::kMaxGateInputs);
  for (const ItemId id : items) {
    const auto it = doc.components.find(id);
    if (it == doc.components.end() || !findSymbol(it->second.type)->variableInputs) continue;
    io::Component &c = it->second;
    const std::uint32_t before = c.params.inputs;
    const auto lost = [&](const WireEnd &e) {
      return e.kind == Kind::Pin && e.item == id && e.pin >= inputs && e.pin < before;
    };
    std::erase_if(doc.wires, [&](const auto &w) { return lost(w.second.a) || lost(w.second.b); });
    keepingWires(doc, [&] {
      c.params.inputs = inputs;
      for (auto &[wireId, wire] : doc.wires)
        for (WireEnd *e : {&wire.a, &wire.b}) // the output comes after the inputs
          if (e->kind == Kind::Pin && e->item == id && e->pin == before) e->pin = inputs;
    });
  }
  tidy(doc);
}

void removeItems(Document &doc, const Ids &items) {
  std::erase_if(doc.wires, [&](const auto &w) {
    return contains(items, w.first) || contains(items, w.second.a.item) || contains(items, w.second.b.item);
  });
  std::erase_if(doc.components, [&](const auto &c) { return contains(items, c.first); });
  tidy(doc);
}

void connectTouchingPins(Document &doc, const Ids &components) {
  std::multimap<Point, WireEnd> others;
  for (const auto &[id, c] : doc.components)
    if (!contains(components, id))
      for (std::uint32_t p = 0; p < pinCount(c); ++p) others.emplace(pinPosition(c, p), WireEnd::ofPin(id, p));
  for (const ItemId id : components) {
    const auto it = doc.components.find(id);
    if (it == doc.components.end()) continue;
    for (std::uint32_t p = 0; p < pinCount(it->second); ++p) {
      const Point at = pinPosition(it->second, p);
      const WireEnd pin = WireEnd::ofPin(id, p);
      const auto [first, last] = others.equal_range(at);
      for (auto other = first; other != last; ++other)
        if (!connected(doc, pin, other->second)) addWire(doc, pin, other->second, {at, at});
    }
  }
}

void repair(Document &doc) {
  Surroundings around(doc);
  for (auto &[id, wire] : doc.wires) {
    const Path path = around.path(id);
    bool straight = true;
    for (std::size_t i = 0; i + 1 < path.size(); ++i)
      straight = straight && (path[i].x == path[i + 1].x || path[i].y == path[i + 1].y);
    setPath(wire, straight ? path : findRoute(around, routeEnd(doc, wire.a), routeEnd(doc, wire.b), {}, id));
    around.change(id, wirePath(doc, wire));
  }
  tidy(doc);
}

Document extract(const Document &doc, const Ids &items) {
  Document part = doc;
  Ids rest;
  for (const auto &[id, c] : doc.components)
    if (!contains(items, id)) rest.insert(id);
  removeItems(part, rest);
  return part;
}

Ids insert(Document &doc, const Document &part, Point offset) {
  Ids added;
  std::map<ItemId, ItemId> renamed;
  const auto rename = [&](ItemId old) {
    added.insert(doc.nextId);
    return renamed[old] = doc.nextId++;
  };
  for (const auto &[id, c] : part.components) {
    io::Component copy = c;
    copy.position = copy.position + offset;
    doc.components[rename(id)] = copy;
  }
  for (const auto &[id, j] : part.junctions) doc.junctions[rename(id)] = {j.position + offset};
  for (const auto &[id, wire] : part.wires) {
    io::Wire copy = wire;
    copy.a.item = renamed.at(copy.a.item);
    copy.b.item = renamed.at(copy.b.item);
    for (Point &p : copy.bends) p = p + offset;
    doc.wires[rename(id)] = std::move(copy);
  }
  return added;
}

} // namespace app::edit
