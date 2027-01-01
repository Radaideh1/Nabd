// SPDX-License-Identifier: GPL-3.0-or-later
#include "analog/solver.h"

#include "channel_curve.h"
#include "diode_curve.h"
#include "linear.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <tuple>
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
  enum class Kind : std::uint8_t { Resistor, Voltage, Wave, Capacitor, Inductor, Diode, Channel, Transfer, Current };
  static constexpr int kInner = -1;
  static constexpr Node kNoNode = 0xFFFFFFFFu;
  Kind kind;
  Node a, b; // current is counted from a through the element to b
  double value;
  std::size_t part;
  int pinA, pinB;
  Wave wave = {};
  std::int64_t half = 0; // of a square wave: number of the half period
  std::size_t store = 0; // of capacitors and inductors: index of the charge or current
  // Of diodes and channels. Their current can also use a third node: this much
  // of it goes into the element at a, b and c.
  double shareA = 1, shareB = -1, shareC = 0;
  Node c = kNoNode;
  int pinC = kInner;
  Node d = kNoNode; // of transfers: c and d are the voltage that decides
  std::size_t curve = 0;
  double mutual = 0;               // of coupled inductors: the current also rises with the voltage from c to d, this much for each volt second
  double offset = 0;               // of channels: added to the voltage of the gate
  double point = 0, gatePoint = 0; // the voltages at which the curve was last looked at
  struct Tangent {
    double current, slope, gateSlope; // of the current over the voltage, and over that of the gate
  } tangent = {};
  // Where `tangent` is right. Curves are slow to calculate and often asked twice at one point.
  double tangentPoint = std::numeric_limits<double>::quiet_NaN(), tangentGate = tangentPoint;
  std::size_t column = 0; // of the current in the equations
  bool known = false;     // the current is determined
  bool inside = false;    // see PartType::needsSupply
  double current = 0;
  double flow = 0; // of curved elements: the current without the leak

  bool isSource() const { // that does something
    if (inside) return false;
    return kind == Kind::Wave ? wave.amplitude != 0 || wave.offset != 0 : (kind == Kind::Voltage || kind == Kind::Current) && value != 0;
  }
  bool fixesVoltage() const { return kind == Kind::Voltage || kind == Kind::Wave; }
  bool stores() const { return kind == Kind::Capacitor || kind == Kind::Inductor; }
  bool hasColumn() const { return kind != Kind::Resistor && !isCurved() && !isFree(); }
  bool isFree() const { return kind == Kind::Current || kind == Kind::Transfer; } // its current does not depend on its own voltage
  bool isCurved() const { return kind == Kind::Diode || kind == Kind::Channel; }
  bool changes() const { return kind == Kind::Wave || stores(); }

  // When a square wave jumps for the nth time; the even ones go up.
  double edge(std::int64_t n) const { return (static_cast<double>(n / 2) + (n % 2 != 0 ? wave.duty : 0)) / wave.frequency; }
  // The last jump at or before this time. A little more, because a jump is rounded
  // to a whole unit.
  std::int64_t edgeBefore(double time) const {
    const double turns = wave.frequency * time + 5e-6, whole = std::floor(turns);
    return 2 * static_cast<std::int64_t>(whole) + (turns - whole >= wave.duty ? 1 : 0);
  }

  double voltageAt(double time) const {
    if (kind == Kind::Voltage) return value;
    if (wave.shape == Wave::Shape::Square) return wave.offset + (half % 2 == 0 ? wave.amplitude : -wave.amplitude);
    const double turns = wave.frequency * time;
    return wave.offset + wave.amplitude * std::sin(2 * std::numbers::pi * (turns - std::floor(turns)));
  }
};

constexpr Node kGround = 0;

struct Contact {
  Node plus, minus;
  double on, off;
  std::size_t part;

  bool operator==(const Contact &) const = default;
  // Where it is with this voltage, if it was at `moved` before.
  bool movedAt(double volts, bool moved) const { return moved ? std::abs(volts) > off : std::abs(volts) >= on; }
};

// Turns the parts into elements between nodes. Node 0 is ground, then come the
// nets, then open pins and inner nodes.
class Elements : public Builder {
  std::vector<std::uint8_t> moved_;

public:
  // `moved` tells the contacts that are not at rest; all others are.
  Elements(std::span<const Part> parts, std::uint32_t netCount, std::vector<std::uint8_t> moved = {}) : moved_(std::move(moved)), firstExtra(netCount + 1), nodeCount(firstExtra) {
    list.reserve(4 * parts.size());
    pins.reserve(parts.size());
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
      shown.emplace_back();
      inside_ = part.type->needsSupply;
      part.type->build(part, *this);
    }
  }

  std::uint32_t innerNode() override {
    current_.push_back(nodeCount++);
    return static_cast<std::uint32_t>(current_.size() - 1);
  }
  void resistor(std::uint32_t a, std::uint32_t b, double ohms) override { ohms == 0 ? join(a, b) : add(Element::Kind::Resistor, a, b, ohms); }
  void voltage(std::uint32_t plus, std::uint32_t minus, double volts) override { add(Element::Kind::Voltage, plus, minus, volts); }
  void voltage(std::uint32_t plus, std::uint32_t minus, const Wave &wave) override {
    add(Element::Kind::Wave, plus, minus, 0);
    list.back().wave = wave;
  }
  void capacitor(std::uint32_t a, std::uint32_t b, double farads) override {
    add(Element::Kind::Capacitor, a, b, farads);
    list.back().store = stores++;
  }
  void inductor(std::uint32_t a, std::uint32_t b, double henries) override {
    add(Element::Kind::Inductor, a, b, henries);
    list.back().store = stores++;
  }
  // Each winding is an inductor with its leakage, whose current also rises with
  // the voltage of the other one.
  void coupled(std::uint32_t a1, std::uint32_t b1, double henries1, std::uint32_t a2, std::uint32_t b2, double henries2, double coupling) override {
    const double free = 1 - coupling * coupling, mutual = -coupling / (std::sqrt(henries1 * henries2) * free);
    const auto winding = [&](std::uint32_t a, std::uint32_t b, double henries, std::uint32_t c, std::uint32_t d) {
      inductor(a, b, henries * free);
      list.back().c = current_[c];
      list.back().d = current_[d];
      list.back().mutual = mutual;
    };
    winding(a1, b1, henries1, a2, b2);
    winding(a2, b2, henries2, a1, b1);
  }
  void diode(std::uint32_t anode, std::uint32_t cathode, const Diode &diode) override {
    add(Element::Kind::Diode, anode, cathode, 0);
    list.back().curve = curves.size();
    curves.emplace_back(diode);
  }
  void junction(std::uint32_t base, std::uint32_t emitter, std::uint32_t collector, const Diode &junction, double share, bool pnp) override {
    pnp ? diode(emitter, base, junction) : diode(base, emitter, junction);
    Element &e = list.back();
    third(e, collector);
    e.shareC = pnp ? -share : share;
    (pnp ? e.shareB : e.shareA) -= e.shareC;
  }
  void channel(std::uint32_t gate, std::uint32_t drain, std::uint32_t source, const Channel &channel) override {
    add(Element::Kind::Channel, drain, source, 0);
    third(list.back(), gate);
    list.back().curve = channels.size();
    channels.emplace_back(channel);
  }
  void transfer(std::uint32_t plus, std::uint32_t minus, std::uint32_t from, std::uint32_t to, double siemens) override {
    add(Element::Kind::Transfer, from, to, siemens);
    list.back().c = current_[plus];
    list.back().d = current_[minus];
  }
  void contact(std::uint32_t plus, std::uint32_t minus, double on, double off, std::uint32_t a, std::uint32_t b, double ohms, bool closedAtRest) override {
    const bool moved = contacts.size() < moved_.size() && moved_[contacts.size()];
    contacts.push_back({current_[plus], current_[minus], on, off, pins.size() - 1});
    if (moved != closedAtRest) resistor(a, b, ohms);
  }
  void show(std::uint32_t plus, std::uint32_t minus) override { shown.back() = {current_[plus], current_[minus]}; }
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

  Node firstExtra;
  Node nodeCount;
  std::vector<std::vector<Node>> pins; // for each part
  std::vector<bool> joined;            // parts whose current is not known
  std::vector<Element> list;
  std::vector<std::pair<Node, Node>> joins;
  std::vector<DiodeCurve> curves;
  std::vector<ChannelCurve> channels;
  std::vector<Contact> contacts;
  std::vector<std::optional<std::pair<Node, Node>>> shown; // for each part
  std::size_t stores = 0;

