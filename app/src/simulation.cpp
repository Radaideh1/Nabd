// SPDX-License-Identifier: GPL-3.0-or-later
#include "simulation.h"

#include "analog/value_text.h"
#include "core/components.h"
#include "io/project_file.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <utility>

namespace app {
namespace {

using core::Logic;

constexpr int kFrameMs = 16;
constexpr int kMaxSliceMs = 12;                 // work per frame
constexpr double kMaxCatchUp = 0.1;             // seconds, after the window was blocked
constexpr std::uint64_t kEventsPerCheck = 5000; // events between two looks at the time
constexpr core::Tick kFirstCheck = 200;         // ticks
constexpr int kStepsPerCheck = 20;              // of the analog engine, between two looks at the time
constexpr double kStepSeconds = 0.02;          // on the wall, for a single step of an analog circuit
constexpr double kSpansPerSecond = 250;         // of the recorded curves, per second on the wall
constexpr double kMaxPeriodsPerSecond = 100;    // of the fastest wave with automatic speed
constexpr std::size_t kMaxTalks = 1000;
constexpr std::size_t kMaxOutput = 60'000;      // bytes of Serial output that are kept
constexpr unsigned kLastKey = 15, kSliderEnd = 100, kSliderStep = 10;

Simulation::Problem problemOf(analog::Fault::Kind kind) {
  switch (kind) {
  case analog::Fault::Kind::MissingGround: return Simulation::Problem::MissingGround;
  case analog::Fault::Kind::ShortCircuit: return Simulation::Problem::ShortCircuit;
  case analog::Fault::Kind::NoCurrentPath: return Simulation::Problem::NoCurrentPath;
  case analog::Fault::Kind::Unsolvable: break;
  }
  return Simulation::Problem::Unsolvable;
}

bool isPosition(const std::string &type) {
  const analog::PartType *part = analog::findPartType(type);
  return type == "switch" || type == "button" || type == "pulser" || (part && (part->setting == analog::Setting::Switch || part->setting == analog::Setting::Button));
}
std::size_t numbersOf(const std::string &type) { // how many of them one can choose
  const analog::PartType *part = analog::findPartType(type);
  return part ? part->sliders() : type == "hexkey" ? 1 : 0;
}

} // namespace

Simulation::Simulation(QObject *parent) : QObject(parent), nextCheck_(kFirstCheck) {
  core::registerComponents(registry_);
  timer_.setInterval(kFrameMs);
  timer_.setTimerType(Qt::PreciseTimer);
  connect(&timer_, &QTimer::timeout, this, [this] { advance(static_cast<double>(sinceTick_.restart()) / 1000); });
}

void Simulation::setDocument(const io::Document &doc) {
  // An id can come back as another component after an undo.
  const auto gone = [&](io::ItemId id) {
    const auto it = doc.components.find(id);
    return it == doc.components.end() || !isPosition(it->second.type);
  };
  std::erase_if(positions_, [&](const auto &p) { return gone(p.first); });
  std::erase_if(released_, gone);
  std::erase_if(keys_, [&](const auto &k) { return !doc.components.contains(k.first); });
  std::erase_if(numbers_, [&](const auto &n) {
    const auto it = doc.components.find(n.first.first);
    return it == doc.components.end() || n.first.second >= numbersOf(it->second.type);
  });
  takePrograms(doc);
  takeMemories(doc);
  try {
    io::Circuit next = io::findCircuit(doc, registry_);
    io::Bridge bridge(next, registry_);
    const bool sameParts = simulator_ && next.parts == circuit_.parts && next.digitalNets == circuit_.digitalNets && bridge.nets() == bridge_.nets();
    if (!sameParts) simulator_.emplace(io::buildNetlist(next, registry_));
    circuit_ = std::move(next);
    bridge_ = std::move(bridge);
    if (!sameParts) {
      log_.clear();
      fraction_ = 0;
      for (const auto &[id, value] : positions_)
        if (const auto part = circuit_.partOf(id)) simulator_->setInput(core::ComponentId{*part}, value);
      for (const auto &[place, value] : numbers_)
        if (const auto part = circuit_.partOf(place.first)) simulator_->setNumber(core::ComponentId{*part}, value);
      setUnstable({});
    }
  } catch (const std::exception &error) {
    // The editor cannot make such a document; a damaged one just stays dark.
    qWarning("The circuit cannot be simulated: %s", error.what());
    simulator_.reset();
    log_.clear();
    circuit_ = {};
    bridge_ = {};
    setUnstable({});
  }
  checkOutputs();
  updateAnalog();
  emit valuesChanged();
}

const analog::Part *Simulation::analogPart(io::ItemId component) const {
  const auto part = circuit_.analogPartOf(component);
  return part && *part < analog_.parts().size() ? &analog_.parts()[*part] : nullptr;
}

std::vector<io::ItemId> Simulation::responseSources() const {
  std::vector<io::ItemId> items;
  for (std::size_t i = 0; i < circuit_.analogParts.size() && i < analogItems_.size(); ++i) {
    const std::string_view type = circuit_.analogParts[i].type->id;
    if (type == "sine" || type == "square" || type == "vsource" || type == "battery") items.push_back(analogItems_[i]);
  }
  // The source that is meant for this first.
  std::stable_partition(items.begin(), items.end(), [this](io::ItemId item) { return analogPart(item) && analogPart(item)->type->id == "sine"; });
  return items;
}

std::vector<io::ItemId> Simulation::responseOutputs() const {
  std::vector<io::ItemId> items;
  const std::vector<io::ItemId> sources = responseSources();
  for (std::size_t i = 0; i < circuit_.analogParts.size() && i < analogItems_.size(); ++i)
    if (circuit_.analogParts[i].type->pins == 2 && std::find(sources.begin(), sources.end(), analogItems_[i]) == sources.end()) items.push_back(analogItems_[i]);
  std::stable_partition(items.begin(), items.end(), [this](io::ItemId item) { return analogPart(item) && analogPart(item)->type->id == "voltmeter"; });
  return items;
}

std::vector<std::complex<double>> Simulation::response(io::ItemId source, io::ItemId output, std::span<const double> hertz) const {
  const auto in = circuit_.analogPartOf(source);
  const analog::Part *out = analogPart(output);
  if (!in || !out || out->nets.size() != 2) return {};
  return analog_.response(*in, out->nets[0], out->nets[1], hertz);
}

bool Simulation::hasSetting(io::ItemId component, analog::Setting setting) const {
  const auto part = circuit_.analogPartOf(component);
  return part && circuit_.analogParts[*part].type->setting == setting;
}

// --- Programs ---

void Simulation::takePrograms(const io::Document &doc) {
  const auto gone = [&](const auto &entry) {
    const auto it = doc.components.find(entry.first);
    return it == doc.components.end() || !io::findBoard(it->second.type);
  };
  std::erase_if(programs_, gone);
  std::erase_if(programOrigins_, gone);
  for (const auto &[id, component] : doc.components) {
    if (!io::findBoard(component.type)) continue;
    io::Component &origin = programOrigins_[id];
    if (programs_.contains(id) && origin.type == component.type && origin.code == component.code && origin.codeFile == component.codeFile && origin.moreCode == component.moreCode) continue;
    origin = component;
    Program &program = programs_[id];
    program.file = component.codeFile;
    translate(program, component.type, component.code, component.moreCode);
  }
}

// What a part keeps goes on while the document changes. Only another part gets what
// the project says, or one whose project says something else now.
void Simulation::takeMemories(const io::Document &doc) {
  for (const auto &[id, component] : doc.components) {
    if (!io::keepsMemory(component.type)) continue;
    const auto [origin, isNew] = memoryOrigins_.try_emplace(id, component);
    if (isNew || origin->second.type != component.type || origin->second.memory != component.memory) boards_.setMemory(id, component.memory);
    origin->second = component;
  }
}

void Simulation::erase(io::ItemId component) {
  boards_.setMemory(component, {});
  emit valuesChanged();
}

void Simulation::translate(Program &program, const std::string &type, const std::string &text, const mcu::Files &more) {
  if (program.text == text && program.more == more) return;
  const std::string file = program.file;
  program = {.text = text, .file = file, .more = more};
  if (text.find_first_not_of(" \t\r\n") == std::string::npos) return;
  mcu::Compiled result = mcu::compile(text, io::findBoard(type)->board, more);
  program.translated = std::move(result.program);
  program.errors = std::move(result.errors);
}

void Simulation::setProgramText(io::ItemId board, const std::string &text, const mcu::Files &more) {
  const auto it = programs_.find(board);
  if (it == programs_.end() || (it->second.text == text && it->second.more == more)) return;
  translate(it->second, programOrigins_.at(board).type, text, more);
  updateAnalog();
  emit valuesChanged();
}

const Simulation::Program *Simulation::program(io::ItemId board) const {
  const auto it = programs_.find(board);
  return it == programs_.end() ? nullptr : &it->second;
}

std::optional<mcu::Message> Simulation::programError(io::ItemId board) const {
  if (const Program *p = program(board); p && !p->errors.empty()) return p->errors.front();
  const mcu::Machine *machine = boards_.machine(board);
  return machine ? machine->error() : std::nullopt;
}

std::vector<mcu::Message> Simulation::programNotes(io::ItemId board) const {
  const mcu::Machine *machine = boards_.machine(board);
  return machine ? machine->notes() : std::vector<mcu::Message>();
}

void Simulation::sendToProgram(io::ItemId board, const std::string &text) {
  if (mcu::Machine *machine = boards_.machine(board)) machine->receive(text);
}

void Simulation::takeOutput() {
  for (auto &[id, program] : programs_) {
    mcu::Machine *machine = boards_.machine(id);
    if (!machine) continue;
    const std::string text = machine->takeOutput();
    program.sent += text.size();
    program.output += text;
    if (program.output.size() > 2 * kMaxOutput) program.output.erase(0, program.output.size() - kMaxOutput);
    for (mcu::Talk &talk : machine->takeTalks()) {
      if (!program.talks.empty() && mcu::join(program.talks.back(), talk)) continue;
      program.talks.push_back(std::move(talk));
      ++program.talked;
      if (program.talks.size() > kMaxTalks) program.talks.pop_front();
    }
  }
}

void Simulation::clearOutput() {
  for (auto &[id, program] : programs_) program.output.clear(), program.sent = 0, program.talks.clear(), program.talked = 0;
}

void Simulation::updateAnalog() {
  io::Boards::Programs programs;
  for (const auto &[id, program] : programs_)
    if (program.translated) programs[id] = program.translated;
  boards_.set(circuit_, programs, analog_.time());
  std::vector<analog::Part> parts = circuit_.analogParts;
  analogItems_ = circuit_.analogItems;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    if (const auto it = positions_.find(circuit_.analogItems[i]); it != positions_.end()) parts[i].setting = it->second == Logic::One ? 1 : 0;
    if (const auto it = keys_.find(circuit_.analogItems[i]); it != keys_.end()) parts[i].setting = it->second;
    for (std::size_t slider = 0; slider < parts[i].type->sliders(); ++slider)
      if (const auto it = numbers_.find({circuit_.analogItems[i], slider}); it != numbers_.end()) (slider == 0 ? parts[i].setting : parts[i].more[slider - 1]) = it->second / 100.0;
  }
  if (!bridge_.nets().empty()) {
    for (analog::Part &part : bridge_.parts(*simulator_)) parts.push_back(std::move(part));
    const std::vector<io::ItemId> items = bridge_.items();
    analogItems_.insert(analogItems_.end(), items.begin(), items.end());
  }
  const std::vector<analog::Part> undriven = parts;
  boards_.drive(parts);
  // The nets of an unchanged circuit can still have other numbers.
  if (parts != analog_.parts() || analog_.solution().voltages.size() != circuit_.netCount) {
    if (analog_.setCircuit(std::move(parts), circuit_.netCount)) {
      curves_.clear();
      analogTarget_ = 0;
      if (!boards_.empty()) { // the programs start again too
        boards_.restart(0);
        clearOutput();
        parts = undriven;
        boards_.drive(parts);
        analog_.setCircuit(std::move(parts), circuit_.netCount);
      }
    }
    applySpeed();
    restartLoads();
  }
  if (together()) {
    bridge_.restart(*simulator_, analog_);
    bridge_.takeVoltages(*simulator_, analog_);
    boards_.takeLevels(analog_);
  }
  checkProblem();
  takeProbeValues();
}

