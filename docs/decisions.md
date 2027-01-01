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

## 14. The document lives in `io`

Saving needs the document model without Qt, and `app` already depends on `io`.
Positions are whole grid steps. The shapes of the symbols, and so the positions
of the pins, belong to `app`; the document only says which pin a wire ends on.

## 15. Wires connect through their ends, not through their position

A wire end names a pin or a junction. Moving parts can therefore never break or
create a connection by accident, and crossing wires are not connected. There is
one exception, because it is what students expect: placing or moving a pin
exactly onto another pin wires the two together.

An open ring marks a pin without a wire. Junctions join three or more wire ends
and appear and disappear on their own.

## 16. Edits are plain functions on the document

`app/src/edit.h` knows nothing about widgets, so it can be tested with thousands
of random edits. A drag shows the result of the same function on a copy, and the
real document changes once, on release. `Editor::apply()` stores the difference
as one undo step, so no edit needs undo code of its own.

## 17. Automatic wire paths

`edit::route()` tries a fixed set of simple shapes and takes the cheapest: short,
few corners, not on top of other wires, not through components. It is not a full
router; the user can add corners while drawing and move parts of a wire later.
Lying on another wire is expensive because the two would look connected.

## 18. From drawing to netlist

`io::findCircuit()` reduces a document to its connections and numbers the nets by
the first pin on them. Two drawings with the same connections give equal results,
so the simulation goes on undisturbed when a part is only moved or a wire takes
another way. When connections do change, the simulation starts again from time 0
with the switches as they are; what latches had stored is lost.

## 19. There is no separate edit mode and run mode

The simulation runs from the start, and drawing works while it runs. A click on
a switch changes it, a drag moves it. Switch positions belong to the simulation,
not to the document, so using a circuit does not fill the undo history.

A button goes up only after the simulation has seen it down, because a quick
click can be shorter than the time between two frames.

## 20. Simulation time and clock speed

A clock has 500 ticks between edges by default, and a gate delay is one tick, so
up to 500 gates in a row settle within half a clock period. The clock speed sets
how many ticks pass per second (1,000 at 1 Hz). A frame works for at most about
12 ms; a circuit that is too large for the chosen speed runs slower instead of
blocking the window.

## 21. Finding circuits that do not settle

When changes have been pending without a break for 200 ticks, a copy of the
simulation runs ahead with a limited number of events. Only if the copy does not
settle either is the warning shown. A long signal path therefore gives no false
alarm, and it is checked again less and less often.

## 22. Signal values have a color and a line pattern

`0` thin, `1` thick, `Z` dotted, `X` dashed; an LED that is on also has rays, and
shows `?` for `Z` and `X`. The status bar explains the patterns.

## 23. Wires must not seem connected when they are not

The first automatic paths only avoided lying on other wires. Corners of two nets
that touch at one point are just as misleading, so paths now also avoid touching
corners and foreign pins. In return, wires of one net that branch without a
junction get a dot. Paths drawn or moved by hand are left as they are.

## 24. Project files

JSON in files ending in `.circuit`, written and read by `io` with nlohmann/json
3.12.0 (named in the brief; a pinned download, used only inside `io`). Ids,
`nextId` and all parameters are written out, so a loaded document is identical
to the saved one, and a default that changes later cannot change old files.

`formatVersion` goes up when older programs could no longer read a new file
correctly. Newer versions are refused with a message; older ones stay readable,
and a test keeps a version 1 file for that.

## 25. Files are not trusted

`io::fromJson()` checks types, ranges, ids and connections, and builds the
netlist once, before the document replaces the open one. A bad file therefore
changes nothing. `io` does not know the shapes of symbols, so the editor then
redraws wires that do not fit them. Tests feed in 1,500 damaged files.

Saving writes a new file and then replaces the old one (`QSaveFile`), so a full
disk or a crash does not destroy the last good version.

## 26. Switch positions are saved, but are not an edit

A circuit opens with its switches as they were when it was saved. Using a switch
alone does not mark the project as changed: nobody should be asked to save only
because they tried a circuit.

## 27. Names

A component can have a name (F2, double-click, or the right mouse button). It is
only text for people: names need not be unique and do not reach the simulation.
The name stands on the first side of the body without pins and stays upright.
A double-click does not name switches and buttons, because those are often
clicked fast. In files, `label` is optional, so `formatVersion` stays 1.

## 28. Gates with more inputs in the palette

Gates with 3, 4, 6 and 8 inputs have their own entries, below the basic ones so
that beginners see a short list first. They are the same component types with
another number of inputs, written `and:3` while dragging. 5 and 7 inputs are
reached with `]` and `[`.

## 29. Themes

View > Theme offers the system's look, light and dark; the choice is kept with
`QSettings`. Light and dark use the Fusion style, because native styles do not
follow another palette in every widget. Items take their colors from the scene:
the palette in `QStyleOptionGraphicsItem` keeps the old colors after a change.

## 30. Examples are built by code

The example circuits are made with the same functions as drawings by hand. They
cannot get out of step with the symbols, and tests check each truth table. An
example opens as a new, unsaved project.

## 31. Help where it is needed

The empty drawing area shows the first three steps. F1 lists the keys, taken from
the menus so that the list cannot be out of date. Two outputs on one wire give a
warning at once, not only when their values differ, unless all are tri-state.

## 32. A crash with one compiler only

The first check for joined outputs crashed in release builds made with MSVC
19.52 (Visual Studio 2026), and with no other compiler or configuration.
AddressSanitizer found nothing, and all indices are in range, so an optimizer
error is the likely cause, but this is not proven. The check is now a simpler
function in `io` with tests of its own. The crash was found only because CI
builds with a newer compiler than the development computer. With the new
function the same CI job passes.

## 33. Latches and flip-flops

- They are components of their own, not built from gates. Students can still build
  latches from gates, and the example "Set-reset latch" shows it.
- They start at `X`, like real parts after power-on. The counter example says to
  press Reset first.
- Flip-flops act on the rising edge. Set and Reset are active high and act without
  the clock. While not connected they are inactive. This is the only exception to
  "`Z` counts as `X`"; without it every flip-flop would need two extra wires.
- Set and Reset together give `X` on both outputs, because it is not allowed and
  parts differ in what they do.
- An unknown clock may rise at any moment, so the value becomes `X` unless the edge
  would not change it. A test replaces unknown inputs by every combination of 0
  and 1 and compares the results. It found that the first version missed edges
  while the clock stayed unknown.
- There are no setup and hold times: data that changes together with the clock is
  taken with its new value.