private:
  bool isPin(std::uint32_t end) const { return end < pins.back().size(); }
  bool isOpenPin(std::uint32_t end) const { return isPin(end) && current_[end] >= firstExtra; }
  void third(Element &e, std::uint32_t end) {
    e.c = current_[end];
    e.pinC = isPin(end) ? static_cast<int>(end) : Element::kInner;
  }
  void add(Element::Kind kind, std::uint32_t a, std::uint32_t b, double value) {
    const auto pin = [this](std::uint32_t end) { return isPin(end) ? static_cast<int>(end) : Element::kInner; };
    list.push_back({kind, current_[a], current_[b], value, pins.size() - 1, pin(a), pin(b)});
    list.back().inside = inside_;
  }
  std::vector<Node> current_; // of the part being built
  bool inside_ = false;
};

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
  std::vector<Node> nodes = {};
  std::vector<Element *> elements = {};
  bool grounded = false;
  bool solved = false;
  bool changes = false; // with time
  bool curved = false; // has diodes or transistors
  bool settled = false; // `x` stays right until a value changes
  std::size_t channels = 0;
  // Capacitors in a loop with sources, or inductors that alone carry a current:
  // their current or voltage would be endless for a moment when something jumps.
  bool jumps = false;
  std::size_t size = 0; // of the equations
  std::vector<double> right = {}, x = {};
  std::vector<std::optional<LinearSystem>> systems = {}; // for each length of a step, when needed
  // With curved elements: the same, but without them, and the one that is changed.
  std::vector<std::vector<double>> matrices = {};
  std::vector<double> matrix = {}, curvedRight = {};
  std::vector<double> pull = {}; // towards these voltages of the nodes
  std::optional<bool> passiveSign = {}; // of the determinant, if nothing would amplify
  LinearSystem system;
  std::shared_ptr<const SparsePlan> plan = {}; // for all of these equations
};

// A step has two stages with one matrix (the L-stable method of second order
// by Alexander). It needs nothing but the charges at its start, so jumps of a
// switch or a square wave do not make it ring.
const double kGamma = 1 - 1 / std::numbers::sqrt2;

constexpr int kLevels = 13;            // the longest step is 2^12 of the shortest
constexpr double kTolerance = 3e-4;    // of the simple estimate below; the real error is far smaller
constexpr double kSmallest = 1e-6;     // volts or amperes that are worth being followed

// A diode that blocks lets this through for each volt, so that no node is loose.
constexpr double kLeak = 1e-12;
constexpr double kPush = 0.02;    // volts
constexpr double kUnlike = 1e-6;  // volts
// Always the same numbers from -0.5 to 0.5, and no two are alike.
double uneven(std::size_t n) {
  const double turns = static_cast<double>(n + 1) * std::numbers::phi;
  return turns - std::floor(turns) - 0.5;
}
constexpr std::size_t kMaxLooks = 60; // at the curves, for one solution; and a few more for each transistor

// Which system of an area: for a moment, for the shortest step, for a level.
constexpr std::size_t kInstant = 0, kShortest = 1, kFirstLevel = 2, kLanding = kFirstLevel + kLevels;
constexpr int kAfterSwitch = 8; // a good first level after a jump; if it is too long, it is tried again

} // namespace

// What analyse() finds out about a circuit. The areas point into the elements.
struct Shape {
  std::optional<Elements> elements = {};
  std::optional<Groups> wires = {};
  std::vector<Area> areas = {};
  std::vector<std::size_t> column = {}; // of each node
  bool changes = false;
  bool simple = false; // nothing that changes has a past, so every step is exact
  double preparedFor = 0; // the shortest step that belongs to the equations in the areas

  bool isWhole() const { return elements && std::all_of(areas.begin(), areas.end(), [](const Area &area) { return area.solved; }); }
  bool fits(const Elements &next);
  std::vector<std::pair<double, double>> points() const;
  void takePoints(const std::vector<std::pair<double, double>> &points);
};
constexpr std::size_t kMostShapes = 8;

struct Simulator::State : Shape {
  std::vector<Part> parts = {};
  std::uint32_t netCount = 0;
  std::vector<Shape> others = {}; // that the circuit had before a program switched a pin, the last one first
  std::vector<std::optional<double>> voltage = {}; // of each node
  Solution solution;

  std::vector<double> stores = {}, newStores = {}, base = {}, slope = {}, firstSlope = {}, peak = {}; // for each capacitor and inductor

  std::vector<double> sums = {}, sizes = {}; // for isBalanced()

  double longest = 1e-3;
  double shortest = 0;  // the unit of time; all steps are powers of two of it
  double origin = 0;    // time at 0 units
  std::int64_t units = 0;
  int level = 0;        // of the next step
  std::vector<std::uint8_t> moved = {}; // for each contact
  bool hasSine = false;

  struct Saved {
    std::vector<double> stores, peak;
    double origin = 0;
    std::int64_t units = 0;
    int level = 0;
    std::vector<Element> elements;
    std::vector<bool> joined, solved;
    std::vector<std::vector<double>> x;
    std::vector<std::optional<double>> voltage;
    Solution solution;
  } saved;

  double time() const { return origin + static_cast<double>(units) * shortest; }

  void analyse();
  void takeJoined(Element &e);
  bool switchTo(const Elements &next);
  void startSteps();
  void chooseUnit();
  void showNow();
  std::vector<double> matrixOf(const Area &area, double length);
  bool solveCurved(Area &area, const std::vector<double> &matrix);
  bool followCurves(Area &area, const std::vector<double> &matrix, double leak, double pull = 0, double sources = 1);
  bool letGo(Area &area, const std::vector<double> &matrix);
  bool raiseSources(Area &area, const std::vector<double> &matrix);
  bool isStable(Area &area, const std::vector<double> &matrix);
  bool isBalanced(const Area &area);
  bool solveArea(Area &area, std::size_t system, double length, double time);
  void fail(Area &area);
  double tryStep(double length, std::size_t system);
  void takeStores(const Area &area, double length);
  std::optional<std::int64_t> nextEdge();
  std::optional<double> tried(Node n); // the voltage in the step just tried
  bool leaves(const Limit &limit);     // in that step
  bool movesContact();                 // likewise
  bool moveContacts(); // to where they belong now; false if they are there
  void rebuild(bool comesBack = false);
  void publish();
};

