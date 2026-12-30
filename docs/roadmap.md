# Road map

**Agreed on 2026-12-29 after the answers of the project owner: Linux first, everything for downloading with
version 1.0, no Arabic interface for now, new name NabdCircuit, the tools of phase 7 small and simple.**
Phases 0 to 3 are done, phase 4 is next and waits for the owner. An Arabic version to read is [roadmap.ar.html](roadmap.ar.html);
if they differ, this file counts.

This file says what comes in which order, and why. The parts of each step are in [iot.md](iot.md) and
[library.md](library.md). A phase gets a detailed plan in `docs/superpowers/plans/` when it is next, not earlier,
because each phase changes what the following one can build on. The first one is
[phase 0](superpowers/plans/2026-12-29-phase-0-linux.md).

## Where the project stands

| Area | State |
|---|---|
| Milestones M0 to M5 | Done |
| Analog steps A1 to A5 | Done |
| IoT steps I1 to I10 | Done |
| Entries in the list of parts | 405 |
| Examples | 120 |
| Boards | 6 of the ESP32 family |
| Automatic tests | 615; all pass on Windows (2026-12-31). CI passed on Windows and Linux with 607, before phase 6 |

Two facts matter more than the list of parts:

1. **No student can use the program yet.** There is no package to download. A copy of the program folder does not start on a computer
   without the Visual C++ runtime. There is also no icon, and a crash loses everything since the last save.
2. **The programs from tutorials are accepted.** Of 44 short programs in the style of usual ESP32 tutorials, 44 are accepted, 9 before phase 1, 21 after it and 31 after phase 2
   ([the list](superpowers/plans/2026-12-29-program-gauge.md)). They were chosen by hand to find gaps, so this is a gauge for
   progress and not a statistic. "Accepted" means translated and run for a second, not that every result was compared.

## Order

Size counts steps like those done so far. Each of those took 20 to 105 minutes of work, measured from the commits, without the time in
which the owner tries it. All phases and batches together are 33 to 37 steps, roughly 25 to 40 hours of work by Claude. Later sizes are rougher than earlier ones.

| Phase | Goal | Size | Gauge after it |
|---|---|---|---|
| **0** | Linux: everything built and tested on both systems; the new name | done | 9 of 44 |
| **1** | Programs from tutorials run | done | 21 |
| **2** | Rest of I6: displays, clocks, memory | done | 31 |
| **3** | I8: network inside the simulator | done | 38 |
| **4** | I9: radio and industrial links | done | 43 |
| **5** | I10: batteries, sleep, power budget | 3 | 44 |
| **6** | Analog, second round | 5 to 6 | |
| **7** | More tools for digital circuits, simple versions | 3 at most | |
| **8** | Version 1.0, the first one for students | 2 to 3 | |
| S1 to S5 | More sensors, one batch after each of the phases 1 to 5 | 1 each | |

Why this order:

- **0 first,** because every further step makes a hidden Linux error harder to find.
- **1 before the rest of I6,** the only change to the approved order. The usual libraries for clocks, SD cards and LED strips need operators of
  classes (`if (!file)`, `now + TimeSpan(...)`, `leds[i] += ...`) and templates (`addLeds<WS2812B, 4>`). Web servers and MQTT need functions as
  values. Doing the language later would mean writing these libraries twice.
- **2 to 5** follow I6, I8, I9, I10 as approved.
- **6 and 7** can change places. The owner agreed to phase 7 on condition that it stays easy and takes no time from more important work.
- **8 last:** the owner wants students to try the program from version 1.0 on, not earlier.

Every phase ends the same way: tests with the code, both systems green, speed measured and written down, examples, documentation, and the owner tries it before the next one starts.

## Phases

### 0. Linux

**Done on 2026-12-29.** `f485c6f` is the first commit with all four jobs green since `37a280f`. GCC and a newer MSVC refused some ways of writing that
the MSVC of the owner's computer accepts, and three slow tests ran out of time in Debug. No calculated result differed between the systems.