## 34. Groups in the component list

The list is a tree with one level of groups that open and close with a click. The
state is remembered. The gates with 3 to 8 inputs are one group, closed at first,
because 24 rows would hide what comes after them. A search opens the groups with
results and puts everything back afterwards. The examples are grouped in the menu
in the same way.

## 35. Building blocks

- Register, counter, multiplexers, decoders and displays come before buses. They
  have one pin per bit, which works with the wires we have and shows a beginner
  every signal. Buses change the file format and the editor, so they are a step of
  their own.
- Unknown inputs: the result is worked out for every value they may have and is
  known only if all agree. The tests check this against all combinations.
- The enable input is on while it is not connected, and reset is off, so a block
  works with the fewest wires. This follows entry 33.
- The carry of the counter includes its enable input. Counters are chained by
  wiring C to the E of the next one, all on the same clock.
- The digit display and the decoder show 10 to 15 as A to F.
- Unknown segments are hatched and dark ones are outlines, so a display does not
  depend on color alone.

## 36. Lines left behind on scaled screens

With a screen scale of 125 % the edge of a repainted area can lie inside a pixel.
The background was filled with smooth edges, so that pixel kept some of its old
color and moving a component left a trail of thin lines. The background is now
filled without smoothing and a little past the edge. The test screen of Qt never
showed this, so one test draws the background directly, and the screen test can
also be run in a real window.

## 37. Chips of the 74 series

- Pin numbers and function were compared with the data sheets of Texas Instruments.
  Recent sheets of the 7400 swap A and B of gates 3 and 4; we use the order of the
  7408, 7432 and 7486. A and B do the same thing.
- A chip is one table of pin names in package order and one function that uses pin
  numbers, so both can be checked against the data sheet. The editor draws the
  package from the same table.
- VCC and GND may stay open, so a forgotten supply wire does not stop a beginner.
  With a wrong value there, all outputs are X and the memory is lost.
- Control inputs have their usual value while they are not connected, as in entries
  33 and 35. Data and clock inputs that are open are X. A real TTL input would
  mostly read 1, but relying on that is a mistake students should see. The two
  clocks of the 74193 count as control inputs, because the unused one must be 1.
- The 7476 acts on the falling edge, like the 74LS76A.
- Preset and clear together make both outputs 1, and the stored value is X after it.
- 7447: pin 4 is only the blanking input. Its second use as an output (RBO) would
  need a pin that is both. A dark segment is 1, although the real output is open.
  The active-low 7-segment display (common anode, marked CA) belongs to it.
- All delays are 1, not those of the real parts.

While moving shared code, the counter was corrected: a clock that stays unknown may
rise more than once, so all bits become X and not only the lowest.

## 38. More chips: a lab kit, the rest of the 74 series, CMOS 4000

- The lab kit is the list of a real course (20 chips). It is a second place for the
  same chips, so a student does not have to know in which group a number is. The
  search leaves it out, or everything in it would be found twice.
- The other chips are grouped by what they do, and these groups are closed at first.
- Pins come from the data sheets of Texas Instruments and from the sheet of the course
  (74139, 74151, 74157, 74283). The 7483 and the 4081 were from memory at first; see
  entry 41.
- The sheet of the course calls the 74163 a BCD decade counter. It is a 4-bit binary
  counter; the decade counter with a clocked clear is the 74162.
- Decade counters: what follows a loaded number above 9 differs between makers, so it
  is X until the next load or clear.
- The inputs of the encoders 74147 and 74148 count as "not pressed" while they are not
  connected. The reset inputs of the 7490 and 7493 count as 0, although a real open
  TTL input would mostly reset the chip.
- 4000 series: gates have the pin names 1A, 1B, 1Y instead of the letters A to M of
  the data sheet, to match the 74 series.
- Left out: analog switches (4051, 4066). They need wires that work in both
  directions. Chips with pins that are input and output came with entry 40.

## 39. Timing diagram

- The engine records the changes of watched nets itself, so a glitch of one unit is
  never missed, however fast the simulation runs. Other nets only cost one test of a
  flag. The window takes the changes after every slice.
- Clocks, switches, buttons and LEDs are shown without any setup, from top to bottom
  as drawn. Wires in between are added by the user. This choice is not saved in the
  project file yet.
- The record starts again with every new connection, like the simulation itself.
  Moving a part keeps it. It is limited to the last 20,000 to 40,000 changes of a signal.
- 0 is a thin low line, 1 a thick high one, Z a dotted line in the middle and X a
  hatched box, so no value depends on color. Changes that are too close for the
  screen are drawn as one gray block.

## 40. Open outputs, pull resistors and pins for both directions

- An open-collector output gives 0 or Z, as the real one. The 1 comes from a pull-up
  resistor, which is a component of its own and counts only while nothing else drives
  the net. Forgetting it shows Z, which is the usual mistake in the lab.
- A pull-up and a pull-down on one net give X.
- A pin for both directions is an input and an output on the same net, which the builder
  of the netlist joins. The scheduler knows nothing of it.
- Outputs that may share a wire say so in their type. The warning about joined outputs
  leaves them out.
- 74242 and 74243 with both directions on are a loop and keep their value, as the real
  chips do.

## 41. 124 more chips

- The chips are divided into files by function: gates, registers, counters, selectors and
  arithmetic. In the list of the window they also have groups by function, both for the
  74 series and the 4000 series.
- Pins were compared with data sheets or with the library of KiCad. The 4000 is the
  exception: its pins are from memory. The 7483 and 4081 of entry 38 were compared with
  KiCad since then and are right.
- Seven chips are left out, because no source was certain or two sources disagree; see
  `library.md`.
- A test gives every chip random inputs with X and checks that a known output never
  depends on the unknown ones.
- Schmitt triggers work like plain gates: with 0 and 1 only there is no slow edge.
- The 74181 is named for active-high data. The 4522 is the decade version of the 4526.

## 42. Instruments and memories

- Key pad, pulser and data sequencer are instruments and not chips, so they start with
  known values and need no reset. The RAM is a memory: it starts unknown.
- The pulser gives one pulse of 100 units for each press, however long it is held.
- The bytes of a ROM, of a sequencer and the key of a key pad are an optional `data` list
  in the project file. `formatVersion` stays 1: older files are read as before. An older
  program that ignores the list would lose it, but none has been released.
- The key pad keeps its number like a switch keeps its position (entry 26): pressing a
  key is not an edit, but it is saved.
- The dialog for the bytes shows the bits as well as hexadecimal numbers, and can fill
  the bytes with a text for the ASCII display.