void Simulator::State::analyse() {
  Elements &all = elements.emplace(parts, netCount, moved);
  const std::size_t nodeCount = all.nodeCount;
  solution = {};
  areas.clear();
  changes = false;
  simple = true;
  const auto fault = [&](Fault::Kind kind, std::vector<std::size_t> causes) {
    std::sort(causes.begin(), causes.end());
    causes.erase(std::unique(causes.begin(), causes.end()), causes.end());
    solution.faults.push_back({kind, std::move(causes)});
  };

  Groups &joined = wires.emplace(nodeCount);
  for (const auto &[a, b] : all.joins) joined.join(a, b);
  const Node ground = joined.find(kGround);
  Groups areaOf(nodeCount); // joined by all elements, but not through ground
  std::vector<bool> used(nodeCount, false);
  for (Element &e : all.list) {
    e.a = joined.find(e.a), e.b = joined.find(e.b);
    if (e.a == e.b) continue;
    used[e.a] = used[e.b] = true;
    if (e.a != ground && e.b != ground) areaOf.join(e.a, e.b);
    for (Node *third : {&e.c, &e.d}) {
      if (*third == Element::kNoNode || (*third = joined.find(*third)) == ground) continue;
      used[*third] = true;
      areaOf.join(*third, e.a != ground ? e.a : e.b);
    }
  }

  std::vector<std::size_t> areaIndex(nodeCount, 0);
  for (Node n = 0; n < nodeCount; ++n)
    if (used[n] && n != ground) {
      if (areaOf.find(n) == n) {
        areaIndex[n] = areas.size();
        areas.emplace_back();
      }
      areas[areaIndex[areaOf.find(n)]].nodes.push_back(n);
    }

  voltage.assign(nodeCount, std::nullopt);
  voltage[ground] = 0;
  std::vector<bool> faulty(areas.size(), false);
  for (Element &e : all.list) {
    if (e.a == e.b) {
      if (e.fixesVoltage() && e.isSource()) {
        fault(Fault::Kind::ShortCircuit, {e.part});
        if (e.a != ground && used[e.a]) faulty[areaIndex[areaOf.find(e.a)]] = true;
        continue;
      }
      e.known = true;
      takeJoined(e);
      continue;
    }
    Area &area = areas[areaIndex[areaOf.find(e.a != ground ? e.a : e.b)]];
    area.elements.push_back(&e);
    area.grounded = area.grounded || e.a == ground || e.b == ground || e.c == ground || e.d == ground;
  }

  column.assign(nodeCount, 0);
  Groups fixed(nodeCount);      // joined by voltages
  Groups withStores(nodeCount); // and by capacitors
  Groups solid(nodeCount);      // joined by all but inductors, curved elements (they may block) and currents
  Groups determined(nodeCount); // joined by all but currents
  for (std::size_t index = 0; index < areas.size(); ++index) {
    Area &area = areas[index];
    std::vector<const Element *> tree;
    std::vector<std::size_t> sources;
    bool capacitorLoop = false;
    for (const Element *e : area.elements) {
      if (!e->isFree()) determined.join(e->a, e->b);
      if (e->isCurved()) area.curved = true;
      if (e->kind == Element::Kind::Channel) ++area.channels;
      if (!e->isFree() && e->kind != Element::Kind::Inductor && !e->isCurved()) solid.join(e->a, e->b);
      if (e->isSource()) sources.push_back(e->part);
      if ((e->fixesVoltage() || e->kind == Element::Kind::Capacitor) && !withStores.join(e->a, e->b)) capacitorLoop = true;
      if (!e->fixesVoltage()) continue;
      if (fixed.join(e->a, e->b)) {
        tree.push_back(e);
        continue;
      }
      std::vector<std::size_t> loop = pathBetween(e->a, e->b, tree);
      loop.push_back(e->part);
      fault(Fault::Kind::ShortCircuit, std::move(loop));
      faulty[index] = true;
    }
    if (faulty[index]) continue;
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

    // One equation for the currents at each node, and one for each element
    // whose current is an unknown of its own.
    area.solved = true;
    area.jumps = capacitorLoop;
    for (const Node n : area.nodes) column[n] = area.size++;
    for (Element *e : area.elements) {
      e->known = true;
      if (e->hasColumn()) e->column = area.size++;
      if (e->kind == Element::Kind::Current) e->current = e->value;
      if (e->kind == Element::Kind::Inductor && solid.find(e->a) != solid.find(e->b)) area.jumps = true;
      area.changes = area.changes || e->changes();
    }
    area.right.resize(area.size);
    if (area.curved) area.matrices.resize(kLanding + 1);
    else area.systems.resize(kLanding + 1);
    changes = changes || area.changes;
    if (std::any_of(area.elements.begin(), area.elements.end(), [](const Element *e) { return e->stores(); })) simple = false;
  }
}

// An element whose ends are one node.
void Simulator::State::takeJoined(Element &e) {
  if (e.kind == Element::Kind::Current) e.current = e.value;
  if (e.kind == Element::Kind::Capacitor) stores[e.store] = 0; // emptied at once
  if (e.kind == Element::Kind::Inductor) e.current = stores[e.store]; // goes on in its circle
}

// True if the circuit differs in nothing but values.
bool Shape::fits(const Elements &next) {
  const Elements &now = *elements;
  if (next.nodeCount != now.nodeCount || next.list.size() != now.list.size() || next.pins != now.pins || next.joins != now.joins || next.joined != now.joined || next.shown != now.shown ||
      next.contacts != now.contacts || next.curves != now.curves || next.channels != now.channels)
    return false;
  const auto isAt = [this](Node n, Node raw) { return n == raw || (raw != Element::kNoNode && n == wires->find(raw)); };
  for (std::size_t i = 0; i < now.list.size(); ++i) {
    const Element &e = now.list[i], &to = next.list[i];
    if (e.kind != to.kind || e.part != to.part || e.pinA != to.pinA || e.pinB != to.pinB || e.pinC != to.pinC || !isAt(e.a, to.a) || !isAt(e.b, to.b) || !isAt(e.c, to.c) || !isAt(e.d, to.d)) return false;
    if (e.mutual != to.mutual || e.wave != to.wave || e.store != to.store || e.curve != to.curve || e.shareA != to.shareA || e.shareB != to.shareB || e.shareC != to.shareC || e.inside != to.inside) return false;
    if (e.a == e.b && e.value != to.value) return false;
  }
  return true;
}

// Goes to a shape that is known, instead of looking at all wires again: a program can
// switch a pin a hundred thousand times in a second. False if there is none.
bool Simulator::State::switchTo(const Elements &next) {
  if (!solution.faults.empty() || !isWhole()) return false;
  if (!fits(next)) {
    const auto found = std::find_if(others.begin(), others.end(), [&next](Shape &shape) { return shape.fits(next); });
    if (found == others.end()) return false;
    const auto before = points();
    std::swap(static_cast<Shape &>(*this), *found);
    std::rotate(others.begin(), found, found + 1);
    takePoints(before);
    for (Element &e : elements->list)
      if (e.a == e.b) takeJoined(e);
    for (Area &area : areas) area.settled = area.settled && !area.curved;
    voltage.assign(elements->nodeCount, std::nullopt);
    voltage[wires->find(kGround)] = 0;
  }
  Elements &now = *elements;
  for (Area &area : areas) {
    bool equations = false; // not only their right side
    for (Element *e : area.elements) {
      const double value = next.list[static_cast<std::size_t>(e - now.list.data())].value;
      if (value == e->value) continue;
      e->value = value;
      area.settled = false;
      if (e->kind == Element::Kind::Current) e->current = value;
      else equations = equations || e->kind != Element::Kind::Voltage;
    }
    if (!area.settled)
      for (Element *e : area.elements) e->offset = 0;
    if (!equations) continue;
    for (auto &system : area.systems) system.reset();
    for (auto &matrix : area.matrices) matrix.clear();
    area.passiveSign.reset();
  }
  return true;
}

void Simulator::State::startSteps() {
  origin = time();
  units = 0;
  level = 0;
  for (Element &e : elements->list)
    if (e.kind == Element::Kind::Wave) e.half = e.edgeBefore(origin);
}