// 1, 2 or 5 times a power of ten, so that the slowest wave takes one to 2.5 seconds.
double Simulation::analogSpeed() const {
  if (chosenSpeed_) return *chosenSpeed_;
  if (!boards_.empty()) return 1; // delay(1000) is a second
  double slowest = std::numeric_limits<double>::infinity(), fastest = 0;
  for (const analog::Part &part : analog_.parts())
    for (std::size_t i = 0; i < part.values.size(); ++i)
      if (std::string_view(part.type->parameters[i].unit) == "Hz") slowest = std::min(slowest, part.values[i]), fastest = std::max(fastest, part.values[i]);
  if (fastest == 0) return 1;
  const double period = std::min({1.0, 1 / slowest, kMaxPeriodsPerSecond / fastest}) * (1 + 1e-9);
  const double power = std::pow(10, std::floor(std::log10(period)));
  return power * (period >= 5 * power ? 5 : period >= 2 * power ? 2 : 1);
}

void Simulation::setAnalogSpeed(std::optional<double> speed) {
  chosenSpeed_ = speed;
  applySpeed();
}

void Simulation::applySpeed() {
  analogTarget_ = analog_.time();
  analog_.setLongestStep(analogSpeed() * kFrameMs / 1000 / 2); // two in a frame, to look smooth
  curves_.setSpan(analogSpeed() / kSpansPerSecond);
}

