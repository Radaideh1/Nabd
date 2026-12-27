# Design decisions

Newest last. Each entry says what was decided and why.

## 1. The product name is defined once

`APP_DISPLAY_NAME` in the top-level `CMakeLists.txt` is the only place in the
code. CMake generates `app_info.h` from it. Targets and namespaces use neutral
names (`core`, `io`, `app`), so a rename does not touch the source files.

## 2. `core` and `io` build without Qt

Only `app/` and the app smoke test look for Qt. Configuring with
`-DBUILD_APP=OFF` builds and tests the engine on a machine without Qt.

## 3. Dependencies

- **Catch2 v3.16.1**: tests only, fetched by CMake at a pinned commit.
- **Qt 6.8.3** is used in CI. The minimum accepted version is 6.4, the one
  packaged by Ubuntu 24.04.
- **nlohmann/json** will be added in M4, when saving and loading need it.
- **jurplel/install-qt-action**: CI only, installs the same Qt version on both
  systems. Pinned to a commit.

## 4. The Windows preset does not name a generator

CMake then picks the newest installed Visual Studio, so no developer prompt is
needed and a newer Visual Studio on a student's machine or in CI still works.

## 5. An unchanged pending event keeps its time

The first brief cancelled an output's pending event on every evaluation. That
gives wrong timing. Example: an AND gate with delay 5 and both inputs at `1`.
Input A falls at t=0 and input B at t=3. The output must fall at t=5, but
cancelling and rescheduling would move it to t=8. If a new evaluation gives the
value that is already pending, the event therefore stays where it is.

## 6. The ring oscillator test uses an enable input

Outputs start at `X` and NOT(`X`) = `X`, so a ring made only of NOT gates
settles at `X` and never oscillates. The oscillation test uses a NAND gate with
an enable input: `0` brings the ring to known values, `1` starts it.

## 7. One pending event per output, in an indexed heap

The event queue has one slot per output and one timer per component, and knows
where each slot is in the heap. Cancelling is therefore direct, and the memory
is reserved once. Events of the same time have no defined order: that is safe
because a time step applies all of them before it evaluates anything.

## 8. Switches keep their position on reset

`Simulator::reset()` clears time, outputs and component state, but not the
values given with `setInput()`. A real switch does not move either.

A switch is a normal component, so its change reaches the net after its delay
of 1.

## 9. Components ask for their own timer

`EvalContext::wakeAt()` lets a component be evaluated again later. The clock
uses it, and a microcontroller can use it in phase 2. `settle()` ignores a
waiting timer, so a circuit with an idle clock counts as settled.

## 10. What `DidNotSettle` lists

At any moment only one gate of a ring oscillator has a change pending, which
would be a poor hint for the user. The list therefore holds all nets that
changed during the second half of the run, plus those with a change pending.

## 11. Open pins get a private net

An input that is not connected reads `Z` like any undriven net. The engine
needs no special case, and the UI can show the value of every pin.

## 12. Bidirectional pins are an input and an output on one net

This is how microcontroller pins will fit in without changing the engine.

## 13. Random circuits are compared with a second, simple model

`tests/random_test.cpp` contains a slow simulator written directly from the
brief. 300 random circuits with feedback, shared nets and mixed delays must
give the same value on every net at every tick, in any construction order.