// The unit is chosen so that the fastest wave has a whole number of longest
// steps in its half period. Its jumps are then at the end of a step.
void Simulator::State::chooseUnit() {
  startSteps();
  double rate = 0; // of steps
  hasSine = false;
  for (const Element &e : elements->list)
    if (e.kind == Element::Kind::Wave) rate = std::max(rate, e.wave.frequency * e.wave.steps), hasSine = hasSine || e.wave.shape == Wave::Shape::Sine;
  double step = longest;
  if (rate > 0)
    for (step = 1 / rate; step > longest;) step /= 2;
  shortest = std::ldexp(step, 1 - kLevels);
  if (shortest == preparedFor) return;
  preparedFor = shortest;
  for (Area &area : areas) {
    for (auto &system : area.systems) system.reset();
    for (auto &matrix : area.matrices) matrix.clear();
  }
}

// The next jump of a square wave, in units.
std::optional<std::int64_t> Simulator::State::nextEdge() {
  std::optional<std::int64_t> next;
  for (const Element &e : elements->list) {
    if (e.kind != Element::Kind::Wave || e.wave.shape != Wave::Shape::Square) continue;
    const std::int64_t at = std::max(units, static_cast<std::int64_t>(std::llround((e.edge(e.half + 1) - origin) / shortest)));
    if (!next || at < *next) next = at;
  }
  return next;
}

// The equations of an area without its curved elements. Over `length` a capacitor changes
// by length * i / C and an inductor by length * v / L.
// With `length` below 0 nothing changes any more: the equations of the operating
// point, where no current goes into a capacitor and no voltage is over a winding.
std::vector<double> Simulator::State::matrixOf(const Area &area, double length) {
  const Node ground = wires->find(kGround);
  const std::size_t size = area.size;
  std::vector<double> matrix(size * size);
  const auto add = [&](std::size_t row, Node n, double value) {
    if (n != ground) matrix[row * size + column[n]] += value;
  };
  for (const Element *e : area.elements) {
    if (e->kind == Element::Kind::Current || e->isCurved()) continue;
    if (e->kind == Element::Kind::Transfer) {
      for (const auto &[row, sign] : {std::pair(e->a, 1.0), std::pair(e->b, -1.0)})
        if (row != ground) add(column[row], e->c, sign * e->value), add(column[row], e->d, -sign * e->value);
      continue;
    }
    if (e->kind == Element::Kind::Resistor) {
      for (const auto &[n, other] : {std::pair(e->a, e->b), std::pair(e->b, e->a)})
        if (n != ground) add(column[n], n, 1 / e->value), add(column[n], other, -1 / e->value);
      continue;
    }
    if (e->a != ground) matrix[column[e->a] * size + e->column] += 1;
    if (e->b != ground) matrix[column[e->b] * size + e->column] -= 1;
    if (length < 0 && e->stores()) {
      // A trace of each, so that no node and no loop is left loose.
      const bool capacitor = e->kind == Element::Kind::Capacitor;
      add(e->column, e->a, capacitor ? kLeak : 1);
      add(e->column, e->b, capacitor ? -kLeak : -1);
      matrix[e->column * size + e->column] -= capacitor ? 1 : 1e-6;
      continue;
    }
    const double weight = e->kind == Element::Kind::Inductor ? length / e->value : 1;
    add(e->column, e->a, weight);
    add(e->column, e->b, -weight);
    if (e->kind == Element::Kind::Capacitor) matrix[e->column * size + e->column] -= length / e->value;
    if (e->kind == Element::Kind::Inductor) matrix[e->column * size + e->column] -= 1;
    if (e->mutual != 0) add(e->column, e->c, length * e->mutual), add(e->column, e->d, -length * e->mutual);
  }
  return matrix;
}

// Newton's method: each curved element is replaced by the tangent of its curve,
// until the result is on the curve. `leak` is a conductance beside every one, and
// `pull` one from each node to its voltage in area.pull.
bool Simulator::State::followCurves(Area &area, const std::vector<double> &matrix, double leak, double pull, double sources) {
  const Node ground = wires->find(kGround);
  const std::size_t size = area.size;
  const auto volts = [&](Node n) { return n == ground ? 0 : area.x[column[n]]; };
  const auto tangentOf = [&](const Element &e, double v, double gate) -> Element::Tangent {
    if (v == e.tangentPoint && gate == e.tangentGate) return e.tangent;
    if (e.kind == Element::Kind::Diode) {
      const auto [amperes, steepness] = elements->curves[e.curve].at(v);
      return {amperes, steepness, 0};
    }
    const auto [amperes, overGate, overDrain] = elements->channels[e.curve].at(gate, v);
    return {amperes, overDrain, overGate};
  };
  const auto keep = [](Element &e, const Element::Tangent &t, double v, double gate) { e.tangent = t, e.tangentPoint = v, e.tangentGate = gate; };
  // In a chain of amplifiers one after the other comes to rest.
  const std::size_t most = kMaxLooks + 4 * area.channels;
  for (std::size_t look = 0; look < most; ++look) {
    area.matrix = matrix;
    area.curvedRight = area.right;
    if (sources < 1)
      for (double &value : area.curvedRight) value *= sources;
    if (pull > 0)
      for (std::size_t n = 0; n < area.nodes.size(); ++n) area.matrix[n * size + n] += pull, area.curvedRight[n] += pull * area.pull[n]; // nodes have the first columns
    for (Element *e : area.elements) {
      if (!e->isCurved()) continue;
      const Element::Tangent t = tangentOf(*e, e->point, e->gatePoint);
      keep(*e, t, e->point, e->gatePoint);
      const double rest = t.current - t.slope * e->point - t.gateSlope * (e->gatePoint - e->offset);
      const auto add = [&](Node row, Node n, double value) {
        if (n != ground && value != 0) area.matrix[column[row] * size + column[n]] += value;
      };
      const auto stamp = [&](Node row, double share, double leaks) {
        if (row == ground) return;
        add(row, e->a, share * t.slope + leaks);
        add(row, e->b, -share * (t.slope + t.gateSlope) - leaks);
        if (t.gateSlope != 0) add(row, e->c, share * t.gateSlope);
        area.curvedRight[column[row]] -= share * rest;
      };
      stamp(e->a, e->shareA, leak);
      stamp(e->b, e->shareB, -leak);
      if (e->shareC != 0) stamp(e->c, e->shareC, 0);
    }
    if (!area.system.factor(area.matrix, size, area.plan) || !area.system.solve(area.curvedRight, area.x)) return false;
    bool found = true;
    for (Element *e : area.elements) {
      if (!e->isCurved()) continue;
      const Element::Tangent t = e->tangent;
      const bool gated = e->kind == Element::Kind::Channel;
      const double v = volts(e->a) - volts(e->b), gate = gated ? volts(e->c) - volts(e->b) + e->offset : 0;
      e->flow = t.current + t.slope * (v - e->point) + t.gateSlope * (gate - e->gatePoint);
      e->current = e->flow + leak * v;
      const Element::Tangent there = tangentOf(*e, v, gate);
      const double real = there.current;
      // The voltages and the curve are only as exact as numbers can be written.
      const auto far = [&](Node n) { return std::abs(volts(n)); };
      const double rounding = 1e-15 * (std::abs(there.slope) * (far(e->a) + far(e->b) + 0.1) + (gated ? std::abs(there.gateSlope) * (far(e->c) + far(e->b)) : 0));
      if (std::abs(real - e->flow) <= 1e-9 * std::abs(real) + 1e-18 + rounding) {
        e->point = v, e->gatePoint = gate;
        keep(*e, there, v, gate);
        continue;
      }
      found = false;
      if (gated) {
        // A parabola goes anywhere from far away, so the way is limited.
        const auto towards = [](double from, double to) { return std::clamp(to, from - 2 - std::abs(from), from + 2 + std::abs(from)); };
        e->point = towards(e->point, v);
        e->gatePoint = towards(e->gatePoint, gate);
        continue;
      }
      // The curve is so steep that the current is the better guide: a voltage
      // far beyond the knee would need many looks to come back.
      const DiodeCurve &curve = elements->curves[e->curve];
      if (v > e->point) e->point = std::min(v, std::max(curve.knee(), e->flow > 0 ? curve.voltageFor(e->flow) : curve.knee()));
      else e->point = e->flow > 0 ? curve.voltageFor(e->flow) : v;
    }
    if (found) return pull > 0 || sources < 1 || isBalanced(area);
  }
  return false;
}