bool Simulation::hasVoltageCurve(io::ItemId component) const {
  for (const Probe &probe : curves_.probes())
    if (probe.item == component && probe.quantity == Probe::Quantity::Voltage) return true;
  return false;
}

void Simulation::setProbes(const std::vector<Probe> &probes) {
  const std::vector<Probe> before = curves_.probes();
  curves_.setProbes(probes);
  takeProbeValues();
  if (curves_.probes() != before) emit valuesChanged(); // the parts show their + side
}

void Simulation::takeProbeValues() {
  if (curves_.probes().empty()) return;
  probeValues_.clear();
  const analog::Solution &solution = analog_.solution();
  for (const Probe &probe : curves_.probes()) {
    std::optional<double> value;
    if (const auto part = circuit_.analogPartOf(probe.item)) {
      const analog::PartResult &result = solution.parts.at(*part);
      if (probe.quantity == Probe::Quantity::Voltage) value = result.voltage();
      else if (!result.currents.empty()) value = result.currents[0];
    } else {
      value = wireVoltage(probe.item);
    }
    probeValues_.push_back(value.value_or(std::numeric_limits<double>::quiet_NaN()));
  }
  curves_.add(analog_.time(), probeValues_);
}

void Simulation::checkProblem() {
  const analog::Solution &solution = analog_.solution();
  causes_.clear();
  Problem problem = Problem::None;
  if (!solution.faults.empty()) {
    const analog::Fault::Kind kind = solution.faults.front().kind; // one message at a time
    problem = problemOf(kind);
    for (const analog::Fault &fault : solution.faults)
      if (fault.kind == kind)
        for (const std::size_t part : fault.parts) causes_.insert(analogItems_[part]);
  }
  if (problem == Problem::None && !overloaded_.empty()) {
    const bool board = std::any_of(overloaded_.begin(), overloaded_.end(), [this](io::ItemId id) { return programs_.contains(id); });
    problem = board ? Problem::BoardOverload : Problem::Overload;
    causes_ = overloaded_;
  }
  if (problem == problem_) return;
  problem_ = problem;
  emit problemChanged(problem);
}

