# CLAUDE.md

Project brief for Claude Code. Read all of it before writing code.

## 1. What we are building

A desktop circuit simulator for students, inspired by the classic CircuitMaker but modern. Name: **NabdCircuit** (kept in one place, `CMakeLists.txt`).

Long-term goal: one unified learning environment, built in this order:

1. **Digital logic** (current focus)
2. **Microcontrollers** (run firmware against the simulated circuit)
3. **IoT** (ESP32, sensors, networking)

Product priorities: **accurate, fast, easy to use, free for all students.** Runs on **Windows and Linux**.

Use original icons, symbols artwork and UI. Do not copy assets from CircuitMaker or other products. Standard logic gate symbols are fine.

**Analog circuits** were added to the scope on 2026-12-28, in the five steps of section 6.

**IoT and microcontrollers** were added to the scope on 2026-12-28, in the ten steps of section 6 (I1 to I10). Phases 2 and 3 are therefore built together.

**Not in scope:** PCB design, cloud services, accounts, connections to real networks. Do not build them.

## 2. Tech stack

- C++20
- Qt 6 (Widgets, `QGraphicsView` for the editor)
- CMake + presets
- Catch2 v3 for tests
- nlohmann/json for project files
- License: GPL-3.0-or-later
- CI: GitHub Actions, build and test on Windows (MSVC) and Linux (GCC)

Check what is installed first. If Qt 6 or a compiler is missing, say exactly what to install.

## 3. Architecture

```
core/    simulation engine. Pure C++ standard library. NO Qt.
analog/  analog engine (voltages and currents). Pure C++ standard library. NO Qt, does not know core.
mcu/     interpreter for Arduino programs. Pure C++ standard library. NO Qt, does not know core or analog.
devices/ sensors and chips that talk to a program (I²C, 1-Wire). Pure C++ standard library. NO Qt, does not know core, analog or mcu.
net/     the network inside the simulator: Wi-Fi, connections, HTTP, MQTT, ESP-NOW, time. Pure C++ standard library. NO Qt, knows none of the others, never opens a real connection.
io/      document model, netlist builder, boards, load/save project files. Depends on core, analog, mcu, devices and net. NO Qt.
app/     Qt user interface. Depends on core, analog, mcu, devices, net and io.
tests/   unit tests for core, analog, mcu, devices, net and io, and tests that drive the real window.
bench/   benchmarks of the engines and of the real window (`window_bench`), results in docs/performance.md.
docs/    design notes and decisions.
```

Rules:

- `core` never knows about positions, colors or widgets. It deals in components, pins, nets and time.
- The UI edits a **document model** (components, positions, wires). A builder turns it into a simulation netlist.
- Component types live in a **registry** (id, pins, delay, evaluate function). Adding a component must not require editing the scheduler. UI symbols are registered separately in `app`.
- Analog parts are described in `analog/src/part_types.cpp` with ideal elements. Adding one must not require editing the solver.
- Boards: electrical side in `analog/src/board_types.cpp`, pins and names in `mcu/src/board.cpp`, which pin is which in `io/src/boards.cpp`, symbol in `app/src/board_symbols.cpp`.
- Sensors for programs: electrical side and sliders in `analog/src/device_types.cpp`, what they answer in `devices/src/`, symbol in `app/src/module_symbols.cpp` (displays: `display_symbols.cpp`, what moves: `movement_symbols.cpp`), Arduino library of our own in `mcu/arduino/`. What a chip keeps is said by `keeps` in its `DeviceType`, and lies in `Component::memory` (`devices/src/clocks.cpp`, `storage.cpp`). Chips on SPI and serial ports begin with `devices/src/spi.h` and `serial.h`, chips on I²C with registers of one byte with `registers.h`.
- Network: `mcu` knows only `mcu::Radio`, `io/src/wireless.cpp` joins it with `net`. Router, broker, web server and dashboard have no pins: `analog/src/network_types.cpp`, their names and topics in `Component::texts`, symbol in `app/src/network_symbols.cpp`.
- Motors that a program steers and their drivers: electrical side in `analog/src/motor_types.cpp`, logic and movement in `devices/src/motors.cpp` and `drivers.cpp`, symbol in `app/src/motor_symbols.cpp`.
- Radio and wired buses: what modules send is `devices::Waves`; `net/src/air.cpp` carries LoRa, `net/src/bluetooth.cpp` BLE, and `io/src/boards.cpp` carries frames of wired buses (CAN) between devices on the same two nets.
- Components may hold internal state (needed for flip-flops, memory and later an MCU).

## 4. Simulation engine

### 4.1 Signal values

Four states: `0`, `1`, `Z` (not driven), `X` (unknown or conflict).