// Kirchhoff's law at every node, with the currents on the curves. Where numbers
// far apart meet, the rounding of the tangents can hide that it does not hold.
bool Simulator::State::isBalanced(const Area &area) {
  const Node ground = wires->find(kGround);
  const auto volts = [&](Node n) { return n == ground ? 0 : area.x[column[n]]; };
  sums.assign(area.nodes.size(), 0);
  sizes.assign(area.nodes.size(), 0);
  const auto leaves = [&](Node n, double amperes) {
    if (n != ground) sums[column[n]] += amperes, sizes[column[n]] += std::abs(amperes); // nodes have the first columns
  };
  for (const Element *e : area.elements) {
    if (e->isCurved()) {
      const double leak = e->current - e->flow;
      leaves(e->a, e->shareA * e->flow + leak);
      leaves(e->b, e->shareB * e->flow - leak);
      if (e->shareC != 0) leaves(e->c, e->shareC * e->flow);
      continue;
    }
    double amperes = 0;
    if (e->kind == Element::Kind::Resistor) amperes = (volts(e->a) - volts(e->b)) / e->value;
    else if (e->kind == Element::Kind::Transfer) amperes = (volts(e->c) - volts(e->d)) * e->value;
    else if (e->kind == Element::Kind::Current) amperes = e->value;
    else amperes = area.x[e->column];
    leaves(e->a, amperes);
    leaves(e->b, -amperes);
  }
  for (std::size_t n = 0; n < sums.size(); ++n)
    if (!(std::abs(sums[n]) <= 1e-6 * sizes[n] + 1e-7)) return false;
  return true;
}

bool Simulator::State::solveCurved(Area &area, const std::vector<double> &matrix) {
  if (followCurves(area, matrix, kLeak)) {
    if (isStable(area, matrix)) return true;
    // On the tip of a hill: a small push, and it goes to one of its sides.
    area.pull.assign(area.x.begin(), area.x.begin() + static_cast<std::ptrdiff_t>(area.nodes.size()));
    for (std::size_t n = 0; n < area.pull.size(); ++n) area.pull[n] += kPush * uneven(n);
    if (letGo(area, matrix)) return true;
  }
  // Begins with an easy circuit, in which every curved element has a resistor
  // beside it, and takes these away little by little.
  for (Element *e : area.elements) e->point = e->gatePoint = 0;
  bool easy = true;
  for (double leak = 1; easy && leak > kLeak * 2; leak /= 10) easy = followCurves(area, matrix, leak);
  if (easy && followCurves(area, matrix, kLeak) && isStable(area, matrix)) return true;
  // A chain of amplifiers exactly in the middle makes the rounding of its first
  // voltage as large as the supply. Real transistors are never quite alike.
  for (Element *e : area.elements) {
    e->point = e->gatePoint = 0;
    if (e->kind == Element::Kind::Channel) e->offset = kUnlike * uneven(e->part);
  }
  area.pull.assign(area.nodes.size(), 0);
  // Shorter steps can end on the tip of a hill, so that is looked at here too.
  return (letGo(area, matrix) && isStable(area, matrix)) || raiseSources(area, matrix);
}

// The last way: all sources begin at nothing and are turned up, each time from
// where the circuit was before, in smaller steps where it is hard to follow.
bool Simulator::State::raiseSources(Area &area, const std::vector<double> &matrix) {
  for (Element *e : area.elements) e->point = e->gatePoint = 0;
  std::vector<std::pair<double, double>> before(area.elements.size());
  double done = 0, step = 0.1;
  while (done < 1) {
    for (std::size_t i = 0; i < before.size(); ++i) before[i] = {area.elements[i]->point, area.elements[i]->gatePoint};
    const double next = std::min(1.0, done + step);
    if (followCurves(area, matrix, kLeak, 0, next)) {
      done = next, step *= 2;
      continue;
    }
    for (std::size_t i = 0; i < before.size(); ++i) std::tie(area.elements[i]->point, area.elements[i]->gatePoint) = before[i];
    step /= 4;
    if (step < 1e-4) return false;
  }
  return isStable(area, matrix);
}

// Follows the circuit as if each node had a small capacitor that begins with
// the voltage in area.pull, in steps that get longer and longer. So it comes to
// rest where a real one does. A step that is too long to follow is tried again
// shorter.
bool Simulator::State::letGo(Area &area, const std::vector<double> &matrix) {
  constexpr int kMostSteps = 4000;
  constexpr double kStrongest = 1e9; // of the pull: shorter steps than this do not help
  std::vector<std::pair<double, double>> before(area.elements.size());
  double pull = 1;
  for (int step = 0; pull > kLeak; ++step) {
    if (step == kMostSteps) return false;
    for (std::size_t i = 0; i < before.size(); ++i) before[i] = {area.elements[i]->point, area.elements[i]->gatePoint};
    if (followCurves(area, matrix, kLeak, pull)) {
      std::copy_n(area.x.begin(), area.pull.size(), area.pull.begin());
      pull /= 2;
      continue;
    }
    for (std::size_t i = 0; i < before.size(); ++i) std::tie(area.elements[i]->point, area.elements[i]->gatePoint) = before[i];
    pull *= 8;
    if (pull > kStrongest) return false;
  }
  return followCurves(area, matrix, kLeak);
}

// Transistors that amplify each other can also be in balance where the smallest
// change grows, like a ball on the tip of a hill. The determinant of the
// tangents then has the other sign than in a circuit that amplifies nothing.
bool Simulator::State::isStable(Area &area, const std::vector<double> &matrix) {
  if (std::none_of(area.elements.begin(), area.elements.end(), [](const Element *e) { return e->c != Element::kNoNode; })) return true;
  if (!area.passiveSign) {
    const Node ground = wires->find(kGround);
    const std::size_t size = area.size;
    area.matrix = matrix;
    for (const Element *e : area.elements) {
      if (e->kind == Element::Kind::Transfer)
        for (const auto &[row, sign] : {std::pair(e->a, 1.0), std::pair(e->b, -1.0)})
          for (const auto &[n, side] : {std::pair(e->c, sign), std::pair(e->d, -sign)})
            if (row != ground && n != ground) area.matrix[column[row] * size + column[n]] -= side * e->value;
      if (!e->isCurved()) continue;
      for (const auto &[n, other] : {std::pair(e->a, e->b), std::pair(e->b, e->a)}) {
        if (n == ground) continue;
        area.matrix[column[n] * size + column[n]] += 1;
        if (other != ground) area.matrix[column[n] * size + column[other]] -= 1;
      }
    }
    LinearSystem passive;
    if (!passive.factor(area.matrix, size)) return true;
    area.passiveSign = passive.negative();
  }
  return area.system.negative() == *area.passiveSign;
}