double Simulation::load(io::ItemId component) const {
  const auto part = circuit_.analogPartOf(component);
  return part && *part < loads_.size() ? loads_[*part] : 0;
}

void Simulation::restartLoads() {
  overloaded_.clear();
  loads_.assign(analog_.parts().size(), 0);
  loadSums_ = loads_;
  currents_.assign(loads_.size(), {});
  for (std::size_t i = 0; i < loads_.size(); ++i)
    if (analog_.parts()[i].type->manyLights) currents_[i].assign(analog_.parts()[i].type->pins, 0);
  currentSums_ = currents_;
  loadTime_ = 0;
  takeLoads(1);
  showLoads();
}

// Counts the values of this moment for so long.
void Simulation::takeLoads(double seconds) {
  loadTime_ += seconds;
  for (auto &[id, program] : programs_)
    if (const mcu::Machine *machine = boards_.machine(id)) {
      const io::BoardType &board = *io::findBoard(programOrigins_.at(id).type);
      if (board.led == io::kNoGpio) {
        const mcu::Machine::Color c = machine->color();
        const std::array<std::uint8_t, 3> now{c.red, c.green, c.blue};
        for (std::size_t i = 0; i < 3; ++i) program.colorSum[i] += seconds * now[i] / 255.0;
        continue;
      }
      const mcu::PinState &pin = machine->pin(board.led);
      if (!pin.drives()) continue;
      const double high = pin.volts <= 0 ? 0 : pin.mode == mcu::PinState::Mode::Pulses ? pin.duty : 1;
      program.lightSum += seconds * (board.ledOnLow ? 1 - high : high);
    }
  for (std::size_t i = 0; i < loads_.size(); ++i)
    if (const analog::Part &part = analog_.parts()[i]; part.type->load) loadSums_[i] += seconds * part.type->load(part, analog_.solution().parts[i]);
  for (std::size_t i = 0; i < loads_.size(); ++i)
    if (const std::vector<double> &now = analog_.solution().parts[i].currents; !now.empty())
      for (std::size_t pin = 0; pin < currentSums_[i].size(); ++pin) currentSums_[i][pin] += seconds * now[pin];
}

void Simulation::turnMotors(double seconds) {
  constexpr double kFastest = 3; // turns in a second that the eye can follow
  for (std::size_t i = 0; i < circuit_.analogParts.size(); ++i) {
    const analog::Part &part = analog_.parts()[i];
    if (const auto speed = boards_.speed(circuit_.analogItems[i], analog_.time())) {
      double &turn = turns_[circuit_.analogItems[i]];
      turn = std::fmod(turn + 360 * seconds * std::clamp(*speed / 60, -kFastest, kFastest), 360);
      continue;
    }
    if (std::string_view(part.type->readingUnit) != "rpm" && std::string_view(part.type->readingUnit) != "L/min") continue;
    const double speed = part.type->reading(part, analog_.solution().parts[i]).value_or(0);
    const double full = part.values[1]; // the speed at the rated voltage
    double &turn = turns_[circuit_.analogItems[i]];
    turn = std::fmod(turn + 360 * seconds * kFastest * std::clamp(speed / full, -1.0, 1.0), 360);
  }
}

void Simulation::describe(io::ItemId component, std::string &chosen, bool &moved, double &turn, std::vector<double> &currents) const {
  const analog::Part *part = analogPart(component);
  if (!part) return;
  if (const Program *p = program(component)) {
    if (const auto error = programError(component)) chosen = !error->file.empty() ? tr("error in %1").arg(QString::fromStdString(error->file)).toStdString() : error->line > 0 ? tr("error, line %1").arg(error->line).toStdString() : tr("error").toStdString();
    else if (!p->translated) chosen = tr("no program").toStdString();
    else chosen = p->file.empty() ? tr("program").toStdString() : p->file.substr(p->file.find_last_of('/') + 1);
  }
  const std::size_t index = *circuit_.analogPartOf(component);
  if (part->type->quantity.unit[0] != 0)
    for (std::size_t i = 0; i < part->type->sliders(); ++i) {
      const analog::Quantity &q = part->type->quantityOf(i);
      if (i > 0) chosen += '\n';
      if (q.named) chosen += QCoreApplication::translate("Values", q.name).toStdString() + ' ';
      chosen += analog::formatPlain(analog::chosen(*part, i), q.unit);
    }
  moved = analog_.solution().parts[index].moved;
  if (const auto it = turns_.find(component); it != turns_.end()) turn = it->second;
  if (const auto stands = boards_.turn(component, analog_.time())) turn = *stands;
  if (index < currents_.size()) currents = currents_[index];
}

