# Phase 2: displays, clocks and memory (rest of step I6)

> Steps use checkbox (`- [ ]`) syntax. Carried out in one session, test first, one commit for each step.

**Goal:** 31 of the 44 programs of the [gauge](2026-12-29-program-gauge.md) are accepted (now 21), and a weather station shows its values, writes them to
an SD card with the time, and they are still there after a reset.

**Spec:** [roadmap.md](../../roadmap.md), phase 2, and [iot.md](../../iot.md), I6.

## Limits that hold for all steps

- `core`, `analog`, `mcu`, `devices` and `io` without Qt; `mcu` and `devices` do not know each other. No new dependency.
- ESP32 family only. Libraries are written by ourselves with the names of the known ones. Original artwork.
- A clear message instead of a hang or a wrong value. Every slice size gives the same result.
- No test is weakened. One that has to change is named in `decisions.md`.

## Decisions

1. **What stays.** `Component::memory` holds bytes. A device type says what it keeps: nothing, until the next reset (a clock with its battery), or always (EEPROM, flash, SD).
   `Device::memory()` and `Device::remember()` hand it over when the power goes, at a reset, and for the project file, where it is Base64. `formatVersion` is 4 for projects that hold some, else as before.
   A board keeps its `Preferences` and `EEPROM` in the same way. At most 1 MiB for each part.
2. **Clocks** begin at a date in their values (at first 2027-01-01 12:00), never at that of the computer. `__DATE__` and `__TIME__` are that same moment, so results can be repeated. A reset brings it back.
3. **SD card.** It understands the usual start of a card, then commands of our own for whole files, because no program sees the sectors. It holds 1 MB. What is written is there at once.
4. **Colours.** `Picture` gets a second kind: one colour for each dot. Digits with segments and strips of LEDs are pictures too.
5. **WS2812B.** The whole message goes at once, as with SPI. A strip takes what belongs to it, and gives the rest to the one at its DOUT.
6. **TFT.** `SPI.writePattern()` and long messages go in one piece. The library draws letters and areas as windows and not dot by dot.
7. **MAX7219** modules in a row are one part with four of them. The chip has no DOUT here.

## Steps

- [ ] **1. Memory that stays.** `Preferences.h`, `EEPROM.h`, `Component::memory`, version 4, reset. Tests: values after a reset, after save and load, a name of more than 15 letters, damaged Base64. Gauge 12, 13.
- [ ] **2. Clocks and EEPROM.** DS1307, DS3231 (with SQW and alarms), AT24C32; `RTClib.h`. Tests: BCD, leap year, 1 Hz, alarm, without supply, busy after writing. Gauge 18.
- [ ] **3. SD card and flash.** `SD.h`, `FS.h`, `SPIMemory.h`; W25Q80. A tab "Stored data" in the Board panel: files and values, their contents, erase. Tests: folders, append, full card, CS wrong. Gauge 19.
- [ ] **4. LCD with parallel wires and key pad.** The LCD with its contrast at V0, 4x4 keys held by the mouse; `LiquidCrystal.h`, `Keypad.h`. Tests: 4 and 8 wires, RW open, two keys. Gauge 20, 21.
- [ ] **5. Digits and matrix.** TM1637, MAX7219 with one and four matrices and with eight digits; `TM1637Display.h`, `LedControl.h`, `MD_Parola.h` with the usual effects. Gauge 40, 41.
- [ ] **6. Colour TFT and SH1106.** ST7735, ST7789, ILI9341; their Adafruit libraries, `Adafruit_SH110X.h`. Tests: rotation, windows, colours, DC wrong. Gauge 24.
- [x] **7. WS2812B.** Strip of 8 and ring of 16, also behind each other; `Adafruit_NeoPixel.h` for many LEDs, `FastLED.h`. Gauge 23.
- [x] **8. Examples.** The weather station with clock and card, and one for each group.
- [ ] **9. End.** All tests in Release and Debug, `board_bench`, documents.

## What could go wrong for a student

- An SD card or a TFT with a wrong wire: the panel names the wire.
- Contents of a card that are gone: they are only erased with a button, after a question.
- `FILE_WRITE` begins the file anew on an ESP32 and does not add to it. The documentation says so.
- An LCD with RW open or V0 at the wrong voltage: it says why it stays empty.
- A program that draws all the time: the window stays responsive, only the simulated time gets slower.

## Where it stands (2026-12-29, paused)

Done and committed locally, not pushed: Preferences and EEPROM; clocks and AT24C32; SD card and
W25Q80; wired LCD and key pad; TM1637 and MAX7219; ST7735, ST7789, ILI9341 and SH1106; strip and ring of WS2812B with FastLED.
The gauge accepts 31 programs, the aim of this phase.

Eleven examples, among them the weather station that logs to an SD card, use every new part except the LCD 20×4 with 16 wires.

Left: Debug suite and benchmark; looking at
the new symbols (clocks, SD card, flash, TM1637, MAX7219, colour displays) in the window;
documentation (library, programs, iot, performance, decisions from 87, roadmap, CLAUDE.md, README).
Tests that were adapted: counts of parts; `devices_test.cpp` allows SPI chips without an output;
`edit_test.cpp` treats held keys like sliders.