- Name the program NabdCircuit. [CircuitLab](https://www.circuitlab.com/) is an existing circuit simulator.
- Push, build and test on Windows and Linux; repair what Linux finds.

Done when: all four jobs of CI are green for the same commit. From then on every step is checked on both systems before the next one starts.

### 1. Programs from tutorials run

**Done on 2026-12-29**, see entries 84 to 86 of [decisions.md](decisions.md). What is still missing is in [programs.md](programs.md), "Language".

- Functions as values: pointers to functions, `[](){ }` with and without captured variables, `std::function`.
- Classes from classes, with virtual functions. Operators of classes. Templates of functions and classes with types and numbers.
- `std::vector`, `std::array`, `new` and `delete` with a memory that can be full.
- Several files: `.h` and `.cpp` beside the `.ino`. The project then holds more than one text, so `formatVersion` becomes 3; versions 1 and 2 stay readable.
- Tasks: `xTaskCreate`, `vTaskDelay`, queues, semaphores. Hardware timers. `touchRead`, `PROGMEM`, `Ticker`, PID.

Design: templates are filled in while translating, with a fixed limit, so a program can never make the translation hang. Each task gets the state that the
one program has today (cells, frames, place, what it waits for); one task runs at a time, so results stay the same on every computer.
`compiler.cpp` has 2,082 lines and is split first, without any change in behaviour.

Done when: 21 of the 44 programs are accepted, and an example with two tasks and a queue works. The gauge becomes a test in the repository.

### 2. Displays, clocks and memory (rest of I6)

- Displays: colour TFT (ST7735, ST7789, ILI9341), SH1106, LCD with parallel wires, TM1637, MAX7219 with matrix and with digits, WS2812B strip and ring.
- Clocks DS1307 and DS3231. Their time starts at a date that the user chooses, not at that of the computer, so results can be repeated.
- Memory: `Preferences`, `EEPROM`, AT24C32, W25Q flash, SD card with a list of its files in the window. 4x4 key pad.

Design: `devices::Picture` has one bit for each dot today and gets colours. A strip gets its whole message at once, as SPI does, and not 800,000 edges a second
through the analog solver. Contents survive a reset of the board and are saved in the project, up to a limit.

Done when: a weather station shows its values, writes them to an SD card with the time, and they are still there after a reset.

### 3. Network inside the simulator (I8)

- A new library `net/` without Qt that knows none of the others: access points with name, password and strength; addresses, connections, HTTP, an MQTT broker with topics,
  retained messages and quality of service, time servers. Failures can be switched on: wrong password, weak signal, broker gone.
- Parts: router, MQTT broker, web server. A dashboard with values, gauges, switches and curves, and a small browser for the pages of a board.
- Libraries: `WiFi`, `WebServer`, `HTTPClient`, `PubSubClient`, `ArduinoJson`, `time.h`, ESP-NOW.

Design: several boards run at most 5 us apart today, which costs time with each board. A message needs at least a millisecond, so boards that share no wire can run that far
apart. Four boards that never wait are measured before anything else is built.
Measured and decided otherwise: boards stay 5 us apart, see entry 89 in [decisions.md](decisions.md).

Done when: two boards exchange values through the broker, and the dashboard shows them and sends one back. Nothing leaves the computer.

### 4. Radio and industrial links (I9)

- LoRa (SX1276, SX1262), BLE, RFID (MFRC522), GNSS (NEO-6M) with a position to choose, infrared remote control.
- RS-485 with Modbus, CAN (MCP2515 and the one inside the ESP32), Ethernet (W5500).

Design: radios use `net/` with a range and losses that the user sets. Losses come from a fixed series, so the same circuit gives the same result.

Done when: a sensor node reaches a gateway through LoRa, and the gateway passes the values on through MQTT.

### 5. Power (I10)

- Batteries that run empty, TP4056, LM2596, MT3608, solar cell, fuel gauge MAX17048, protection (TVS, PTC, supervisor).
- Deep and light sleep, what wakes a board, memory that stays. Currents of a board while it calculates, sends or sleeps.
- A report: which part needs how much, and how long the battery lasts.

Design: converters are calculated with mean values and not with each of 150,000 switchings a second. While every board sleeps, time can run much faster than on the wall.

Done when: the reported life of a node agrees with the calculation by hand, for example 2000 mAh / mean current.

### 6. Analog, second round

**Done on 2026-12-31 (not yet on GitHub):** 555 timer, frequency response, transformer and
JFETs. The rest of this phase waits for the owner's go.

As ordered in [library.md](library.md), with the 555 timer moved to the front because most courses use it:

1. 555 timer, frequency response (Bode plot), transformer, crystal, Darlington pairs, JFETs.
2. Controlled sources, voltage reference, 7905, A/D and D/A converter, speaker, multimeter, signal generator, 4051 to 4053 and 4066.
3. SCR, triac, diac, IGBT, unijunction transistor.
4. Function blocks for control: integrator, summer, limiter, transfer function.
5. PLL, VCO, modulators, instrumentation amplifiers. MESFETs, tubes and tunnel diodes only if a course asks.

If circuits get large, the solver changes to a sparse matrix; `analog_bench` decides, not a feeling.

### 7. More tools for digital circuits

Simple versions, three steps at most. What does not fit is left for after version 1.0, beginning at the end of this list.

Truth table of a circuit, circuit from an expression, K-map, wires with several bits, subcircuits made by the user, picture and report of a circuit for homework. The seven chips without a sure
pinout come when we have their data sheets.

### 8. Version 1.0

The first version that students get. The [detailed plan](superpowers/plans/2026-12-29-version-1-hand-out.md) is written and waits until then.

- One archive for each system with everything it needs, a copy of unsaved work every half minute, an icon, a page that says how to start.
- The five large projects of the IoT reference as examples: environment monitor, irrigation, industrial telemetry, asset tracker, energy monitor.
- Three to five students try it before it is published.

### S1 to S5. More sensors

Each batch is about as large as the last step, which added fourteen parts.

| Batch | Parts |
|---|---|
| S1 climate | SHT40, SHT45, HTU21D, HDC1080, BMP180, BMP388, BMP390, MCP9808, TMP117, MLX90614, MAX31855, MAX31865 |
| S2 air and light | SGP40, ENS160, SCD30, SPS30, TSL2591, LTR390, ML8511, AS7341 |
| S3 movement and distance | LIS3DH, MPU9250, ICM20948, QMC5883L, VL53L1X, LD2410, US-100, JSN-SR04T, NAU7802 |
| S4 water, energy, converters | pH, EC, TDS, wind vane, AS3935, INA3221, PZEM-004T, ADS1220, MCP4728, MCP4922, digital potentiometers |
| S5 sound and strong loads | INMP441, MAX98357A, DFPlayer, TMC2209, BTS7960, solid state relay, BSS138 |

## Risks

| Risk | What we do |
|---|---|
| Hidden errors on Linux | Checked in phase 0, and from then on each step is pushed when the owner agrees |
| The name belongs to another product | It has been NabdCircuit since phase 0 |
| Windows warns about a program without a paid signature | Say so on the download page, with a picture. A signature costs money each year and is a decision of the owner |
| The interpreter can never know every library | A clear message with the line, the gauge as a test, and the most used libraries first |
| Several boards with a network are too slow | Measure first, see phase 3 |
| New project files are not read by an older version | `formatVersion`, a test that keeps an old file, a clear message |
| The list of parts never ends | Batches of fixed size between the phases, never instead of them |
| Only one person has tried the program | The owner after each phase, three to five students before version 1.0 |

## What stays out

An interface in Arabic and lessons: set aside by the project owner on 2026-12-29. PCB design, cloud services, accounts, real networks, radio waves as physics, exact copies of chips. Arduino UNO, Raspberry Pi and STM32 boards stay set aside
until the project owner asks for them. There is no editor for code in the program: that is Visual Studio Code.