Net resolution over all drivers:

- no drivers, or all `Z` → `Z`
- `Z` is ignored when another driver is present
- all remaining drivers agree → that value
- otherwise → `X`

Gate inputs treat `Z` as `X`.

- AND: any `0` → `0`; all `1` → `1`; else `X`
- OR: any `1` → `1`; all `0` → `0`; else `X`
- NOT: `0`→`1`, `1`→`0`, else `X`
- XOR: any `X` → `X`; else parity
- NAND, NOR, XNOR: inverse of the above
- Tri-state buffer: enable `1` → input; enable `0` → `Z`; else `X`

### 4.2 Scheduling

- Event-driven, with integer simulation time.
- Each component has a propagation delay of at least 1 (default 1). No zero-delay gates.
- Each time step has two phases: first apply **all** events due at time `t` and resolve the changed nets, then evaluate each affected component **once**.
- Inertial delay: each output has at most one pending event. A new evaluation that gives the pending value again leaves that event at its original time. Otherwise it cancels the pending event and schedules a new one only if the value differs from the current output.
- Deterministic: the same circuit and inputs always give the same result, independent of container or insertion order.
- On reset, outputs start at `X` and every component is evaluated once.

### 4.3 Feedback and oscillation

Feedback loops are legal (latches, ring oscillators). The engine must never hang:

- `runUntil(time, eventBudget)` returns when the time is reached or the budget is used up.
- `settle(maxEvents)` reports `Settled` or `DidNotSettle`, with the nets still changing.
- The UI runs the simulation in bounded slices and shows a warning for circuits that do not settle.

### 4.4 Performance

- Use integer ids and contiguous arrays in the hot path. No string lookups and no per-event heap allocation.
- Add a benchmark (for example a long gate chain and a 10,000 gate circuit) and record events per second in `docs/`. Measure before optimizing.

## 5. First version features

**Components:** input switch, push button, clock, LED, constant 0 and 1, AND, OR, NOT, NAND, NOR, XOR, XNOR (2 to 8 inputs where it applies), buffer, tri-state buffer.

**Editor:**

- Component palette with search
- Drag to place, snap to grid, rotate
- Orthogonal wires with junctions; moving a component keeps its wires connected
- Select, multi-select, move, delete, copy, paste
- Undo and redo for every edit (`QUndoStack`)
- Pan and zoom
- Dark and light themes
- Clear keyboard shortcuts

**Simulation:**

- Run, pause, step, reset
- Click switches while running
- Wire colors show `0`, `1`, `Z`, `X`, and do not rely on color alone
- Adjustable clock speed

**Files:** JSON with a `formatVersion` field. Save then load must give an identical document. Invalid files show an error and never crash.

## 6. Milestones

Do them in order. Each one ends with a working, tested, committed state.

**Status:** M0 to M5 done. From the backlog: latches and flip-flops (SR and D latch; D, JK and T flip-flop), 4-bit register and counter, multiplexers, decoders and 7-segment displays, 117 chips of the 74 series and 67 of the CMOS 4000 series, ROM and RAM, open-collector outputs and pull resistors, lab instruments (hex key pad, pulser, data sequencer, ASCII display) and the timing diagram implemented. Analog steps A1 to A5 are done. IoT steps I1 to I10 are done: I²C, SPI, 1-Wire and serial ports with their sensors and chips, and a view of the messages on them. I6 has OLEDs, LCDs, colour displays, digits, LED matrices and strips, a key pad, clocks, an SD card and memory that stays after a reset. I7 has servos, stepper motors, a brushless motor, their drivers, the PCA9685, and sensors for distance, position, weight, turning, flow, wind and rain. I8 has routers, an MQTT broker, web servers, a dashboard, a small browser and the libraries for them. I9 has LoRa, Bluetooth Low Energy with a phone, RFID, GPS, an infrared remote, RS-485 with Modbus, CAN and Ethernet. I10 has sleep, batteries, chargers, converters, protection and a power report (`io/power.h`). Of the second analog round (roadmap phase 6) done are: 555 timer, transformer, JFETs, frequency response, crystal, Darlington, controlled sources, SCR, triac, diac, IGBT and unijunction transistor; its rest (voltage reference, 7905, A/D and D/A converter, speaker, meters, analog switches, control blocks, communication parts) is not. `docs/library.md` lists what exists and what is missing. `docs/roadmap.md` has the agreed order of what comes next (2026-12-29): its phases 0 to 5 are done (phase 1: tasks, classes, templates and several files in programs; phase 2: the rest of I6; phase 3: I8; phase 4: I9; phase 5: I10).

