// SPDX-License-Identifier: GPL-3.0-or-later
#include "analog/solver.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <set>
#include <stdexcept>
#include <utility>

namespace analog {
namespace {

using Node = std::uint32_t;

class Groups {
public:
  explicit Groups(std::size_t size) : parent_(size) { std::iota(parent_.begin(), parent_.end(), Node{0}); }
  Node find(Node n) {
    while (parent_[n] != n) n = parent_[n] = parent_[parent_[n]];
    return n;
  }
  // False if they already were in one group.
  bool join(Node a, Node b) {
    a = find(a), b = find(b);
    if (a == b) return false;
    parent_[std::max(a, b)] = std::min(a, b);
    return true;
  }

private:
  std::vector<Node> parent_;
};

struct Element {
  enum class Kind : std::uint8_t { Resistor, Voltage, Current };
  static constexpr int kInner = -1;
  Kind kind;
  Node a, b;       // current is counted from a through the element to b
  double value;
  std::size_t part;
  int pinA, pinB;
  std::optional<double> current = {};
};

constexpr Node kGround = 0;

// Turns the parts into elements between nodes. Node 0 is ground, then come the
// nets, then open pins and inner nodes.
class Elements : public Builder {
public:
  Elements(std::span<const Part> parts, std::uint32_t netCount) : firstExtra(netCount + 1), nodeCount(firstExtra) {
    for (const Part &part : parts) {
      if (!part.type || part.values.size() != part.type->parameters.size() || part.nets.size() != part.type->pins)
        throw std::invalid_argument("an analog part does not fit its type");
      for (const double value : part.values)
        if (!std::isfinite(value)) throw std::invalid_argument("an analog value is not a number");
      std::vector<Node> &nodes = pins.emplace_back();
      for (const std::uint32_t net : part.nets) {
        if (net != Part::kOpen && net >= netCount) throw std::invalid_argument("an analog part is on a missing net");
        nodes.push_back(net == Part::kOpen ? nodeCount++ : net + 1);
      }
      current_ = nodes;
      joined.push_back(false);
      part.type->build(part, *this);
    }
  }

  std::uint32_t innerNode() override {
    current_.push_back(nodeCount++);
    return static_cast<std::uint32_t>(current_.size() - 1);
  }
  void resistor(std::uint32_t a, std::uint32_t b, double ohms) override { ohms == 0 ? join(a, b) : add(Element::Kind::Resistor, a, b, ohms); }
  void voltage(std::uint32_t plus, std::uint32_t minus, double volts) override { add(Element::Kind::Voltage, plus, minus, volts); }
  void current(std::uint32_t from, std::uint32_t to, double amperes) override {
    // With an open pin the source is not in use yet, which is no fault.
    if (isOpenPin(from) || isOpenPin(to)) return;
    add(Element::Kind::Current, from, to, amperes);
  }
  void join(std::uint32_t a, std::uint32_t b) override {
    joins.emplace_back(current_[a], current_[b]);
    joined.back() = true;
  }
  void ground(std::uint32_t a) override { joins.emplace_back(current_[a], kGround); }