void Simulation::showLoads() {
  if (loadTime_ <= 0) return;
  for (auto &[id, program] : programs_) {
    program.light = std::exchange(program.lightSum, 0.0) / loadTime_;
    const std::array<double, 3> color = std::exchange(program.colorSum, {});
    const double most = *std::max_element(color.begin(), color.end());
    program.color.reset();
    if (most <= 0) continue;
    program.light = std::pow(std::min(1.0, most / loadTime_), 0.4); // a quarter of the light looks like more than half
    const auto part = [&](std::size_t i) { return static_cast<int>(std::lround(255 * color[i] / most)); };
    program.color = qRgb(part(0), part(1), part(2));
  }
  for (std::size_t i = 0; i < loads_.size(); ++i) {
    loads_[i] = std::exchange(loadSums_[i], 0.0) / loadTime_;
    // Stays marked until something is changed, so that it can be read.
    if (loads_[i] > 1) overloaded_.insert(analogItems_[i]);
    for (std::size_t pin = 0; pin < currents_[i].size(); ++pin) currents_[i][pin] = std::exchange(currentSums_[i][pin], 0.0) / loadTime_;
  }
  loadTime_ = 0;
}

void Simulation::checkOutputs() {
  const bool joined = io::hasJoinedOutputs(circuit_, registry_);
  if (joined == outputsJoined_) return;
  outputsJoined_ = joined;
  emit outputsJoinedChanged(joined);
}

void Simulation::clear() {
  simulator_.reset();
  log_.clear();
  circuit_ = {};
  bridge_ = {};
  positions_.clear();
  numbers_.clear();
  turns_.clear();
  programs_.clear();
  programOrigins_.clear();
  memoryOrigins_.clear();
  released_.clear();
  keys_.clear();
  fraction_ = 0;
  setUnstable({});
  checkOutputs();
  updateAnalog();
  boards_.forgetAll();
}

io::Document Simulation::withSwitchPositions(io::Document doc) const {
  for (auto &[id, component] : doc.components) {
    if (component.type == "switch" || hasSetting(id, analog::Setting::Switch))
      if (const auto position = inputPosition(id)) component.params.initial = *position;
    for (auto it = numbers_.lower_bound({id, 0}); it != numbers_.end() && it->first.first == id; ++it) {
      component.params.data.resize(std::max(component.params.data.size(), it->first.second + 1));
      component.params.data[it->first.second] = static_cast<std::uint8_t>(it->second);
    }
    if (const Program *p = program(id)) component.code = p->text, component.moreCode = p->more;
    if (io::keepsMemory(component.type)) component.memory = memory(id);
  }
  return doc;
}

// --- Values ---

std::optional<Logic> Simulation::wireValue(io::ItemId wire) const {
  const auto it = circuit_.wireNets.find(wire);
  if (!simulator_ || it == circuit_.wireNets.end() || it->second >= circuit_.digitalNets) return std::nullopt;
  return simulator_->net(core::NetId{it->second});
}

std::optional<Logic> Simulation::junctionValue(io::ItemId junction) const {
  const auto it = circuit_.junctionNets.find(junction);
  if (!simulator_ || it == circuit_.junctionNets.end() || it->second >= circuit_.digitalNets) return std::nullopt;
  return simulator_->net(core::NetId{it->second});
}

std::optional<Logic> Simulation::pinValue(io::ItemId component, std::uint32_t pin) const {
  const auto part = circuit_.partOf(component);
  if (!simulator_ || !part || pin >= circuit_.parts[*part].nets.size()) return std::nullopt;
  return simulator_->pin(core::ComponentId{*part}, pin);
}

std::optional<double> Simulation::wireVoltage(io::ItemId wire) const {
  const auto it = circuit_.wireNets.find(wire);
  if (it == circuit_.wireNets.end()) return std::nullopt;
  const auto &shared = bridge_.nets();
  if (it->second < circuit_.digitalNets && !std::binary_search(shared.begin(), shared.end(), it->second)) return std::nullopt;
  return analog_.solution().voltages.at(it->second);
}

void Simulation::phoneConnect(std::uint32_t board) {
  boards_.wireless().network().bluetooth().connect(net::Bluetooth::kPhone, board, std::llround(analog_.time() * 1e9));
}
void Simulation::phoneDisconnect() { boards_.wireless().network().bluetooth().disconnect(net::Bluetooth::kPhone, std::llround(analog_.time() * 1e9)); }
void Simulation::phoneWrite(int value, const std::string &bytes) {
  boards_.wireless().network().bluetooth().write(net::Bluetooth::kPhone, value, bytes, std::llround(analog_.time() * 1e9));
}