| # | Goal | Done when |
|---|------|-----------|
| M0 | Project skeleton, CMake, empty window, tests, CI | Builds and tests pass on Windows and Linux |
| M1 | `core` engine and basic components | All tests in section 7 pass |
| M2 | Editor: place, move, wire, delete, undo | A half adder can be drawn |
| M3 | Connect editor to engine | The half adder works live |
| M4 | Save and load | Round-trip test passes |
| M5 | Polish: themes, shortcuts, errors, example circuits | A new student can build a circuit without instructions |

**Analog circuits** (after M5). One step at a time; the user tries each one before the next starts.

| # | Adds | Done when |
|---|------|-----------|
| A1 | Resistor, potentiometer, battery, voltage and current source, ground, switch, voltmeter, ammeter | A voltage divider works live and matches the calculation by hand |
| A2 | Capacitor, inductor, sine and square sources, curves of voltage and current over time, slow motion | Charging an RC and the resonance of an RLC match the equations |
| A3 | Diode, Zener, Schottky, LED, bridge rectifier | A rectifier with a smoothing capacitor works |
| A4 | NPN, PNP, NMOS, PMOS | Transistor as switch and as amplifier, CMOS inverter |
| A5 | Both engines in one circuit | A digital gate drives an LED through a resistor and a transistor |

Rules for the analog engine: the steps in time must not depend on the size of the slices, compare every test circuit with known equations, check Kirchhoff's laws, use general teaching models and not those of manufacturers. If a circuit cannot be solved, show a message and never a wrong number.

Where both engines meet (`io/bridge.h`): a digital output is 0 V or 5 V behind 50 Ω, a digital input reads 1 above 3 V and 0 below 2 V and keeps its level in between. `core` and `analog` do not know each other.

**IoT** (from 2026-12-28). One step at a time; the user tries each one before the next starts. `docs/iot.md` lists the parts of each step.

| # | Adds | Done when |
|---|------|-----------|
| I1 | Both engines in one circuit (the same as A5) | A digital gate drives an LED through a resistor and a transistor |
| I2 | Sensors and outputs that need no program | A light sensor with a comparator switches a lamp through a relay |
| I3 | The first board with a program | "Blink", "button" and "read a potentiometer" run on an ESP32 |
| I4 | More boards of the ESP32 family: S3, C3, C6, S2, C3 SuperMini | The same program runs on all of them |
| I5 | UART, I²C, SPI, 1-Wire and the sensors on them | A weather station prints its values |
| I6 | Displays, clocks and memory | The weather station shows and stores its values |
| I7 | Motors, drivers, distance and motion sensors | A servo follows the measured distance |
| I8 | Network inside the simulator: Wi-Fi, HTTP, MQTT, dashboard | Two boards exchange values through a broker |
| I9 | LoRa, BLE, RFID, GNSS, Modbus, CAN | A sensor node reaches a gateway through LoRa |
| I10 | Batteries, chargers, sleep, power budget | The simulator tells how long a node runs on its battery |

Programs are written in Visual Studio Code: a board points to its `.ino` file (with the `.h` and `.cpp` files beside it), the app opens it there, watches it and reloads it after saving. No code editor in the app. Our own interpreter (`mcu/`) runs it, so nothing else has to be installed; `docs/programs.md` lists what programs can use. The user wants only the ESP32 family for now: Arduino, Raspberry Pi and STM32 boards are set aside until they ask (2026-12-28).

**After M5 (backlog, one item at a time, only when asked):** buses, truth table generator, K-map, circuit from boolean expression, user-made subcircuits, Arabic UI.

## 7. Required tests for M1

- Full truth table of every gate, including `X` and `Z` inputs
- Net resolution for every pair of values
- Tri-state bus with two drivers, including conflict
- Half adder and full adder, all input combinations
- Propagation delay: a change appears at the exact expected time
- Static hazard (`A AND NOT A`) produces the expected one-unit glitch
- A pulse shorter than a gate delay is filtered
- NOR SR latch: starts `X`, then set, reset and hold work
- Ring oscillator (NAND with an enable input: `0` to initialise, then `1`) reports `DidNotSettle` without hanging
- Ring of NOT gates only settles at `X`, because NOT(`X`) = `X`
- Same result when components are added in a different order

## 8. How to work

- Start by proposing a short plan for M0 and M1, including the main `core` types and their public API. Wait for approval, then implement.
- Stop after each milestone. Summarize what works, how to run it, and what to try.
- Write engine tests together with the code, preferably first.
- Keep commits small and focused.
- Never weaken or delete a test just to make it pass. If a rule in this file seems wrong, explain why and ask.
- Do not add dependencies without saying why.
- Record important design decisions in `docs/decisions.md`.
- Keep this file up to date as the project grows.
