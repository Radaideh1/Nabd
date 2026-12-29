# Phase 1: programs from tutorials run. Implementation Plan

**Goal:** the interpreter (`mcu/`) accepts 21 instead of 9 of the 44 programs of the [gauge](2026-12-29-program-gauge.md).

**Spec:** phase 1 of [the road map](../../roadmap.md). Done by one session, task after task, each with its tests and a commit of its own.

## Global constraints

- `mcu` stays pure C++20 without Qt, `core`, `analog` or `io`. No new dependency. Warnings are errors on GCC and MSVC: every field of a struct
  has a default, `static constexpr` for constants inside of lambdas.
- Translating never hangs or throws, running never hangs, a mistake has a message with its line and never a wrong number.
- Programs that do not use the new things do not get slower (`board_bench`).
- No test is weakened. Tests that expected "not supported yet" for something that now exists are replaced and named in `docs/decisions.md`.

## How it works

- **Functions as values.** Four bytes: 0 is none, below 4096 the number of a procedure, else the address of a block in the memory with the number
  of the procedure and what the function took with it. `Op::CallValue` calls it and checks the number of parameters.
- **Classes from classes.** The fields of the first class lie at the start. A class with virtual functions has a hidden number of its class,
  through which `Op::CallVirtual` finds the function. One class before each; several give a message. `Print` and `Adafruit_GFX` use the same way,
  their text is no longer read twice.
- **Copies.** Classes with a constructor for copies, or fields that have one, are copied by a function. All others stay a plain copy of bytes.
- **Templates.** The parser keeps their tokens and reads them again for each set of types and numbers. At most 400 of them for one program, 30 inside of each other.
- **Memory.** Behind the variables and the stack, 280,000 bytes with the texts together. `new` and `malloc` give blocks that the program returns with
  `delete` and `free`. What the libraries take for `std::vector` and functions is found and returned like texts: when nothing points to it any more.
- **Tasks.** Each has the state that the one program had: cells, frames, place, what it waits for. One runs at a time, in slices of 1 ms. As many of the most important ones
  take turns as the processor has cores. The same program always gives the same result.
- **Files.** `compile()` takes further texts by name. A line number holds the number of the file. The app reads what `#include "x.h"` names, and `x.cpp` beside it.
  The project file keeps these texts, `formatVersion` 3.

## Tasks

- [ ] **1. Gauge.** `tests/sketches/NN.ino`, `tests/gauge_test.cpp` with the list of the accepted ones; starts at 9.
- [ ] **2. Split `compiler.cpp`** into `compiler.h` and one file each for types and names, expressions, calls, statements. No change of behaviour.
- [ ] **3. Functions as values.** `void (*f)(int) = a; f(1);`, tables of them, as parameter, `typedef` and `using`, `std::function`, `[](){}`, `[x]`, `[&]`, `[=]`, `[this]`; also for `attachInterrupt`. Gauge 01, 02.
- [ ] **4. Classes.** `: public`, `virtual`, `override`, `= 0`, `protected`, first constructor called with `: Base(x)`, pointers and references to the first class; operators inside and outside of the class; functions that return a reference; copies. Gauge 03, 33.
- [ ] **5. Templates and memory.** Templates of functions and classes, `new`, `delete`, `malloc`, `free`, `std::vector`, `std::array`, `std::sort` and the like. Gauge 04, 05.
- [ ] **6. Files, tasks, libraries.** Several files in mcu, io and app. Tasks, queues, semaphores, hardware timers, `touchRead`, `pgm_read_...`, `Ticker`, PID. Gauge 09, 11, 30, 32, 38, 42.
- [ ] **7. Example** with two tasks and a queue in the menu, gauge at 21.
- [ ] **8. End.** All tests in Release and Debug, `board_bench`, documents.

## Review focus

- A program that never ends to fill the memory, or a template that makes itself: a message, not a hang.
- A task without `delay`: the others still run, and the window stays usable.
- A queue read in a task while an interrupt writes to it.
- A pointer that was given back, given back twice, or is none.
- An error in a second file names that file and its line.