void Simulation::browse(const std::string &address, std::optional<std::string> form) {
  boards_.wireless().browse(address, analog_.time(), std::move(form));
  emit valuesChanged();
}

std::string Simulation::reading(io::ItemId component) const {
  const analog::Part *part = analogPart(component);
  if (const auto turn = boards_.turn(component, analog_.time())) {
    // A servo has 180 degrees, a stepper motor counts all of them, with parts.
    const bool servo = hasPower(component).has_value();
    const double shown = servo ? std::round(*turn) : std::round(*turn * 10) / 10;
    return QString::number(shown == 0 ? 0 : shown, 'f', servo ? 0 : 1).toStdString() + "\u00B0";
  }
  if (const auto speed = boards_.speed(component, analog_.time())) {
    const double shown = std::round(*speed);
    return QString::number(shown == 0 ? 0 : shown, 'f', 0).toStdString() + " rpm";
  }
  if (!part || !part->type->reading) return {};
  const auto value = part->type->reading(*part, analog_.solution().parts.at(*circuit_.analogPartOf(component)));
  const std::string_view unit = part->type->readingUnit;
  return !value ? std::string() : unit == "V" || unit == "A" ? analog::formatReading(*value, unit) : analog::formatPlain(*value, unit);
}

QString Simulation::details(io::ItemId component) const {
  const analog::Part *part = analogPart(component);
  if (io::findNetworkPart(part ? part->type->id : std::string_view())) return tr("Double-click to change it");
  if (!part || part->type->pins < 2) return {};
  if (const Program *p = program(component)) return p->translated ? tr("Double-click for its program and what it sends") : tr("Double-click to choose its program");
  const analog::PartResult &result = analog_.solution().parts.at(*circuit_.analogPartOf(component));
  QStringList list;
  const auto add = [&list](double value, const char *unit) { list << QString::fromStdString(analog::formatReading(std::abs(value), unit)); };
  // With a sign, because it tells an NPN from a PNP.
  for (const analog::Measure &m : part->type->measures) {
    const bool current = m.from == analog::Part::kOpen;
    if (result.currents.empty() || (!current && (!result.voltages[m.pin] || !result.voltages[m.from]))) continue;
    const double value = current ? result.currents[m.pin] : *result.voltages[m.pin] - *result.voltages[m.from];
    list << QString("%1 = %2").arg(m.name, QString::fromStdString(analog::formatReading(value, current ? "A" : "V")));
  }
  if (const auto voltage = result.voltage(); voltage && part->type->measures.empty()) add(*voltage, "V");
  if (part->type->pins == 2 && !result.currents.empty()) add(result.currents[0], "A");
  if (const auto power = result.power()) add(*power, "W");
  if (hasPower(component) == false) {
    const devices::DeviceType &type = *devices::findDeviceType(part->type->id);
    list.prepend(tr("No supply: it needs %1 to %2 V").arg(type.lowest).arg(type.highest));
  }
  if (const std::string_view trouble = boards_.trouble(component, analog_.time()); !trouble.empty())
    list.prepend(QCoreApplication::translate("Devices", std::string(trouble).c_str()));
  if (const auto shown = picture(component); shown && shown->on < 0.2) list.prepend(tr("Nothing can be seen: it needs 5 V and more contrast"));
  for (std::size_t i = 0; i < part->type->sliders(); ++i) {
    const analog::Quantity &q = part->type->quantityOf(i);
    list << (q.unit[0] == 0 ? QString("%1 %").arg(std::lround(part->setting * 100))
                            : QString("%1 = %2").arg(QCoreApplication::translate("Values", q.name), QString::fromStdString(analog::formatPlain(analog::chosen(*part, i), q.unit))));
  }
  return list.join(", ");
}

std::optional<std::uint32_t> Simulation::wireNet(io::ItemId wire) const {
  const auto it = circuit_.wireNets.find(wire);
  return it == circuit_.wireNets.end() ? std::nullopt : std::optional(it->second);
}

std::optional<std::uint32_t> Simulation::pinNet(io::ItemId component, std::uint32_t pin) const {
  const auto part = circuit_.partOf(component);
  if (!part || pin >= circuit_.parts[*part].nets.size() || circuit_.parts[*part].nets[pin] == io::Circuit::kOpen) return std::nullopt;
  return circuit_.parts[*part].nets[pin];
}

void Simulation::record(const std::set<std::uint32_t> &nets) {
  if (!simulator_) return;
  std::vector<core::NetId> watched;
  for (const std::uint32_t net : nets) watched.push_back(core::NetId{net});
  simulator_->watch(watched);
  log_.setNets(nets, *simulator_);
}

bool Simulation::hasType(io::ItemId component, const char *type) const {
  const auto part = circuit_.partOf(component);
  return part && circuit_.parts[*part].type == type;
}