- In a search with several words, a single digit is a number of its own: "nand 3" means
  three inputs and not every chip with a 3.

## 43. A second engine for analog circuits

- `analog/` stands beside `core/`, and neither knows the other. The digital engine is
  unchanged. `io` finds the connections for both.
- It uses modified nodal analysis with our own solver for linear equations, so there is no
  new library. The matrix is a full one, which is fast enough for circuits of students (no longer: see entry 96).
- A part describes itself with ideal elements (resistor, voltage, current, join, ground)
  through `Builder`. A new part does not change the solver.
- Resistors, sources and meters are ideal: a voltmeter takes no current and an ammeter has
  no resistance. A battery can have an internal resistance.
- A closed switch joins two nodes. Two closed switches side by side are therefore no
  problem, but the current of each one is not known and is not shown.
- Areas that meet only at ground are solved one by one. A fault in one leaves the other
  results.
- Every result is put into Kirchhoff's laws again before it is shown. If it does not
  satisfy them, there is a message and no number.

## 44. Faults in analog circuits

- Ground is needed and is not chosen silently, because voltages without a reference mean
  nothing and SPICE programs need it too. The message comes only when there is a source and
  a closed loop, so it does not disturb while drawing.
- Sources or ammeters in a loop without resistance are a short circuit, also when their
  voltages happen to agree: the currents would not be determined.
- An open pin is not a fault. A current source with an open pin is taken as not in use.

## 45. Analog parts in the editor and in files

- `formatVersion` is 2. Analog parts have a list `values` in SI units, in the order of the
  parameters of their type. Version 1 files are read as before.
- The position of a potentiometer is a whole number of percent in `data`, and a switch in a
  line uses `initial` like the digital one. Operating them is not an edit (entry 26).
- Values are read as people write them: `10k`, `4k7`, `4,7k`. `m` is milli and `M` is mega,
  which differs from SPICE, where both are milli.
- Nets of digital parts get the first numbers, so an analog part never disturbs a running
  digital circuit beside it.
- Until both engines are connected, a wire between an analog and a digital part shows a
  message and no analog values, instead of a guess.
- Analog wires have no colors for 0 and 1. Their voltage is in the tool tip.
- The switch is called "Switch in a line" (id `contact`), because "Switch" is the digital
  input.

## 46. Analog circuits over time

- Every circuit starts at time 0 with empty capacitors and inductors without current, and
  not in its steady state as in SPICE. Students want to see how it charges.
- The method is the second-order one of Alexander with two stages (SDIRK2). The usual
  trapezoidal rule rings after a switch or a square wave jumps; this one does not, and it
  needs only the charges at the start of a step. An LC circuit loses less than 0.5 % of
  its energy in 100 periods.
- The length of a step adapts to the circuit. All steps are a power of two of one unit, so
  the factors of a matrix are used again. Jumps of square waves are at the end of a step.
- The steps do not depend on the slices of the window, so a slow computer gives the same
  curve. They do depend on the chosen speed, within the tolerance.
- Using a switch or changing a value keeps time and charges. New connections start again
  from time 0, as in the digital engine.
- Ideal parts can ask for an endless current or voltage for a moment: a capacitor at a
  battery, or an inductor whose switch opens. Charge and current move at once then, and
  the endless value itself is not shown. This hides the spark of a real coil.

## 47. Analog time in the window

- Analog time is in seconds and is separate from the units of the digital engine until both
  are connected (step A5).
- "Analog time per second" is the speed. Automatic lets the slowest wave take one to two
  and a half seconds. Without a wave it is real time.
- F6 goes on by a fiftieth of a second on the wall, because an analog circuit has no
  "next change".

## 48. Curves

- Curves are in a window of their own beside the timing diagram: levels and voltages need
  different axes. Voltage and current are never on one axis.
- Voltmeters and ammeters appear by themselves. There are at most eight curves, because
  more colors cannot be told apart. The order of the colors was checked for color-blind
  people, and every curve has a number at its end.
- A curve keeps its color while others come and go.
- When there are far more values than pixels, only the lowest and highest of each short
  span are kept, and the numbers beside the names say so ("-5 V to 5 V").
- Meters show the value of this moment, not an effective value.
- Capacitors are written as 1000 µF and not as 1 mF, as on real parts.
- The curves open with an example that changes with time and close with one that does not.

## 49. Diodes