  const Node firstExtra;
  Node nodeCount;
  std::vector<std::vector<Node>> pins; // for each part
  std::vector<bool> joined;            // parts whose current is not known
  std::vector<Element> list;
  std::vector<std::pair<Node, Node>> joins;

private:
  bool isPin(std::uint32_t end) const { return end < pins.back().size(); }
  bool isOpenPin(std::uint32_t end) const { return isPin(end) && current_[end] >= firstExtra; }
  void add(Element::Kind kind, std::uint32_t a, std::uint32_t b, double value) {
    const auto pin = [this](std::uint32_t end) { return isPin(end) ? static_cast<int>(end) : Element::kInner; };
    list.push_back({kind, current_[a], current_[b], value, pins.size() - 1, pin(a), pin(b)});
  }
  std::vector<Node> current_; // of the part being built
};

// Solves m * x = b with scaled partial pivoting. Empty if it has no single
// solution or the result does not satisfy the equations.
std::optional<std::vector<double>> solveLinear(std::vector<double> m, std::vector<double> b) {
  const std::size_t n = b.size();
  const std::vector<double> matrix = m, right = b;
  std::vector<double> scale(n);
  std::vector<std::size_t> row(n); // rows change places here only
  std::iota(row.begin(), row.end(), std::size_t{0});
  for (std::size_t r = 0; r < n; ++r) {
    for (std::size_t c = 0; c < n; ++c) scale[r] = std::max(scale[r], std::abs(m[r * n + c]));
    if (scale[r] == 0) return std::nullopt;
  }
  for (std::size_t k = 0; k < n; ++k) {
    std::size_t best = k;
    double bestSize = 0;
    for (std::size_t r = k; r < n; ++r)
      if (const double size = std::abs(m[row[r] * n + k]) / scale[row[r]]; size > bestSize) best = r, bestSize = size;
    if (bestSize == 0) return std::nullopt;
    std::swap(row[k], row[best]);
    const double *pivot = &m[row[k] * n];
    for (std::size_t r = k + 1; r < n; ++r) {
      double *line = &m[row[r] * n];
      if (line[k] == 0) continue; // most entries are 0
      const double factor = line[k] / pivot[k];
      for (std::size_t c = k + 1; c < n; ++c) line[c] -= factor * pivot[c];
      b[row[r]] -= factor * b[row[k]];
    }
  }
  std::vector<double> x(n);
  for (std::size_t k = n; k-- > 0;) {
    double sum = b[row[k]];
    for (std::size_t c = k + 1; c < n; ++c) sum -= m[row[k] * n + c] * x[c];
    x[k] = sum / m[row[k] * n + k];
  }
  // The rows are Kirchhoff's laws, so this is the check that they hold. Where
  // the true sum is 0, only the rounding of the largest numbers is left.
  double largest = 0;
  for (const double value : x) largest = std::max(largest, std::abs(value));
  for (std::size_t r = 0; r < n; ++r) {
    double sum = -right[r], size = std::abs(right[r]);
    for (std::size_t c = 0; c < n; ++c) {
      const double term = matrix[r * n + c] * x[c];
      sum += term;
      size += std::abs(term);
    }
    if (!(std::abs(sum) <= 1e-10 * size + 1e-14 * scale[r] * largest)) return std::nullopt; // also catches NaN
  }
  return x;
}

// The parts of the voltage elements that already lead from one node to the other.
std::vector<std::size_t> pathBetween(Node from, Node to, const std::vector<const Element *> &tree) {
  std::vector<std::pair<Node, const Element *>> reached{{from, nullptr}};
  std::vector<std::size_t> cameFrom{0};
  for (std::size_t i = 0; i < reached.size(); ++i) {
    if (reached[i].first == to) {
      std::vector<std::size_t> parts;
      for (; reached[i].second; i = cameFrom[i]) parts.push_back(reached[i].second->part);
      return parts;
    }
    for (const Element *e : tree) {
      if (e == reached[i].second || (e->a != reached[i].first && e->b != reached[i].first)) continue;
      reached.emplace_back(e->a == reached[i].first ? e->b : e->a, e);
      cameFrom.push_back(i);
    }
  }
  return {};
}

// Everything between places where only ground is shared.
struct Area {
  std::vector<Node> nodes;
  std::vector<Element *> elements;
  bool grounded = false;
  bool faulty = false;
};

} // namespace

Solution solve(std::span<const Part> parts, std::uint32_t netCount) {
  Elements elements(parts, netCount);
  const std::size_t nodeCount = elements.nodeCount;
  Solution solution;
  const auto fault = [&](Fault::Kind kind, std::vector<std::size_t> causes) {
    std::sort(causes.begin(), causes.end());
    causes.erase(std::unique(causes.begin(), causes.end()), causes.end());
    solution.faults.push_back({kind, std::move(causes)});
  };

  Groups wires(nodeCount);
  for (const auto &[a, b] : elements.joins) wires.join(a, b);
  const Node ground = wires.find(kGround);
  Groups areaOf(nodeCount); // joined by all elements, but not through ground
  std::vector<bool> used(nodeCount, false);
  for (Element &e : elements.list) {
    e.a = wires.find(e.a), e.b = wires.find(e.b);
    if (e.a == e.b) continue;
    used[e.a] = used[e.b] = true;
    if (e.a != ground && e.b != ground) areaOf.join(e.a, e.b);
  }

  std::vector<Area> areas;
  std::vector<std::size_t> areaIndex(nodeCount, 0);
  for (Node n = 0; n < nodeCount; ++n)
    if (used[n] && n != ground) {
      if (areaOf.find(n) == n) {
        areaIndex[n] = areas.size();
        areas.emplace_back();
      }
      areas[areaIndex[areaOf.find(n)]].nodes.push_back(n);
    }

  std::vector<std::optional<double>> voltage(nodeCount);
  voltage[ground] = 0;
  for (Element &e : elements.list) {
    if (e.a == e.b) {
      if (e.kind == Element::Kind::Voltage && e.value != 0) {
        fault(Fault::Kind::ShortCircuit, {e.part});
        if (e.a != ground && used[e.a]) areas[areaIndex[areaOf.find(e.a)]].faulty = true;
      } else {
        e.current = e.kind == Element::Kind::Current ? e.value : 0;
      }
      continue;
    }
    Area &area = areas[areaIndex[areaOf.find(e.a != ground ? e.a : e.b)]];
    area.elements.push_back(&e);
    area.grounded = area.grounded || e.a == ground || e.b == ground;
  }

  std::vector<std::size_t> column(nodeCount, 0);
  Groups fixed(nodeCount);   // joined by voltage elements
  Groups determined(nodeCount); // joined by all but current sources
  for (Area &area : areas) {
    std::vector<const Element *> tree;
    std::vector<std::size_t> sources;
    for (const Element *e : area.elements) {
      if (e->kind != Element::Kind::Current) determined.join(e->a, e->b);
      if (e->kind != Element::Kind::Resistor && e->value != 0) sources.push_back(e->part);
      if (e->kind != Element::Kind::Voltage) continue;
      if (fixed.join(e->a, e->b)) {
        tree.push_back(e);
        continue;
      }
      std::vector<std::size_t> loop = pathBetween(e->a, e->b, tree);
      loop.push_back(e->part);
      fault(Fault::Kind::ShortCircuit, std::move(loop));
      area.faulty = true;
    }
    if (area.faulty) continue;
    if (!area.grounded) {
      // Without a source or a closed loop, nothing is wrong yet.
      if (!sources.empty() && area.elements.size() >= area.nodes.size()) fault(Fault::Kind::MissingGround, sources);
      continue;
    }
    std::vector<std::size_t> stuck;
    const auto isLoose = [&](Node n) { return determined.find(n) != determined.find(ground); };
    for (const Element *e : area.elements)
      if (e->kind == Element::Kind::Current && (isLoose(e->a) || isLoose(e->b))) stuck.push_back(e->part);
    if (!stuck.empty()) {
      fault(Fault::Kind::NoCurrentPath, std::move(stuck));
      continue;
    }

    // One row for the currents at each node, one for each voltage element.
    std::size_t size = 0;
    for (const Node n : area.nodes) column[n] = size++;
    const std::size_t firstVoltage = size;
    for (const Element *e : area.elements) size += e->kind == Element::Kind::Voltage;
    std::vector<double> matrix(size * size), right(size);
    const auto add = [&](std::size_t row, Node n, double value) {
      if (n != ground) matrix[row * size + column[n]] += value;
    };
    std::size_t next = firstVoltage;
    for (const Element *e : area.elements) {
      switch (e->kind) {
      case Element::Kind::Resistor:
        for (const auto &[n, other] : {std::pair(e->a, e->b), std::pair(e->b, e->a)})
          if (n != ground) add(column[n], n, 1 / e->value), add(column[n], other, -1 / e->value);
        break;
      case Element::Kind::Voltage:
        if (e->a != ground) matrix[column[e->a] * size + next] += 1;
        if (e->b != ground) matrix[column[e->b] * size + next] -= 1;
        add(next, e->a, 1);
        add(next, e->b, -1);
        right[next++] = e->value;
        break;
      case Element::Kind::Current:
        if (e->a != ground) right[column[e->a]] -= e->value;
        if (e->b != ground) right[column[e->b]] += e->value;
        break;
      }
    }
    const auto x = solveLinear(std::move(matrix), std::move(right));
    if (!x) {
      std::vector<std::size_t> all;
      for (const Element *e : area.elements) all.push_back(e->part);
      fault(Fault::Kind::Unsolvable, std::move(all));
      continue;
    }
    for (const Node n : area.nodes) voltage[n] = (*x)[column[n]];
    next = firstVoltage;
    for (Element *e : area.elements)
      e->current = e->kind == Element::Kind::Voltage   ? (*x)[next++]
                   : e->kind == Element::Kind::Current ? e->value
                                                       : (*voltage[e->a] - *voltage[e->b]) / e->value;
  }

  for (std::uint32_t net = 0; net < netCount; ++net) solution.voltages.push_back(voltage[wires.find(net + 1)]);
  for (std::size_t p = 0; p < parts.size(); ++p) {
    PartResult &result = solution.parts.emplace_back();
    for (const Node n : elements.pins[p]) result.voltages.push_back(voltage[wires.find(n)]);
    if (!elements.joined[p]) result.currents.assign(elements.pins[p].size(), 0);
  }
  for (const Element &e : elements.list) {
    std::vector<double> &currents = solution.parts[e.part].currents;
    if (!e.current) currents.clear(), elements.joined[e.part] = true;
    if (elements.joined[e.part]) continue;
    if (e.pinA != Element::kInner) currents[static_cast<std::size_t>(e.pinA)] += *e.current;
    if (e.pinB != Element::kInner) currents[static_cast<std::size_t>(e.pinB)] -= *e.current;
  }
  return solution;
}

} // namespace analog