std::optional<Logic> Simulation::inputPosition(io::ItemId component) const {
  const auto it = positions_.find(component);
  if (hasSetting(component, analog::Setting::Button)) return it != positions_.end() ? it->second : Logic::Zero;
  if (hasSetting(component, analog::Setting::Switch))
    return it != positions_.end() ? it->second : core::fromBool(circuit_.analogParts[*circuit_.analogPartOf(component)].setting != 0);
  if (!hasType(component, "switch") && !isButton(component)) return std::nullopt;
  return it != positions_.end() ? it->second : circuit_.parts[*circuit_.partOf(component)].params.initial;
}

std::vector<unsigned> Simulation::numbers(io::ItemId component) const {
  std::vector<unsigned> all;
  if (const auto held = keys_.find(component); held != keys_.end()) return {held->second};
  if (hasSetting(component, analog::Setting::Slider)) {
    const analog::Part &part = circuit_.analogParts[*circuit_.analogPartOf(component)];
    all.push_back(static_cast<unsigned>(std::lround(part.setting * 100)));
    for (const double more : part.more) all.push_back(static_cast<unsigned>(std::lround(more * 100)));
  } else if (hasType(component, "hexkey")) {
    const auto &data = circuit_.parts[*circuit_.partOf(component)].params.data;
    all.push_back(data.empty() ? 0 : data[0]);
  }
  for (std::size_t i = 0; i < all.size(); ++i)
    if (const auto it = numbers_.find({component, i}); it != numbers_.end()) all[i] = it->second;
  return all;
}

std::optional<unsigned> Simulation::number(io::ItemId component) const {
  const std::vector<unsigned> all = numbers(component);
  return all.empty() ? std::nullopt : std::optional(all[0]);
}

bool Simulation::wireUnstable(io::ItemId wire) const {
  const auto it = circuit_.wireNets.find(wire);
  return it != circuit_.wireNets.end() && unstableNets_.contains(it->second);
}

// --- Inputs ---

void Simulation::setInput(io::ItemId component, Logic value) {
  positions_[component] = value;
  if (const auto part = circuit_.partOf(component); part && simulator_) simulator_->setInput(core::ComponentId{*part}, value);
  else updateAnalog();
  emit valuesChanged();
}

void Simulation::toggle(io::ItemId component) {
  if (hasType(component, "switch") || hasSetting(component, analog::Setting::Switch))
    setInput(component, *inputPosition(component) == Logic::One ? Logic::Zero : Logic::One);
}

void Simulation::pressButton(io::ItemId component) {
  if (!isButton(component)) return;
  released_.erase(component);
  setInput(component, Logic::One);
}

// A quick click can be over before the simulation has run at all. The button
// therefore goes up only after the next slice or step has seen it down.
void Simulation::releaseButton(io::ItemId component) {
  if (isButton(component) || keys_.contains(component)) released_.insert(component);
}

void Simulation::pressKey(io::ItemId component, unsigned key) {
  if (!hasKeys(component) || key < 1 || key > 16) return;
  released_.erase(component);
  keys_[component] |= 1u << (key - 1);
  updateAnalog();
  emit valuesChanged();
}

void Simulation::chooseNumber(io::ItemId component, unsigned number, std::size_t slider) {
  if (hasKeys(component) || slider >= numbers(component).size() || number > (hasSetting(component, analog::Setting::Slider) ? kSliderEnd : kLastKey)) return;
  numbers_[{component, slider}] = number;
  if (const auto part = circuit_.partOf(component); part && simulator_) simulator_->setNumber(core::ComponentId{*part}, number);
  else updateAnalog();
  emit valuesChanged();
}

void Simulation::choose(io::ItemId component, const Choice &choice) {
  const auto now = numbers(component);
  if (choice.slider >= now.size()) return;
  const int before = static_cast<int>(now[choice.slider]), end = static_cast<int>(kSliderEnd);
  if (choice.by != 0) return chooseNumber(component, static_cast<unsigned>(((before + choice.by) % end + end) % end), choice.slider);
  chooseNumber(component, choice.again && now[choice.slider] == choice.number ? 0 : choice.number, choice.slider);
}

// From the last one back to 0.
void Simulation::nextNumber(io::ItemId component) {
  const auto now = this->number(component);
  if (!now || hasKeys(component)) return;
  if (hasSetting(component, analog::Setting::Slider)) chooseNumber(component, *now >= kSliderEnd ? 0 : std::min(kSliderEnd, *now + kSliderStep));
  else chooseNumber(component, *now >= kLastKey ? 0 : *now + 1);
}

// --- Running ---

void Simulation::setRunning(bool on) {
  if (on == running()) return;
  sinceTick_.restart();
  on ? timer_.start() : timer_.stop();
  emit runningChanged(on);
}

void Simulation::setClockFrequency(double hertz) { clockFrequency_ = hertz; }

void Simulation::reset() {
  if (simulator_) {
    simulator_->reset();
    log_.restart(*simulator_);
  }
  fraction_ = 0;
  setUnstable({});
  analog_.restart();
  analogTarget_ = 0;
  curves_.clear();
  boards_.restart(0);
  clearOutput();
  if (!together()) {
    restartLoads();
    checkProblem();
    takeProbeValues();
  } else {
    updateAnalog(); // the outputs do not drive yet
  }
  emit valuesChanged();
}