- A diode follows Shockley's equation with a small resistance in line. Both are solved
  together (Lambert's W function), so the slope is limited and no voltage overflows.
- The user gives the forward voltage at 10 mA and not a saturation current, because this is
  what a student can measure. The temperature is always 300 K.
- The solver finds the point on the curve with Newton's method and replaces each diode by
  its tangent. If that fails, it begins with resistors beside the diodes and takes them away
  step by step, or tries a shorter step in time. If nothing helps, there is a message.
- A diode that blocks lets a picoampere for each volt through, as SPICE does, so that no node
  is loose. Every diode breaks through at 1000 V in the other direction. Otherwise a current
  source could give giant voltages.
- A Zener diode is one diode forwards and one backwards with the Zener voltage at 5 mA. The
  bridge is four ordinary diodes.
- There is no capacitance and no recovery time, so a Schottky diode differs only in its
  forward voltage.

## 50. LEDs and parts that would break

- The digital LED shows a logic value and has one pin. The analog one is a part of its own,
  "LED with two pins", because it needs a current.
- The forward voltage of an LED decides its color, as in reality. So there is one value to
  choose and not two that can contradict each other. The dialog says which is which.
- Light is the average since the last frame. Fast blinking looks dimmer, and slow motion
  shows each pulse. Rays show the light as well, not only the color.
- Too much current in an LED or too much power in a Zener diode gives a message and a mark.
  The part goes on working, so that the student can see the numbers and correct the circuit.
- Other diodes have no such limit. The first moment of a smoothing capacitor would trigger
  it in every rectifier, although real diodes stand that.

## 51. Transistors

- A bipolar transistor follows the equations of Ebers and Moll: two junctions, and a share
  of the current of each goes over to the other side. The user gives the current gain. Backwards
  the gain is 1. The junctions break through at 1000 V.
- There is no Early effect: the collector current does not depend on the collector voltage
  while the transistor is active. This matches what is taught first.
- A field-effect transistor follows the square law of Shichman and Hodges, with the diode of
  its body between source and drain. The user gives threshold voltage and K. The current grows
  by 0.2 % for each volt at the drain; without that, the voltage in the middle of a CMOS inverter
  would not be determined. The gate takes no current and has no capacitance.
- An open gate has the voltage of the source, so that the transistor is off. A real one picks
  up charge and does anything.
- NPN and N-channel have the emitter or source at the bottom, PNP and P-channel on top,
  because they are drawn that way in most circuits.
- The model is general and has no names of real types. The search finds them under well-known
  names such as 2N2222.
- The limit is the current of the strongest pin. There is no limit for the power.

## 52. Circuits with two states

- A flip-flop of two transistors has three solutions. The one in the middle is like a ball on
  the tip of a hill and never lasts in reality. The solver recognises it by the sign of a
  determinant, gives the circuit a push of a few millivolts and follows it down. The push is
  always the same, so the result is too.
- After a switch is used or a value is changed, the solver begins at the state from before. So a
  flip-flop remembers.
- A long chain of inverters with an input exactly in the middle makes the rounding of the
  computer as large as the supply. Only then, as a last resort, the gates get a fixed difference of
  less than a microvolt, because real transistors are never quite alike.
- Of 10,000 random circuits with extreme values and many transistors two could not be solved.
  They give the message, never a wrong number.
- The period of a blinker was compared with a separate calculation outside of the program (0.6 %
  less with the steps of the window, 0.05 % with fine steps).

## 53. Digital and analog parts in one circuit

- Both engines stay as they are and do not know each other. `io::Bridge` lets them take turns. Nets
  without parts of the other sort stay with their own engine, so a purely digital circuit is as
  fast as before.
- A digital output on a shared net is a source of 0 V or 5 V behind 50 ohms, which is
  between the 74HC series and the pin of a small microcontroller. An output with Z or X does
  not drive. More than 40 mA are too much, and the part is marked. A digital pull resistor
  has 10 kohm. An input takes no current.
- An input reads 1 above 3 V and 0 below 2 V. In between it keeps its level, or is X if it never had
  one. With a single limit, a slow voltage could give many changes at once. A net that
  nothing determines is Z.
- The analog engine goes first, up to the next digital event. If a net passes a level on the
  way, the step is shortened until it ends right after that moment (at most 1/4096 of the longest
  step). At first the level was only read at the end of a step: an oscillator was 4.5 % too slow.
- All of this happens at fixed moments, so the result does not depend on the size of the slices.
- The analog time per second and the clock speed are still set separately. The digital engine then
  has more or fewer ticks in a second of the analog one.

## 54. IoT comes next, in ten steps

- The project owner asked for it before the other analog parts. Boards and sensors need both
  engines in one circuit, so that was the first step. The list of parts is in `docs/iot.md`.
- The network of the later steps is simulated inside the program. It works without the
  internet, needs no accounts and always gives the same result.

## 55. Two new ideal elements for sensors, relays and chips

- A current that is steered by a voltage somewhere else (`Builder::transfer`). Op-amps, optocouplers, motors and
  sensors with an output are made of it, together with the elements that were there.
- A contact that closes above one voltage and opens below a lower one (`Builder::contact`). It moves between two
  steps, never within one, and the step before ends right after the voltage was passed. So a relay that
  switches itself off buzzes and does not hang the program.
- The slider of a sensor has a quantity with a unit and limits (lux, °C, ppm ...), and may be logarithmic. The solver
  knows only the percent, the window shows the value.
- A push button in a line goes back when it is let go, but is held for at least one slice of time, so that a
  quick click is not lost. Its position is not saved.

## 56. Models of sensors, outputs and analog chips

General teaching models. What they leave out:

- **Sensors** follow the usual equations (power law for light, gas and force; the B equation for NTC; 10 mV for each
  degree for LM35 and TMP36). They react at once. A gas sensor needs no time to heat up.
- **Op-amp** and **comparator**: gain of a million, 40 and 20 mA at most, output between the supplies. No slew rate,
  no bandwidth, no input current. An output of a comparator is an open collector and needs a pull-up resistor.
- **Relay**: pulls at 70 % of its voltage and lets go at 20 %. The coil has an inductance, so that a diode is needed
  beside it.
- **Fuse**: warms with the square of the current. It melts above 1.22 times its current, at twice the
  current after 50 ms. Reset puts in a new one.
- **DC motor**: resistance, inductance, and a voltage that grows with the speed. The slider is the load at the shaft, which
  grows with the speed too. Fan and pump are motors with a fixed load. The drawing never turns faster than 3 times a second, so that the eye can follow.
- **Regulators**: need a higher voltage at the input (2 V more, or 1.1 V for the AMS1117). They do not warm up.
- **Optocoupler**: the current at the output is a share of that at the input. The sides are insulated from each
  other, so each may have its own ground.
- The buzzer sounds by itself and is shown, not heard. A passive one needs a program and comes with step I3. The sound level
  module was left out: the microphone and a comparator do the same.

## 57. Programs for the boards are written in Visual Studio Code

- Decided by the project owner on 2026-12-28. NabdCircuit gets no editor for code. An editor of our own would cost a lot of
  work and stay worse than the one that students use anyway.
- A board in the circuit points to a file (`.ino`). NabdCircuit opens it in Visual Studio Code, watches it and takes
  it over after each saving. It works with any other editor too.
- What executes the program is in entry 58.

## 58. An interpreter runs the programs, and the ESP32 comes first

- The project owner wants it simple: write in VS Code, choose the file, and it runs. So nothing else may have to be installed. That
  rules out compilers and emulators, see `docs/iot.md`.
- `mcu/` is a library of its own without Qt. It knows neither the circuit nor the window. It translates a sketch into
  simple instructions and runs them with a time in nanoseconds: 20 ns for each instruction, 1 us for each round of `loop()`,
  and for functions about what they need on the real board. It is right for `delay()`, `millis()` and PWM, and only an estimate
  for the speed of a calculation.
- What it does not know gives a message with the number of the line, never a wrong result.
- Mistakes that a real board would hide are told: an array index out of range, a division by zero, an input that nothing decides,
  a pin that cannot be an output, a missing `Serial.begin()`.

## 59. A board is an analog part whose pins the program drives

- `analog::Drive` says what a pin does: nothing, a voltage behind 30 ohms, pulses, or a resistor of 45 kohm to 3.3 V or
  ground. The solver knows nothing of programs.
- `io::Boards` keeps the time of each processor together with that of the circuit, inside `io::Bridge`. While the voltages do not
  change, the program goes first, up to the next moment that matters. While they change, the circuit goes first; if the program
  does something before the end of that step, the step is taken back and made shorter (`remember()` and `goBack()`).
- An input reads HIGH above 75 % and LOW below 25 % of 3.3 V and keeps its level in between. The moment at which a level changes is
  found as in entry 53. So interrupts and `pulseIn()` have the right time, and nothing depends on the size of the slices.
- PWM is a square wave with a share (`Wave::duty`), not a mean voltage, so a filter behind it has its real ripple.
- Several boards run at most 5 us apart, unless all of them sleep.
- More than 40 mA at a pin, 500 mA at 3V3, more than 3.6 V or less than -0.3 V are too much, and the board is marked.
- With a board in the circuit, one second of the circuit is one second on the wall, so that `delay(1000)` looks right.

## 60. Program files

- The project keeps the text of the program and the path of its file. The file wins if it is there; else the text runs. So a
  project can be passed on alone.
- A new version of a file is no step of undo: the board starts again, the circuit goes on. Choosing another file can be undone.
- The path is relative if the file is in the folder of the project or below it.
- A project may come from someone else. Therefore only files with the endings .ino, .cpp, .c and .h are read or opened, and
  nothing at a network address: Windows would send the name of the user there.
- VS Code is started directly and not through its script, because a script would read the path as a command line once more.

## 61. Only the ESP32 family for now

- The project owner decided on 2026-12-28 to concentrate on the ESP32. Arduino, Raspberry Pi and STM32 boards are set aside.
- S3, C3, C6, S2 and the C3 SuperMini differ in their pins, their chip and what each pin can do, not in the interpreter. The numbers of the
  usual pins (LED, I²C, serial) are those of the Arduino core of Espressif.

## 62. Classes in the interpreter

- Libraries for sensors are classes, so the interpreter knows them now: constructors, `public` and `private`, several functions with one
  name. No inheritance and no templates; both give a message.
- Our libraries (`mcu/arduino/*.h`) are written in the language of the programs and are built into the program. So
  they are also a test of the interpreter, and a student can read them. They have the names of the known libraries, but nothing is copied.

## 63. Sensors for programs are divided in two

(Since entry 74 the palette has three groups for them.)

- What a sensor answers and when is in `devices/`, a library that knows neither circuits nor programs. Its electrical side (supply,
  pull-up resistors, shunt) is an analog part. `io::Boards` joins the two.
- A sensor begins to live when it gets its voltage, and forgets everything when it loses it. Without a supply
  the resistors of the module pull both I²C wires LOW, as with a real one.
- What it drives by itself (DHT, 1-Wire, echo) are real levels in the circuit, at the exact time. So a missing pull-up resistor
  or a voltage divider matters.
- I²C goes as whole messages and not as bits. A bit every 10 us would need two steps of the circuit for each edge and
  make a weather station a hundred times slower, and no student would see a difference. The levels of both wires are checked before a message,
  the time of a message is right, and sensors with the same address mix their answers.
- The numbers inside are those of the data sheets, with the check sums and calibrations, so programs without a library work too.
  The test of the BME280 is the example in the data sheet of the BMP280.
- Every mistake that beginners make with I²C has a message of its own.

## 64. Several sliders at one part

- A BME280 feels three things. `PartType::more` lists the sliders after the first, and `data` in the file has one byte for each.
  Files with one slider stay as they were, so the format version does not change.
- Numbers from 1000 to 9999 are shown with all their digits: 1015 hPa was shown as 1020.

## 65. Displays

- The chips are simulated and not the libraries: the SSD1306 takes its commands, the HD44780 its four wires behind the PCF8574. So
  programs without a library work, and mistakes look as they do on a real display (dark boxes, every second row, noise before the first picture).
- A display gives `devices::Picture`: dots, how clearly they can be seen, and the light behind them. It is made only when
  the window draws, from the state of the chip and the time. Blinking and scrolling therefore cost nothing while the circuit runs.
- The colors of the glass are the same in the light and in the dark theme, as those of the real thing.
- The letters with 5 by 7 dots were drawn for this project in the usual shapes. Our library shows no logo at the start.
- The module of the LCD keeps the wires near 3.3 V, although many real ones pull them up to 5 V. Every beginner would otherwise see a warning
  about the board before the first letter. `docs/programs.md` says it clearly.

## 66. Classes that start with Print

- `print`, `println` and `printf` of displays come from `Print`, as on a real board. The text of `Print` is read once more inside the
  new class, and its own functions replace those with the same parameters. This is right because `write()` is virtual there.
- Any other base class stays refused. Copying it would call the wrong function where C++ calls that of the base, and pointers to the base are missing.

## 67. Motors and drivers are divided as sensors are

- The logic of a driver and the movement of a servo or stepper motor are in `devices/`, currents and voltages in `analog/`.
  A DC motor needs no logic and stays a purely analog part, so every driver can turn it.
- A device can now listen to several pins, take a current, see its voltages (`sense`), tell its angle (`turn`) and say why it does nothing (`trouble`).
  A stepper motor has no supply of its own: it lives from the moment the circuit starts, and keeps its angle without power.
- Driver outputs are bipolar transistors (L298N, L293D: a voltage stays there) or field-effect transistors (a small resistance), with diodes
  for the current that the motor gives back. The current that a motor takes comes out of the supply, also for the A4988.
- The coils of stepper motors have no inductance. A real A4988 chops the current 30,000 times in a second to hold it; following
  that would be a hundred times slower and show nothing to a student. The driver gives the chosen current at once instead, and takes from its
  supply what this costs in power.
- A servo gives no message when it stands still without pulses, except when one points at it: many programs start it later.

## 68. Pulses for servos

- `ESP32Servo` has a function of its own in the machine, `__servo()`. A new width counts from the next pulse on, as with the real
  hardware, and the first pulse comes one period after `attach()`, so that a `write()` right behind it already counts.
- `Servo.h` is refused with a hint: it does not exist for the ESP32, and a program that uses it would fail on a real board.

## 69. The analog engine checks Kirchhoff's laws itself

- The random circuits found a regulator with its pins mixed up, at which the rounding of the tangents gave millions of volts and a current from nowhere.
  A solution with diodes or transistors is now only taken if the currents on the curves add up to zero at every node.
  Otherwise the slower ways are tried, and at last there is a message instead of a wrong number.

## 70. Fewer steps with PWM

- A motor with PWM behind an L298N took 2.7 s of work for one second. Three things were wasted, and none of them made the result better:
  - After each switching the engine forgot how large the currents usually are and followed the first microamperes exactly.
    It now keeps that if only a driver switched.
  - It went to a jump, or to the moment of an event, in ever shorter steps and began behind it with the shortest one. Now one step
    of the right length leads there, and a longer one is tried first behind it. The check of the error is the same as before.
  - The curve of each diode was calculated up to three times at the same voltage.
- It takes 0.8 s now. The steps still depend only on the circuit and not on the slices.

## 71. Serial ports are real pulses

- A byte at `Serial1.write()` becomes ten levels at the TX pin, at the exact times. So the curves show it, swapped or loose wires do what they do on a real
  desk, and another baud gives strange signs. Nobody has to imitate these mistakes.
- The receiver knows the times of all edges and looks at the middle of each bit. A byte counts as received a little after its stop bit, because two boards
  can be a few microseconds apart. Pulses that are too short for the baud, or a missing stop bit, give a message.
- `Serial`, the USB cable, stays outside of the circuit.
- Its usual pins are those of version 3 of the Arduino software for the ESP32. Examples name their pins, because tutorials differ.

## 72. SPI goes as messages, and as levels if the program makes it itself

- `SPI.transfer()` goes as a whole message after the time it needs, for the reason of entry 63. CS is a real level, because beginners forget it.
- Many libraries can also switch the four pins themselves, and `shiftOut()` always does. That arrives as real levels. Both ways lead to the
  same logic of a chip (`devices/src/spi.h`).
- An MCP3008 holds DOUT LOW as soon as it is chosen. A real one leaves it open for some clocks, and a message about a loose pin would only confuse.
- A MAX6675 does not count a falling clock that had no rising one before, because its library leaves the clock HIGH between two readings.

## 73. What goes over the wires

- The machine writes down every message, and the Board panel lists them in a second tab, as bytes. Bytes of a serial port that follow each other are
  one line, with their text. A search for addresses is listed with ✓ and ✗.
- 1-Wire and DHT are not decoded. Their pulses are in the curves.

## 74. Nineteen more sensors and chips

- The group "Sensors for programs" became too long, so the palette has three: climate and air; light, motion and distance; converters, meters and more pins.
- Sliders show what a sensor feels and not what it answers. A VEML7700 counts too little in strong light as the real one does, and its library corrects that.
- No waiting for sensors to warm up, which would be minutes or days. Only the 15 seconds of the SGP30 are kept, because every program sees them.
- The PMS5003 has one slider. PM1 is 0.65 and PM10 1.15 of PM2.5, so the three always fit together.
- The TCA9548A is a switch for messages: what is behind an open way answers, also when two sensors have the same address.
- The keys of an MPR121 stay touched until the next click, because a mouse has only one finger.

## 75. Pins that a program switches

- After each change of a pin the analog engine looked at the whole circuit again: which wires belong together, what is short, which equations there are. It now
  compares the elements first. If only voltages differ, everything else stays, also the equations that were already solved.
- A pin that is an input and an output by turns changes the elements. The last eight shapes of a circuit are kept, so 1-Wire or SPI go between known ones.
- Parts of the circuit that share only the ground with the pin are not solved again.
- The results are the same as before. A test compares four hundred switched circuits with new solutions.

## 76. Fourteen parts for step I7

- The palette group "Light, motion and distance" became too long. There are now three: light, colour and gestures; distance, position and motion; weight, turning, flow,
  wind and rain. The PCA9685 is beside the other chips that give more pins.
- The laws are those of the data sheets or of the usual tutorials: 27.86 · V^(−1.15) cm for the GP2Y0A21, 7.5 Hz for each L/min for the YF-S201,
  2.4 km/h and 0.2794 mm for the weather station. For the last two, other makers have other numbers.
- Sources do not agree whether the output of a YF-S201 is an open collector. Here it switches between 0 V and its supply, so 5 V at a pin of the ESP32 give the warning
  that protects a real board.
- The VL53L0X of the original library is a large program that sets hundreds of registers. Ours has the few that both known libraries need for the same results.

## 77. A load cell is a bridge of resistors

- Its four resistors are real parts of the analog circuit, so swapped wires give a negative weight and an open wire gives nonsense, as on a desk.
- Without a load the bridge is a little out of balance, so that `tare()` has a purpose.
- The HX711 compares with the voltage that it gives to the load cell. So the weight does not depend on the supply.

## 78. What turns without end

- A device can tell its speed (`Device::speed`), beside its place (`Device::turn`). The window turns the picture with it, never faster than three turns in a second, because
  the eye could not follow.
- A rotary encoder has no end, but a slider has one. So its symbol has two arrows for single steps (`Choice::by`), its place goes from 99 to 0, and
  it always turns on the shorter way.
- Pulses that come from a movement keep their place in the beat when the speed changes. They do not depend on the slices.

## 79. A brushless motor and its controller are one part

- Between both are three wires with fast switching currents. No student measures there, and it would slow down the simulation a lot.
- It has to see the pulse for standstill for two seconds before it starts, as the usual controllers do. A program that forgets this gets a message at the part.
- The speed goes to its new value with a time constant of 0.15 s. The current is calculated anew every 20 ms.

## 80. A chip that sleeps does not disturb the bus

- Before, a chip that refused a message counted as one that answers, so two VL53L0X with one of them held at XSHUT gave the note "answers mix". Now only chips that listen count.
- The outputs of a PCA9685 change when a message is complete, as it does by default. Its counter runs with whole nanoseconds, so its edges stay exact for any length of time.
- `imu::Vector<3>` is the only template that the interpreter knows, because every program for the BNO055 has it.

## 81. Wires get their new paths faster

- The random edits of the tests choose from all parts, so fourteen new ones led to other circuits. One of them, with 43 parts and 400 wires in a small place, needed
  up to two seconds for moving some parts, and a test ran out of time in the Debug build.
- For each wire that moved, the places of all wires and pins were collected again, up to three times. They are now collected once for an edit, and each new
  path is written down there.
- A path that already costs more than the best one is not compared with the remaining wires, and one that was already tried is not tried again.
- Only pieces of wires that are near each other are compared.
- Forty random series of edits gave exactly the same documents before and after. The slowest five needed 27 s before and 3.6 s now.

## 82. The name is NabdCircuit

- Decided by the project owner on 2026-12-29. The working name CircuitLab belongs to a circuit simulator that exists (circuitlab.com).
- Project files keep their ending `.circuit` and their format. Settings such as the theme lie in a folder with the name and start anew once.

## 83. Limits of time for the tests

- The limit of a test is there to stop one that hangs. It says nothing about speed, which is measured in docs/performance.md.
- A Debug build with MSVC is many times slower than a Release build, and the computers of GitHub run four tests at once. `board_bench`, `analog_bench` and
  the test with 9000 damaged programs needed more than 60 s there; five others came near.
- These three are divided into shares that run side by side. Every circuit and every text is still tested.
- The limit is 180 s for Debug and stays at 60 s for Release. Tests of the window keep 120 s, the shares of `board_bench` have 300 s: one case alone needs 80 s.

## 84. Functions, classes, templates and memory of programs

- A function as a value has four bytes: 0 is none, a small number is a function of the program, a larger one the address of what a function without a name took with it.
- Templates are filled in while translating, at most 400 for one program and 30 inside of each other. A program can never make the translation hang.
- `new` and `malloc` take from 280,000 bytes, as much as an ESP32 usually has free. What `std::vector` and functions hold is cleared away when nothing points to it any more. That is
  why destructors that do something are refused: they would run at another time than on a real board.
- The outputs of seven programs in `tests/language/` come from a real C++ compiler, and ours has to print the same.
- Three tests expected a refusal of something that works now, and were changed: `class B : public A` in `displays_test.cpp`, and in `mcu_class_test.cpp` a class from an unknown
  one (another message now) and an empty destructor (accepted now).

## 85. Programs with several files

- The project keeps the texts of all files, as it did with the one. `formatVersion` is 3 for such projects only. All others are still written as 2, so an older version of the program
  can open them. `version_test.cpp` and two lines of `project_file_test.cpp` that name the newest version were changed for this.
- A name in a project must stay in the folder of the program: no `..`, no drive, no hidden files, only the usual endings. A link that leads out of the folder is not followed.
- When a board gets a folder for its program, the other files are written beside it, but never over a file that says something else.

## 86. Tasks

- Each task has its own stack, values and place in the program. One goes on at a time. With two cores the two most important ones change every 2 µs and each instruction counts half, so
  both are as fast as alone. This keeps every result the same on every computer, for any size of the slices.
- Tutorials often use a mutex, so its holder gets the priority of the one that waits for it, as in FreeRTOS.
- The functions of timers run like those of interrupts: between two instructions of whatever runs.
- Programs without tasks take the old way and are as fast as before.
- `touchRead()` has no finger in a circuit. "Something is connected" is the only thing that a student can do with a wire or a button, and a real pin that
  is joined to GND gives the same low number.
- `PID_v1.h` is written anew from the description of the library: the same functions and the usual formula, not its text.

## 87. Strips of WS2812B

- All bytes of a `show()` go at once, as with SPI, and take 10 µs each. Single bits of 0.4 µs would need 50,000 steps of the circuit for 24 LEDs.
- A strip takes what belongs to it and gives the rest to whatever is at its DOUT. A resistor of up to 4.7 kΩ in the wire changes nothing; other parts between, such as a gate, do not pass the colours on.
- Its current follows its colours: 1 mA for each chip and 20 mA for each colour that is fully on. With a lower voltage it gets less.
- A program cannot see whether LEDs are there, but the Board panel says what is wrong: nothing at the pin, DOUT instead of DIN, no supply.
- The drawing makes dark colours brighter than their numbers, as the eye does.
- `rgbLedWrite()` works at every pin that can be an output, as on a real board. The message that there is no RGB LED comes only if nothing is connected.
- `FastLED.h` is written anew from the description of the library. Its macros need no `##`: `EVERY_N_MILLISECONDS` keeps its time in a function without a name.
- The interpreter learned `typedef void (*List[])();`, which was accepted before but lost its `[ ]`, and `RGB_BUILTIN` between `< >`.

## 88. Displays, clocks and memory

- `Component::memory` holds what a part keeps, at most 1 MiB. Its type says how long: nothing, until the simulation is reset (clocks with their battery), or always (EEPROM, flash, SD card,
  and the flash memory of a board). Projects that hold some are written with `formatVersion` 4, all others as before.
- A clock begins at a date in its values, never at that of the computer, so results can be repeated. `__DATE__` and `__TIME__` are the same moment.
- An SD card answers the usual start of a card, then commands of our own for whole files. No program sees sectors. What is written is on the card at once, also without `close()`.
- `devices::Picture` has three kinds: dots, digits with segments, and a colour for each dot. Libraries for colour displays draw letters and areas as windows, and long messages go in one piece.
- Four MAX7219 in a row are one part. The single module has no DOUT.
- The LCD with sixteen wires shows nothing without a voltage at V0, and says so. It never drives its data wires, because `LiquidCrystal.h` does not read.
- `FILE_WRITE` begins a file anew, as on a real ESP32 and other than on an Arduino UNO.
- Tests that were adapted: the counts of parts; `devices_test.cpp` allows chips on SPI without an output, because displays have none; `edit_test.cpp` treats the keys of the key pad like sliders;
  two lines of `project_file_test.cpp` and `version_test.cpp` name the newest version of the file.

## 89. A network inside the simulator

- `net/` is a library of its own that knows no other. It opens no socket of the operating system, and the app does not link Qt Network. `mcu` knows only the interface `mcu::Radio`; `io/wireless.h` joins both.
- MQTT 3.1.1 and HTTP/1.1 go over the simulated connections byte by byte. So a program that writes a request by hand with `WiFiClient` works too, and a mistake in one looks like on a real board.
- What a board does reaches another one after at least 1 ms, and no board runs past an event that is not done. So the result does not depend on the slices of time.
- Boards still stay 5 µs apart. The road map wanted 1 ms for boards that share no wire. Measured with four boards that never wait, that saves a third, but
  pins would change up to 1 ms too early or too late for the rest of the circuit.
- The time from the network begins on 1 January 2027 at 12:00 UTC and never comes from the computer, like the clocks of entry 88.
- What switches and sliders of the dashboard send is retained. Otherwise a board that starts after a click would not know the state that the user sees.
- The browser shows text, links and forms with the text widget of Qt. A real one with JavaScript would need Qt WebEngine, more than 100 MB, and could reach the internet.
- `server.authenticate()` lets everybody in and says so, because the browser has no window to log in.
- `ArduinoJson.h`, `PubSubClient.h`, `HTTPClient.h` and `WebServer.h` are written anew from their descriptions: the same functions, not their text.

## 90. Texts of parts, and parts without pins

- A name, password, topic or page lies in `Component::texts`. Projects that hold some are written with `formatVersion` 5, all others as before. A password is written as it is, because it opens nothing real. Do not use one of your own there.
- Routers and the dashboard have no pins and take no part in the solver.
- Tests that were adapted: the counts of parts; `edit_test.cpp`, `file_test.cpp` and `analog_parts_test.cpp` choose only parts with pins where they draw wires or measure;
  `project_file_test.cpp` and `version_test.cpp` name the newest version of the file; `mcu_errors_test.cpp` uses `BluetoothSerial.h` as the library that is missing, because `WiFi.h` is there now.

## 91. Which side of a voltage is +

- The curve of a part is the voltage of pin 0 against pin 1, and its current enters at pin 0. A resistor turned around therefore reads below zero all the time.
- The sign is not turned by itself: with an alternating voltage there is no right side, and a number that changes its sign on its own would be a wrong number.
  A small + beside pin 0 shows where it is counted from, as long as the part has a curve.

## 92. Radio and wired buses

- LoRa goes through `net::Air`: modules stand along a line, the loss follows 20·log10(f in MHz) − 27.55 + 35·log10(d),
  and a packet close to the noise is lost by a fixed series. So results can be repeated, and the user sets the loss by moving a module.
- CAN is moved as whole frames with the time that their bits take. Devices on the same two nets and with the same speed hear it.
  Arbitration bit by bit would cost much and show a student nothing that a frame view does not.
- The CAN controller of the ESP32 is a library over serial port 1 to the transceiver, not a part of the interpreter:
  the wires must still be right, and the interpreter stays small. The price is that `Serial1` is taken while it runs.
- RS-485 is real pulses on two nets, so the direction pins DE and RE matter as on a real board.

## 93. Power

- A battery is a source in line with a very large capacitor. So it runs empty without a new element in the solver. Its curve is a straight line from 4.2 to 3.0 V.
- A switching converter is calculated with mean values: a steady output, and an input current set from the last solution (85 % of the power arrives).
  It works only in the circuit with boards or converters, which then runs at the speed of the wall.
- A board takes typical currents for its state. They are not measured values of one development board, and the report says so.
- The report measures: it adds up current times time. The life of a battery is its capacity divided by the mean current, as one calculates it by hand.
  A lower voltage at the end, self-discharge and temperature are left out.
- While every board is in a deep sleep, the simulated time runs a hundred times faster.
- A part must not switch itself by a voltage that its switching changes at once. The charger did, and the solver stood still.

## 94. Analog, second round: JFET, transformer, 555 and frequency response

- A JFET is the channel of the MOSFET behind a gate whose voltage is shifted by a source inside,
  so that it conducts at 0 V and closes at the pinch-off voltage. The solver learns nothing new.
- A transformer needs two inductors in one field, which no ideal element could stand for. The
  solver got one: an inductor whose current also follows the voltage of another one. A large
  resistor inside joins the two sides, so that an unused or floating secondary has a voltage.
- The 555 is made of comparators, a small capacitor that remembers, and contacts. Its discharge
  pin has 10 ohms, so an oscillator is a little slower at the lower end than the short formula says.
- The frequency response is calculated, not measured: the circuit is made linear at its operating
  point and solved once for each frequency with complex numbers. It is exact, fast and does not move
  the running simulation. It says nothing about distortion, and op-amps here have no highest frequency.
- Found on the way: a capacitor that empties for a long time reached numbers too small to calculate
  with, and the circuit was reported as unsolvable. Charges below 1e-30 are now 0.

## 95. Analog, second round: crystal, Darlington, controlled sources and power electronics

- A Darlington is two of the transistors we have, each with about the square root of the gain.
- A crystal is its usual equivalent circuit. In the frequency response the range can now be much
  narrower than a decade, because its peak is a few hertz wide.
- The four controlled sources are ideal, with 10 mOhm inside where a voltage comes out or a current
  goes in. Less would leave too few digits to calculate with.
- SCR, triac, diac and unijunction transistor remember on a small capacitor that they are on, as the
  555 does. Gate currents and holding currents are parameters.
- An IGBT is a MOSFET that gives the base current of a PNP transistor.
- Found on the way, by the random circuits: the currents of the pins were wrong where the collector of
  a transistor lies inside a part (only the Darlington does that, in the unused direction).
- Where Newton's method does not find the balance, the solver now turns up all sources from nothing,
  in steps. It found two circuits of parts that existed before and had been reported as unsolvable.
- Following the circuit with a small capacitor at every node gave up as soon as one step could not
  be followed. It now takes that step again, shorter. Because such short steps can also end in a
  balance that cannot last, the result is looked at for that before it is shown. A random circuit
  with a controlled source needed this: its balance is at thousands of volts, which the teaching
  models allow and a real part would not survive. One of 385 random circuits still has a lasting
  balance that the solver does not find, and says it cannot solve it.

## 96. A review of speed and correctness before version 1.0

What was looked at on 2027-01-01: every example in the real window, large circuits, circuits of any parts wired at
random, damaged files, programs with typing mistakes, memory during long runs, and the memory checker of the compiler.
What was decided on the way:

- The matrix of a circuit is mostly zeros. For each part of a circuit the solver now makes a plan once: in which order
  the rows are used, and which places can ever hold a number. All later matrices of that part follow the plan. The
  result is corrected once by what is left over; if it is still not exact enough, the whole matrix is solved as before.
  So a plan never changes a result. Making it costs a little time once, and saves much in each of the many steps.
- Newton's method ends when current and curve agree to one part in a billion. Near 0 V the voltages themselves
  cannot be written that exactly, and a charger without an input was reported as unsolvable. The comparison now allows
  for the last digit of the voltages that go into it.
- The model of the TP4056 let current flow back from the cell to an input without voltage, 74 uA and in one case
  13 mA. A real one takes less than 2 uA. Its inner diode and resistors were chosen anew.
- A part of the circuit with a fault has no equations. A jump of a square wave elsewhere must not touch them; it did,
  and the program crashed.
- The mark on a faulty part follows the faults themselves, not only how many there are.
- A symbol is drawn again only when something it shows has changed. Symbols that show their load say so
  (`Symbol::showsLoad`). The dots of the grid are kept as a picture.
- The broker asks to be woken once, for the earliest thing it waits for. Before, each client added a wake-up that
  planned the next one, and memory grew as long as the circuit ran.
- The RS-485 example led 5 V into a pin of the ESP32. A diode and a resistor keep them away. Two resistors, as at the
  HC-SR04, would not do: while the chip sends, its output is open and the pin would fall to 0, which a serial port
  takes for a message.
- Tests keep all of this: `any_circuit_test.cpp` uses circuits of any parts at random (`ANY_CIRCUITS`, `ANY_FIRST` and
  `ANY_SHOW` choose how many, from which one, and show them), `file_test.cpp` spoils the files of all examples, and
  the test of the examples asks that none of them overloads a part.