// Finds the voltages and currents of an area at `time`, `length` after the
// charges in `base`.
bool Simulator::State::solveArea(Area &area, std::size_t system, double length, double at) {
  const Node ground = wires->find(kGround);
  if (area.size == 0) return true;
  std::fill(area.right.begin(), area.right.end(), 0.0);
  for (const Element *e : area.elements) {
    switch (e->kind) {
    case Element::Kind::Resistor:
    case Element::Kind::Transfer:
    case Element::Kind::Diode:
    case Element::Kind::Channel: break;
    case Element::Kind::Voltage:
    case Element::Kind::Wave: area.right[e->column] = e->voltageAt(at); break;
    case Element::Kind::Capacitor: area.right[e->column] = base[e->store]; break;
    case Element::Kind::Inductor: area.right[e->column] = -base[e->store]; break;
    case Element::Kind::Current:
      if (e->a != ground) area.right[column[e->a]] -= e->value;
      if (e->b != ground) area.right[column[e->b]] += e->value;
      break;
    }
  }
  if (area.curved) {
    std::vector<double> &matrix = area.matrices[system];
    if (matrix.empty()) matrix = matrixOf(area, length);
    return solveCurved(area, matrix);
  }
  if (!area.systems[system] && !area.systems[system].emplace().factor(matrixOf(area, length), area.size, area.plan)) return false;
  return area.systems[system]->solve(area.right, area.x);
}

void Simulator::State::fail(Area &area) {
  area.solved = false;
  Fault fault{Fault::Kind::Unsolvable, {}};
  for (Element *e : area.elements) {
    e->known = false;
    fault.parts.push_back(e->part);
  }
  for (const Node n : area.nodes) voltage[n].reset();
  std::sort(fault.parts.begin(), fault.parts.end());
  fault.parts.erase(std::unique(fault.parts.begin(), fault.parts.end()), fault.parts.end());
  solution.faults.push_back(std::move(fault));
}

// The charges that a solution of solveArea() stands for, with their slope.
void Simulator::State::takeStores(const Area &area, double length) {
  const Node ground = wires->find(kGround);
  for (const Element *e : area.elements) {
    if (!e->stores()) continue;
    if (e->kind == Element::Kind::Capacitor) {
      slope[e->store] = area.x[e->column] / e->value;
    } else {
      const double a = e->a == ground ? 0 : area.x[column[e->a]], b = e->b == ground ? 0 : area.x[column[e->b]];
      slope[e->store] = (a - b) / e->value;
      if (e->mutual != 0) slope[e->store] += e->mutual * ((e->c == ground ? 0 : area.x[column[e->c]]) - (e->d == ground ? 0 : area.x[column[e->d]]));
    }
    newStores[e->store] = base[e->store] + length * slope[e->store];
    // A capacitor that empties for long reaches numbers too small to calculate with.
    if (std::abs(newStores[e->store]) < 1e-30) newStores[e->store] = slope[e->store] = 0;
  }
}

// The values at this moment, after something may have jumped.
void Simulator::State::showNow() {
  for (Area &area : areas) {
    if (!area.solved || area.settled) continue;
    base = stores;
    if (!area.jumps) {
      if (!solveArea(area, kInstant, 0, time())) fail(area);
      else area.settled = !area.changes;
      continue;
    }
    // Lets an endless current flow for the shortest time, then looks again.
    if (!solveArea(area, kShortest, shortest, time())) {
      fail(area);
      continue;
    }
    takeStores(area, shortest);
    for (const Element *e : area.elements)
      if (e->stores()) stores[e->store] = newStores[e->store];
    base = stores;
    if (!solveArea(area, kShortest, shortest, time() + shortest)) fail(area);
  }
  publish();
}

// Returns how large the error is, where 1 is just good enough.
double Simulator::State::tryStep(double length, std::size_t system) {
  double worst = 0;
  const double part = kGamma * length;
  for (Area &area : areas) {
    if (!area.solved || !area.changes) continue;
    for (const Element *e : area.elements)
      if (e->stores()) base[e->store] = stores[e->store];
    if (!solveArea(area, system, part, time() + part)) {
      if (area.curved && level > 0) return std::numeric_limits<double>::infinity(); // a shorter step is easier
      fail(area);
      continue;
    }
    takeStores(area, part);
    for (const Element *e : area.elements)
      if (e->stores()) {
        firstSlope[e->store] = slope[e->store];
        base[e->store] = stores[e->store] + (length - part) * slope[e->store];
      }
    if (!solveArea(area, system, part, time() + length)) {
      if (area.curved && level > 0) return std::numeric_limits<double>::infinity();
      fail(area);
      continue;
    }
    takeStores(area, part);
    for (const Element *e : area.elements)
      if (e->stores()) {
        const std::size_t s = e->store;
        const double scale = std::max(peak[s], std::abs(newStores[s])) + kSmallest;
        worst = std::max(worst, part * std::abs(slope[s] - firstSlope[s]) / (kTolerance * scale));
      }
  }
  return worst;
}

std::optional<double> Simulator::State::tried(Node n) {
  n = wires->find(n);
  for (const Area &area : areas)
    if (area.solved && area.changes && std::find(area.nodes.begin(), area.nodes.end(), n) != area.nodes.end()) return area.x[column[n]];
  return voltage[n];
}

bool Simulator::State::leaves(const Limit &limit) {
  const auto outside = [&limit](std::optional<double> volts) { return volts && (*volts < limit.lowest || *volts > limit.highest); };
  return voltage[wires->find(limit.net + 1)] && !outside(voltage[wires->find(limit.net + 1)]) && outside(tried(limit.net + 1));
}

bool Simulator::State::movesContact() {
  for (std::size_t i = 0; i < elements->contacts.size(); ++i) {
    const Contact &c = elements->contacts[i];
    const auto plus = tried(c.plus), minus = tried(c.minus);
    if (plus && minus && c.movedAt(*plus - *minus, moved[i] != 0) != (moved[i] != 0)) return true;
  }
  return false;
}

bool Simulator::State::moveContacts() {
  std::vector<std::uint8_t> next = moved;
  for (std::size_t i = 0; i < next.size(); ++i) {
    const Contact &c = elements->contacts[i];
    const auto plus = voltage[wires->find(c.plus)], minus = voltage[wires->find(c.minus)];
    next[i] = c.movedAt(plus && minus ? *plus - *minus : 0, moved[i] != 0);
  }
  if (next == moved) return false;
  moved = std::move(next);
  rebuild();
  return true;
}

// The same circuit with other values or contacts.
// Where the curves were looked at last. A circuit of transistors can have two
// states, and stays in the one it has.
std::vector<std::pair<double, double>> Shape::points() const {
  std::vector<std::pair<double, double>> points;
  if (elements)
    for (const Element &e : elements->list)
      if (e.isCurved()) points.emplace_back(e.point, e.gatePoint);
  return points;
}

void Shape::takePoints(const std::vector<std::pair<double, double>> &points) {
  auto point = points.begin();
  for (Element &e : elements->list)
    if (e.isCurved() && point != points.end()) std::tie(e.point, e.gatePoint) = *point++;
}

// `comesBack` if the circuit will probably have its present shape again.
void Simulator::State::rebuild(bool comesBack) {
  const auto before = points();
  if (comesBack && solution.faults.empty() && isWhole()) {
    if (others.size() == kMostShapes) others.pop_back();
    others.insert(others.begin(), std::move(static_cast<Shape &>(*this)));
  }
  analyse();
  takePoints(before);
  chooseUnit();
  showNow();
}