void Simulation::step() {
  setRunning(false);
  if (together()) {
    advanceTogether(kStepSeconds);
    turnMotors(kStepSeconds);
    raiseButtons(true);
    emit valuesChanged();
    return;
  }
  if (simulator_ && !circuit_.parts.empty()) {
    simulator_->stepToChange();
    afterRun();
  }
  advanceAnalog(kStepSeconds);
  turnMotors(kStepSeconds);
  raiseButtons(true);
  emit valuesChanged();
}

void Simulation::advance(double seconds) {
  seconds = std::clamp(seconds, 0.0, kMaxCatchUp);
  if (circuit_.parts.empty() && circuit_.analogParts.empty()) return;
  if (!together()) {
    advanceDigital(seconds);
    advanceAnalog(seconds);
  } else {
    advanceTogether(seconds);
  }
  turnMotors(seconds);
  raiseButtons(true);
  emit valuesChanged();
}

double Simulation::ticksPerSecond() const { return clockFrequency_ * 2 * static_cast<double>(core::Params{}.halfPeriod); }

void Simulation::advanceTogether(double seconds) {
  const std::size_t faults = analog_.solution().faults.size(), overloaded = overloaded_.size();
  QElapsedTimer work;
  work.start();
  const auto observe = [this](double length) {
    takeLoads(length);
    meter_.observe(circuit_, analog_, boards_, length);
    takeProbeValues();
  };
  // While every board is in a deep sleep nothing happens: time runs faster.
  if (boards_.allAsleep()) seconds *= 100;
  bridge_.run(*simulator_, analog_, seconds * analogSpeed(), {ticksPerSecond() / analogSpeed(), observe, [&work] { return work.elapsed() < kMaxSliceMs; }, &boards_});
  takeOutput();
  analogTarget_ = analog_.time();
  showLoads();
  if (analog_.solution().faults.size() != faults || overloaded_.size() != overloaded) checkProblem();
  afterRun();
}

void Simulation::advanceAnalog(double seconds) {
  if (circuit_.analogParts.empty()) return;
  const std::size_t faults = analog_.solution().faults.size(), overloaded = overloaded_.size();
  analogTarget_ += seconds * analogSpeed();
  // As with digital circuits: slower instead of blocking.
  QElapsedTimer work;
  work.start();
  for (int steps = 1;; ++steps) {
    const double before = analog_.time();
    if (!analog_.step(analogTarget_)) break;
    takeLoads(analog_.time() - before);
    meter_.observe(circuit_, analog_, boards_, analog_.time() - before);
    takeProbeValues();
    if (steps % kStepsPerCheck == 0 && work.elapsed() >= kMaxSliceMs) {
      analogTarget_ = analog_.time();
      break;
    }
  }
  showLoads();
  if (analog_.solution().faults.size() != faults || overloaded_.size() != overloaded) checkProblem();
}

void Simulation::advanceDigital(double seconds) {
  if (!simulator_ || circuit_.parts.empty()) return;
  const double ticks = seconds * ticksPerSecond() + fraction_;
  const core::Tick whole = static_cast<core::Tick>(ticks);
  fraction_ = ticks - static_cast<double>(whole);
  if (whole == 0) return;

  // A circuit too large for the chosen speed runs slower instead of blocking.
  const core::Tick target = simulator_->now() + whole;
  QElapsedTimer work;
  work.start();
  while (!simulator_->runUntil(target, kEventsPerCheck).reachedTime && work.elapsed() < kMaxSliceMs) {
  }
  afterRun();
}

void Simulation::raiseButtons(bool analog) {
  for (const io::ItemId id : std::set<io::ItemId>(released_))
    if (circuit_.analogPartOf(id).has_value() == analog) {
      released_.erase(id);
      if (keys_.erase(id) == 0) {
        setInput(id, Logic::Zero);
        continue;
      }
      updateAnalog();
      emit valuesChanged();
    }
}

void Simulation::afterRun() {
  log_.add(simulator_->takeChanges());
  raiseButtons(false);
  checkStability();
}

// A long unsettled time can be an oscillation or just a long signal path. A
// copy of the simulation runs ahead to tell them apart.
void Simulation::checkStability() {
  const core::Tick busy = simulator_->now() - simulator_->lastSettled();
  if (busy < kFirstCheck) {
    nextCheck_ = kFirstCheck;
    setUnstable({});
    return;
  }
  if (busy < nextCheck_ || unstable()) return;
  nextCheck_ = busy * 2;
  core::Simulator ahead = *simulator_;
  const std::uint64_t budget = std::min<std::uint64_t>(2000 + 20 * circuit_.parts.size(), 300'000);
  std::set<std::uint32_t> nets;
  for (const core::NetId net : ahead.settle(budget).changingNets) nets.insert(static_cast<std::uint32_t>(net));
  setUnstable(std::move(nets));
}

void Simulation::setUnstable(std::set<std::uint32_t> nets) {
  const bool before = unstable();
  unstableNets_ = std::move(nets);
  if (unstable() != before) emit stabilityChanged(!before);
}

} // namespace app
