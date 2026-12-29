// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/components.h"
#include "io/bridge.h"
#include "mcu/program.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <string>

// A circuit with programs, for tests: both engines and the bridge between them.
namespace test {

inline constexpr std::uint32_t kOpen = io::Circuit::kOpen;

inline const core::Registry &registry() {
  static const core::Registry all = [] {
    core::Registry r;
    core::registerComponents(r);
    return r;
  }();
  return all;
}

// Pins of the supply, counted on the drawings of the boards.
struct Supply {
  std::uint32_t ground, volts3, volts5;
};
inline const std::map<std::string, Supply> kSupplies{{"esp32", {13, 29, 14}}, {"esp32s3", {42, 0, 20}}, {"esp32c3", {29, 2, 13}}, {"esp32c3mini", {6, 5, 7}}, {"esp32c6", {27, 0, 13}}, {"esp32s2", {21, 0, 19}}};

struct Bench {
  io::Circuit circuit;
  std::optional<core::Simulator> digital;
  analog::Simulator analog;
  io::Bridge bridge;
  io::Boards boards;
  io::Boards::Programs programs;
  double longest = 8e-3;

  explicit Bench(std::uint32_t digitalNets = 0) { circuit.digitalNets = circuit.netCount = digitalNets; }
  std::size_t part(const char *type, std::vector<std::uint32_t> nets, std::vector<double> values = {}, double setting = 0) {
    const analog::PartType *found = analog::findPartType(type);
    REQUIRE(found);
    if (values.empty())
      for (const analog::Parameter &p : found->parameters) values.push_back(p.standard);
    for (const std::uint32_t net : nets)
      if (net != kOpen) circuit.netCount = std::max(circuit.netCount, net + 1);
    circuit.analogParts.push_back({found, std::move(values), setting, std::move(nets)});
    circuit.analogItems.push_back(static_cast<io::ItemId>(1000 + circuit.analogItems.size()));
    return circuit.analogParts.size() - 1;
  }
  // GPIO numbers with their nets; -1 is ground, -2 is 3V3, -3 is EN, -4 is 5V.
  io::ItemId board(const std::string &program, const std::vector<std::pair<int, std::uint32_t>> &wires, const char *name = "esp32") {
    const io::BoardType *type = io::findBoard(name);
    REQUIRE(type);
    const Supply supply = kSupplies.at(name);
    std::vector<std::uint32_t> nets(type->pins.size(), kOpen);
    for (const auto &[gpio, net] : wires)
      nets.at(gpio == -1 ? supply.ground : gpio == -2 ? supply.volts3 : gpio == -3 ? type->enable : gpio == -4 ? supply.volts5 : static_cast<std::size_t>(std::find(type->pins.begin(), type->pins.end(), gpio) - type->pins.begin())) = net;
    const io::ItemId id = circuit.analogItems.at(part(name, nets));
    const mcu::Compiled result = mcu::compile(program, type->board);
    if (!result.errors.empty()) FAIL(result.errors[0].line << ": " << result.errors[0].text);
    programs[id] = result.program;
    return id;
  }
  void apply() {
    std::vector<analog::Part> parts = circuit.analogParts;
    for (analog::Part &p : bridge.parts(*digital)) parts.push_back(std::move(p));
    boards.drive(parts);
    analog.setCircuit(std::move(parts), circuit.netCount);
    bridge.takeVoltages(*digital, analog);
    boards.takeLevels(analog);
  }
  void start() {
    digital.emplace(io::buildNetlist(circuit, registry()));
    bridge = io::Bridge(circuit, registry());
    boards.set(circuit, programs, 0);
    analog.setLongestStep(longest);
    apply();
    bridge.restart(*digital, analog);
  }
  void run(double seconds, const std::function<void(double)> &observe = {}, const std::function<bool()> &goOn = {}) {
    bridge.run(*digital, analog, seconds, {1000, observe, goOn, &boards});
    REQUIRE(analog.solution().faults.empty());
  }
  void set(std::size_t p, double setting) {
    circuit.analogParts[p].setting = setting;
    apply();
  }
  std::string output(io::ItemId id) { return boards.machine(id)->takeOutput(); }
  double volts(std::uint32_t n) const { return analog.solution().voltages.at(n).value_or(std::numeric_limits<double>::quiet_NaN()); }
  // Moves a slider: the number is what it stands for afterwards.
  void feel(std::size_t p, std::size_t slider, double value) {
    analog::Part &part = circuit.analogParts[p];
    const analog::Quantity &q = part.type->quantityOf(slider);
    const double place = q.powers ? std::log(value / q.low) / std::log(q.high / q.low) : (value - q.low) / (q.high - q.low);
    part.more.resize(part.type->more.size());
    (slider == 0 ? part.setting : part.more[slider - 1]) = place;
    if (digital) apply();
  }
  // What a slider stands for now.
  double felt(std::size_t p, std::size_t slider) const {
    const analog::Part &part = circuit.analogParts[p];
    const analog::Quantity &q = part.type->quantityOf(slider);
    const double place = slider == 0 ? part.setting : part.more.at(slider - 1);
    return q.powers ? q.low * std::pow(q.high / q.low, place) : q.low + (q.high - q.low) * place;
  }
  double amps(std::size_t p, std::size_t pin = 0) const { return analog.solution().parts.at(p).currents.at(pin); }
};

} // namespace test
