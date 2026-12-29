// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bench.h"

#include <initializer_list>
#include <map>
#include <string>
#include <utility>

namespace test {

// Boards without wires, and the parts of a network, for tests.
struct WifiLab : Bench {
  io::ItemId router = 0;
  explicit WifiLab(bool withRouter = true) {
    circuit.netCount = 1;
    if (withRouter) router = item("router");
  }
  // Texts that are not named have their standard.
  io::ItemId item(const char *type, std::map<std::string, std::string> texts = {}) {
    const std::size_t p = part(type, {});
    const analog::PartType *of = circuit.analogParts[p].type;
    circuit.analogParts[p].setting = of->startsOn ? 1 : of->quantity.start / 100.0 * (of->sliders() > 0 ? 1 : 0);
    circuit.analogWords.resize(circuit.analogParts.size());
    circuit.analogWords[p].texts = std::move(texts);
    return circuit.analogItems[p];
  }
  io::ItemId sketch(const std::string &before, const std::string &setup, const std::string &loop = "delay(10);", const char *type = "esp32") {
    return board(before + "\nvoid setup() { Serial.begin(2000000); " + setup + " }\nvoid loop() { " + loop + " }", {{-1, 0}}, type);
  }
  void setting(io::ItemId id, double value) {
    for (std::size_t p = 0; p < circuit.analogItems.size(); ++p)
      if (circuit.analogItems[p] == id) circuit.analogParts[p].setting = value;
    if (digital) apply();
  }
  // What it has sent since the last time.
  std::string text(io::ItemId id) {
    if (const auto &error = boards.machine(id)->error()) return "line " + std::to_string(error->line) + ": " + error->text;
    std::string all;
    for (const char c : output(id))
      if (c != '\r') all += c;
    return all;
  }
  std::string notes(io::ItemId id) {
    std::string all;
    for (const mcu::Message &n : boards.machine(id)->notes()) all += "[" + n.text + "]";
    return all;
  }
  io::Wireless &air() { return boards.wireless(); }
};
inline const std::string kWifi = "#include <WiFi.h>\n";
inline const std::string kJoin = "WiFi.begin(\"lab\", \"secret123\"); while (WiFi.status() != WL_CONNECTED) delay(100); ";

} // namespace test