void Simulator::State::publish() {
  const auto known = [this](Node n) { return voltage[wires->find(n)]; };
  for (const Area &area : areas) {
    if (!area.solved) continue;
    for (const Node n : area.nodes) voltage[n] = area.x[column[n]];
    for (Element *e : area.elements) {
      if (e->hasColumn()) e->current = area.x[e->column];
      else if (e->kind == Element::Kind::Resistor) e->current = (*voltage[e->a] - *voltage[e->b]) / e->value;
      else if (e->kind == Element::Kind::Transfer) e->current = (*voltage[e->c] - *voltage[e->d]) * e->value;
    }
  }
  solution.voltages.resize(netCount);
  for (std::uint32_t net = 0; net < netCount; ++net) solution.voltages[net] = known(net + 1);
  solution.parts.resize(parts.size());
  for (std::size_t p = 0; p < parts.size(); ++p) {
    const std::vector<Node> &pins = elements->pins[p];
    PartResult &result = solution.parts[p];
    result.voltages.resize(pins.size());
    for (std::size_t i = 0; i < pins.size(); ++i) result.voltages[i] = known(pins[i]);
    result.currents.assign(elements->joined[p] ? 0 : pins.size(), 0.0);
    result.shown.reset();
    result.moved = false;
    if (const auto &shown = elements->shown[p])
      if (const auto plus = known(shown->first), minus = known(shown->second); plus && minus) result.shown = *plus - *minus;
  }
  for (std::size_t i = 0; i < moved.size(); ++i)
    if (moved[i]) solution.parts[elements->contacts[i].part].moved = true;
  for (const Element &e : elements->list) {
    std::vector<double> &currents = solution.parts[e.part].currents;
    if (!e.known) currents.clear(), elements->joined[e.part] = true;
    if (elements->joined[e.part]) continue;
    if (e.pinA != Element::kInner) currents[static_cast<std::size_t>(e.pinA)] += e.current;
    if (e.pinB != Element::kInner) currents[static_cast<std::size_t>(e.pinB)] -= e.current;
    if (e.c == Element::kNoNode) continue;
    // What takes the way over the third node. It can be one inside the part.
    if (e.pinC != Element::kInner) currents[static_cast<std::size_t>(e.pinC)] += e.shareC * e.flow;
    if (e.pinA != Element::kInner) currents[static_cast<std::size_t>(e.pinA)] += (e.shareA - 1) * e.flow;
    if (e.pinB != Element::kInner) currents[static_cast<std::size_t>(e.pinB)] += (e.shareB + 1) * e.flow;
  }
}

Simulator::Simulator() : state_(std::make_unique<State>()) { setCircuit({}, 0); }
Simulator::~Simulator() = default;
Simulator::Simulator(Simulator &&) noexcept = default;
Simulator &Simulator::operator=(Simulator &&) noexcept = default;

bool Simulator::setCircuit(std::vector<Part> parts, std::uint32_t netCount) {
  State &s = *state_;
  const bool same = s.elements && netCount == s.netCount &&
                    std::equal(parts.begin(), parts.end(), s.parts.begin(), s.parts.end(), [](const Part &a, const Part &b) { return a.type == b.type && a.nets == b.nets; });
  // Only a driver switched, as with PWM: how large the charges get is still known.
  const bool switched = same && std::equal(parts.begin(), parts.end(), s.parts.begin(), [](const Part &a, const Part &b) { return a.values == b.values && a.setting == b.setting; });
  const Elements next(parts, netCount, same ? s.moved : std::vector<std::uint8_t>{}); // throws before anything is changed
  if (!same) s.others.clear();
  if (switched && s.switchTo(next)) {
    s.parts = std::move(parts);
    s.chooseUnit();
    s.showNow();
    s.level = kAfterSwitch;
    return false;
  }
  const std::size_t stores = next.stores;
  s.parts = std::move(parts);
  s.netCount = netCount;
  if (!same) {
    s.origin = 0;
    s.units = 0;
    s.stores.assign(stores, 0);
    s.moved.assign(next.contacts.size(), 0);
  }
  s.newStores.assign(stores, 0);
  s.slope.assign(stores, 0);
  s.firstSlope.assign(stores, 0);
  if (!switched) {
    s.peak.clear();
    for (const double value : s.stores) s.peak.push_back(std::abs(value));
  }
  if (!same) s.elements.reset();
  s.rebuild(switched);
  if (switched) s.level = kAfterSwitch;
  return !same;
}

const std::vector<Part> &Simulator::parts() const { return state_->parts; }

void Simulator::restart() {
  State &s = *state_;
  s.origin = 0;
  s.units = 0;
  std::fill(s.stores.begin(), s.stores.end(), 0.0);
  std::fill(s.peak.begin(), s.peak.end(), 0.0);
  std::fill(s.moved.begin(), s.moved.end(), std::uint8_t{0});
  s.analyse(); // also gives an area that failed another chance
  s.chooseUnit();
  s.showNow();
}

void Simulator::setLongestStep(double seconds) {
  if (seconds == state_->longest || !(seconds > 0)) return;
  state_->longest = seconds;
  state_->chooseUnit();
}

double Simulator::time() const { return state_->time(); }
bool Simulator::changesWithTime() const { return state_->changes; }
const Solution &Simulator::solution() const { return state_->solution; }

bool Simulator::step(double until, std::span<const Limit> limits) { return step(until, false, limits); }
bool Simulator::stepExactly(double until, std::span<const Limit> limits) { return step(until, true, limits); }

void Simulator::remember() {
  const State &s = *state_;
  State::Saved &to = state_->saved;
  to.stores = s.stores, to.peak = s.peak;
  to.origin = s.origin, to.units = s.units, to.level = s.level;
  to.elements = s.elements->list;
  to.joined = s.elements->joined;
  to.solved.resize(s.areas.size()), to.x.resize(s.areas.size());
  for (std::size_t i = 0; i < s.areas.size(); ++i) to.solved[i] = s.areas[i].solved, to.x[i] = s.areas[i].x;
  to.voltage = s.voltage;
  to.solution = s.solution;
}

void Simulator::goBack() {
  State &s = *state_;
  const State::Saved &from = s.saved;
  s.stores = from.stores, s.peak = from.peak;
  s.origin = from.origin, s.units = from.units, s.level = from.level;
  std::copy(from.elements.begin(), from.elements.end(), s.elements->list.begin()); // the areas point into the list
  s.elements->joined = from.joined;
  for (std::size_t i = 0; i < s.areas.size(); ++i) s.areas[i].solved = from.solved[i], s.areas[i].x = from.x[i];
  s.voltage = from.voltage;
  s.solution = from.solution;
}

