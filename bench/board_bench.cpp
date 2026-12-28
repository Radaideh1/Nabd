// SPDX-License-Identifier: GPL-3.0-or-later
// How fast programs run in a circuit. Results in docs/performance.md.
#include "io/bridge.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace {

struct Case {
  const char *name, *program;
  bool filtered; // GPIO 4 with a resistor and a capacitor instead of an LED
};
constexpr Case kCases[] = {
    {"blink", "void setup() { pinMode(4, OUTPUT); } void loop() { digitalWrite(4, HIGH); delay(500); digitalWrite(4, LOW); delay(500); }", false},
    {"asks a button all the time", "void setup() { pinMode(4, OUTPUT); pinMode(5, INPUT_PULLUP); } void loop() { digitalWrite(4, digitalRead(5)); }", false},
    {"the same with a capacitor that charges", "void setup() { analogWrite(4, 99); pinMode(5, INPUT_PULLUP); } int n; void loop() { if (digitalRead(5)) n++; }", true},
    {"measures all the time", "int v; void setup() { } void loop() { v = analogRead(34); }", false},
    {"PWM of 1 kHz on an LED", "void setup() { analogWrite(4, 99); } void loop() { delay(1000); }", false},
    {"PWM of 5 kHz on an LED", "void setup() { ledcAttach(4, 5000, 8); ledcWrite(4, 99); } void loop() { delay(1000); }", false},
    {"PWM of 1 kHz on a capacitor", "void setup() { analogWrite(4, 99); } void loop() { delay(1000); }", true},
    {"calculates all the time", "float x = 1; void setup() { } void loop() { for (int i = 0; i < 1000; i++) x = x * 1.0001 + i; }", false},
};

} // namespace

int main() {
  constexpr std::uint32_t kOpen = io::Circuit::kOpen;
  const core::Registry registry;
  bool good = true;
  for (const Case &test : kCases) {
    const io::BoardType *type = io::findBoard("esp32");
    const mcu::Compiled compiled = mcu::compile(test.program, type->board);
    io::Circuit c;
    c.netCount = 3;
    std::vector<std::uint32_t> nets(type->pins.size(), kOpen);
    nets[13] = 0;
    nets[25] = 1; // GPIO 4
    c.analogParts.push_back({analog::findPartType("esp32"), {}, 0, nets});
    c.analogParts.push_back({analog::findPartType("resistor"), {test.filtered ? 10e3 : 220.0}, 0, {1, 2}});
    if (test.filtered) c.analogParts.push_back({analog::findPartType("capacitor"), {1e-6}, 0, {2, 0}});
    else c.analogParts.push_back({analog::findPartType("lightdiode"), {2, 0.03}, 0, {2, 0}});
    c.analogItems = {1, 2, 3};
    core::Simulator digital(io::buildNetlist(c, registry));
    io::Bridge bridge(c, registry);
    io::Boards boards;
    boards.set(c, {{1, compiled.program}}, 0);
    analog::Simulator analog;
    analog.setLongestStep(8e-3);
    analog.setCircuit(c.analogParts, c.netCount);
    boards.takeLevels(analog.solution());
    bridge.restart(digital, analog);
    constexpr double kSeconds = 0.5;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 30; ++i) bridge.run(digital, analog, kSeconds / 30, {1000, {}, {}, &boards});
    const double needed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    good = good && analog.time() > kSeconds * 0.95 && !boards.machine(1)->error();
    std::printf("%-40s %8.1f ms for each second\n", test.name, needed / kSeconds * 1000);
  }
  return good ? EXIT_SUCCESS : EXIT_FAILURE;
}