bool Simulator::step(double until, bool exactly, std::span<const Limit> limits) {
  State &s = *state_;
  if (s.moveContacts()) return true; // the values before it were the last step
  if (!s.changes) {
    if (!(until > s.time())) return false;
    s.origin = until;
    s.units = 0;
    return true;
  }
  const std::optional<std::int64_t> edge = s.nextEdge();
  if (edge && *edge == s.units) { // the values before it were the last step
    for (Element &e : s.elements->list)
      if (e.kind == Element::Kind::Wave && e.wave.shape == Wave::Shape::Square &&
          std::llround((e.edge(e.half + 1) - s.origin) / s.shortest) <= s.units)
        ++e.half;
    s.level = kAfterSwitch;
    s.showNow();
    return true;
  }
  // Without a past, a step can be as long as nothing happens.
  if (s.simple) {
    std::int64_t units = s.hasSine ? std::int64_t{1} << (kLevels - 1) : std::max<std::int64_t>(1, static_cast<std::int64_t>(s.longest / s.shortest));
    if (edge) units = std::min(units, *edge - s.units);
    const double length = static_cast<double>(units) * s.shortest;
    if (s.time() + length > until + s.shortest / 2) {
      if (!exactly) return false;
    } else {
      s.level = kLevels - 1;
      if (std::isfinite(s.tryStep(length, kFirstLevel)) && std::none_of(limits.begin(), limits.end(), [&s](const Limit &limit) { return s.leaves(limit); })) {
        s.units += units;
        s.publish();
        return true;
      }
    }
    s.level = kLevels - 1; // the way below finds the moment
  }
  while (s.units % (std::int64_t{1} << s.level) != 0) --s.level;
  for (;;) {
    std::int64_t units = std::int64_t{1} << s.level;
    // To the next jump or the end in one step instead of many short ones.
    std::int64_t most = edge ? *edge - s.units : units;
    if (s.time() + static_cast<double>(std::min(units, most)) * s.shortest > until + s.shortest / 2) { // but for rounding
      if (!exactly) return false;
      most = std::llround((until - s.time()) / s.shortest);
      if (most <= 0) return false;
    }
    bool landing = false;
    if (most < units) {
      units = most;
      s.level = std::bit_width(static_cast<std::uint64_t>(units)) - 1;
      landing = units != std::int64_t{1} << s.level;
      if (landing)
        for (Area &area : s.areas) {
          if (!area.solved) continue; // it has no equations
          if (area.curved) area.matrices[kLanding].clear();
          else area.systems[kLanding].reset();
        }
    }
    const double length = static_cast<double>(units) * s.shortest;
    const double error = s.tryStep(length, landing ? kLanding : kFirstLevel + static_cast<std::size_t>(s.level));
    if (error > 1 && s.level > 0) {
      // The error grows with the square of the length.
      s.level = std::max(0, s.level - (error > 16 ? 3 : error > 4 ? 2 : 1));
      continue;
    }
    if (s.level > 0 && (s.movesContact() || std::any_of(limits.begin(), limits.end(), [&s](const Limit &limit) { return s.leaves(limit); }))) {
      if (!landing) --s.level;
      continue;
    }
    for (const Area &area : s.areas)
      if (area.solved && area.changes)
        for (const Element *e : area.elements)
          if (e->stores()) {
            s.stores[e->store] = s.newStores[e->store];
            s.peak[e->store] = std::max(s.peak[e->store], std::abs(s.newStores[e->store]));
          }
    s.units += units;
    if (landing) s.origin = s.time(), s.units = 0; // the next steps can be long
    if (error < 0.2 && s.level < kLevels - 1) ++s.level;
    s.publish();
    return true;
  }
}

std::vector<std::complex<double>> Simulator::response(std::size_t source, std::uint32_t plus, std::uint32_t minus, std::span<const double> hertz) const {
  const State &live = *state_;
  State s;
  s.parts = live.parts;
  s.netCount = live.netCount;
  s.moved = live.moved;
  if (plus >= s.netCount || minus >= s.netCount) return {};
  s.stores.assign(Elements(s.parts, s.netCount, s.moved).stores, 0);
  s.analyse();
  if (!s.solution.faults.empty()) return {};

  const Node ground = s.wires->find(kGround);
  const Node high = s.wires->find(plus + 1), low = s.wires->find(minus + 1);
  for (Area &area : s.areas) {
    const Element *in = nullptr;
    for (const Element *e : area.elements)
      if (e->part == source && e->fixesVoltage() && !in) in = e;
    if (!in) continue;
    if (!area.solved) return {};
    const auto inArea = [&](Node n) { return std::find(area.nodes.begin(), area.nodes.end(), n) != area.nodes.end(); };
    // A node elsewhere stands still; one that hangs in the air has no answer.
    for (const Node n : {high, low})
      if (n != ground && !inArea(n) && std::none_of(s.areas.begin(), s.areas.end(), [n](const Area &other) {
            return other.solved && std::find(other.nodes.begin(), other.nodes.end(), n) != other.nodes.end();
          }))
        return {};

    const std::size_t size = area.size;
    if (area.curved) {
      std::fill(area.right.begin(), area.right.end(), 0.0);
      for (const Element *e : area.elements) {
        if (e->kind == Element::Kind::Voltage) area.right[e->column] = e->value;
        if (e->kind == Element::Kind::Wave) area.right[e->column] = e->wave.offset;
        if (e->kind != Element::Kind::Current) continue;
        if (e->a != ground) area.right[s.column[e->a]] -= e->value;
        if (e->b != ground) area.right[s.column[e->b]] += e->value;
      }
      const std::vector<double> still = s.matrixOf(area, -1);
      if (!s.solveCurved(area, still)) return {};
    }

    // Real and imaginary part are unknowns of their own: [A -B; B A].
    std::vector<double> real = s.matrixOf(area, 0), imaginary(size * size, 0);
    const auto add = [&](std::vector<double> &matrix, std::size_t row, Node n, double value) {
      if (n != ground) matrix[row * size + s.column[n]] += value;
    };
    for (const Element *e : area.elements) {
      if (e->stores()) {
        const std::size_t row = e->column;
        std::fill_n(real.begin() + static_cast<std::ptrdiff_t>(row * size), size, 0.0);
        if (e->kind == Element::Kind::Capacitor) real[row * size + row] = -1;
        else {
          add(real, row, e->a, 1 / e->value);
          add(real, row, e->b, -1 / e->value);
          if (e->mutual != 0) add(real, row, e->c, e->mutual), add(real, row, e->d, -e->mutual);
        }
      }
      if (!e->isCurved()) continue;
      const Element::Tangent &t = e->tangent;
      const auto stamp = [&](Node at, double share, double leaks) {
        if (at == ground) return;
        add(real, s.column[at], e->a, share * t.slope + leaks);
        add(real, s.column[at], e->b, -share * (t.slope + t.gateSlope) - leaks);
        if (t.gateSlope != 0) add(real, s.column[at], e->c, share * t.gateSlope);
      };
      stamp(e->a, e->shareA, kLeak);
      stamp(e->b, e->shareB, -kLeak);
      if (e->shareC != 0) stamp(e->c, e->shareC, 0);
    }

    std::vector<std::complex<double>> answer;
    std::vector<double> both(4 * size * size), right(2 * size, 0.0), x;
    right[in->column] = 1;
    LinearSystem system;
    std::shared_ptr<const SparsePlan> plan;
    for (const double frequency : hertz) {
      const double turning = 2 * std::numbers::pi * frequency;
      std::fill(imaginary.begin(), imaginary.end(), 0.0);
      for (const Element *e : area.elements) {
        if (e->kind == Element::Kind::Capacitor) add(imaginary, e->column, e->a, turning * e->value), add(imaginary, e->column, e->b, -turning * e->value);
        if (e->kind == Element::Kind::Inductor) imaginary[e->column * size + e->column] = -turning;
      }
      for (std::size_t row = 0; row < size; ++row)
        for (std::size_t c = 0; c < size; ++c) {
          const double a = real[row * size + c], b = imaginary[row * size + c];
          both[row * 2 * size + c] = a;
          both[row * 2 * size + size + c] = -b;
          both[(size + row) * 2 * size + c] = b;
          both[(size + row) * 2 * size + size + c] = a;
        }
      if (!system.factor(both, 2 * size, plan) || !system.solve(right, x)) return {};
      const auto at = [&](Node n) { return n == ground || !inArea(n) ? std::complex<double>() : std::complex<double>(x[s.column[n]], x[size + s.column[n]]); };
      answer.push_back(at(high) - at(low));
    }
    return answer;
  }
  return {};
}

Solution solve(std::span<const Part> parts, std::uint32_t netCount) {
  Simulator simulator;
  simulator.setCircuit({parts.begin(), parts.end()}, netCount);
  return simulator.solution();
}

} // namespace analog
