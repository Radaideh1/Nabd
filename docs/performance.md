# Engine performance

Run `engine_bench` from a Release build; the optional argument is the number of
seconds per circuit. An event is one output change.

| Circuit | Events per second |
|---|---|
| Chain of 10,000 NOT gates (one event at a time) | 14.7 to 14.8 million |
| Random circuit of 10,000 two-input gates | 7.3 to 7.5 million |

Measured on 2026-12-27: AMD Ryzen 3 7320U laptop, Windows 11, MSVC 19.44,
Release, four runs in a row, each the best of five parts. An earlier single run
reached 24.6 and 12.4 million; the likely reason is the processor's variable
clock speed, so compare numbers only when they were measured together.

Measured again on 2026-12-28, after the timing diagram, pull resistors and two-way
pins were added to the engine: 23.5 and 12.2 million, in two runs. That is the level
of the earlier single run, so the additions cost nothing that can be seen.

The benchmark also checks that running the engine allocates no memory. ctest
runs a short version for that check only, not for the speed. The check is off
in MSVC Debug builds, where every `std::vector` allocates a debugging helper.

## Analog engine

`analog_bench` measures one complete solution, the best of five:

| Circuit | Time |
|---|---|
| Ladder of resistors, 10 nodes | 0.02 ms |
| Ladder of resistors, 100 nodes | 0.2 ms |
| Square net, 10 x 10 nodes | 0.2 ms |
| Square net, 20 x 20 nodes | 2.4 ms |

Measured on 2026-12-28 on the same laptop. In another run on that day the numbers were
about 1.6 times as large; the clock speed of the processor changes.

A circuit that changes with time needs many steps. Low-pass filters in a line behind a
square wave of 1 kHz, 20 periods, the best of three:

| Filters | One step | Steps for a period |
|---|---|---|
| 1 | 0.3 us | 210 |
| 10 | 2.2 us | 270 |
| 50 | 35 us | 290 |

Diodes need several solutions for each step, because their curve is not a line. Bridge
rectifiers with a capacitor and a load, side by side at one source of 1 kHz:

| Rectifiers | One step | Steps for a period |
|---|---|---|
| 1 | 7.8 us | 170 |
| 10 | 81 us | 170 |

Transistors, with 1 kHz at the input:

| Circuit | One step | Steps for a period |
|---|---|---|
| 1 amplifier | 5.3 us | 130 |
| 10 amplifiers side by side | 74 us | 130 |
| 10 CMOS inverters in a row, square wave | 120 us | 4 |
| 1 op-amp, gain of 10 | 8.6 us | 130 |
| 10 op-amps at the same supplies | 320 us | 130 |

An op-amp has several nodes inside, and ten at the same supplies are one large area, so this is the slowest circuit
here. With automatic speed the window shows one period in a second, which takes 42 ms of work.

The inverters have no capacitor, so nothing happens between two edges, and since 2026-12-28 one long step covers
that time. Before, it took 150 short ones.

Both engines in one circuit (`mixed_bench`): digital outputs that drive an LED each and all
change at the same moment. Every change sets up the analog circuit anew.

| Outputs | One change of all |
|---|---|
| 1 | 13 us |
| 10 | 91 us |
| 30 | 290 us |

An ESP32 board with a program (`board_bench`). The time is what one second of the simulated circuit needs:

| Program | Work for one second |
|---|---|
| Blink with an LED | 0.1 ms |
| Reads a button all the time | 45 ms |
| The same, beside a capacitor that charges | 83 ms |
| `analogRead()` all the time | 9 ms |
| PWM of 1 kHz on an LED | 15 ms |
| PWM of 5 kHz on an LED | 74 ms |
| PWM of 1 kHz on a capacitor | 30 ms |
| Calculates with `float` all the time | 160 ms |
| Reads a BME280 all the time (I²C) | 10 ms |
| Reads a DHT22 every two seconds | 2 ms |
| Reads a DS18B20 all the time (1-Wire) | 190 ms |
| Sends one LoRa packet after the other (measured 2026-12-30) | 60 ms |
| Draws on an OLED all the time | 23 ms |
| Writes on an LCD all the time | 8 ms |
| Asks an MH-Z19B all the time (serial port, 9600 baud) | 1 ms |
| Sends all the time over a serial port with 115200 baud | 390 ms |
| Reads an MCP3008 all the time (SPI) | 930 ms |
| The same with four pins that the program switches itself | 3400 ms |
| Two tasks that send a value through a queue a thousand times in a second | 1 ms |
| Four tasks that never wait, on two cores | 350 ms |
| Servo that moves all the time | 1 ms |
| Reads an HX711 or a VL53L0X all the time | 4 ms |
| FastLED: a rainbow on 24 LEDs again and again | 61 ms |
| ILI9341: fills the screen and writes, again and again | 38 ms |
| Adds a line to a file on an SD card all the time | 450 ms |
| Text that moves on four matrices with MAX7219 | 125 ms |
| Sends an MQTT message and gets it back, all the time | 200 ms |
| Asks a web server and reads its JSON, all the time | 10 ms |
| Three servos at a PCA9685, 50 Hz | 3 ms |
| Sixteen LEDs at a PCA9685, each with another brightness, 1000 Hz | 1230 ms |
| Stepper motor behind an A4988, 1000 steps in a second | 120 ms |
| DC motor behind an L298N, PWM of 1 kHz | 780 ms |

Measured again after phase 1 (tasks, classes, templates): the programs above are as fast as before.
Measured again after phase 2 (displays, clocks, memory): as fast as before. A line on the SD card takes the same time after ten seconds as at the beginning, so a longer file does not slow it down.

Measured again after phase 3 (network): the serial port and the MCP3008 took 420 to 490 ms and 1040 to 1060 ms. That is more than in the table, but the version before phase 3, run in turn with it on the same day, took 410 to 460 ms and 1040 to 1160 ms. So the computer was slower that day, not the program.

Several boards in one circuit, for each second (they stay 5 µs apart, see entry 89 in [decisions.md](decisions.md)):

| Boards | that only count | that ask a pin all the time |
|---|---|---|
| 1 | 36 ms | 71 ms |
| 2 | 122 ms | 175 ms |
| 4 | 230 ms | 358 ms |
| 6 | 333 ms | 490 ms |

Boards that wait with `delay()`, as most do, take about 1 ms.

So most programs that never wait leave about 80 % of the time free or more. What costs time is each real change of a level in the circuit:

- An MCP3008 that is asked without any pause switches CS and DOUT for every value, and gives one after the other. Usual programs wait
  between two measurements and need far less. With SPI out of `digitalWrite()` and no pause, the circuit runs slower than a clock on
  the wall; its results stay the same.
- A motor with PWM behind an L298N: the current rises and falls a thousand times in a second through six
  diodes. It took 2700 ms before the changes of entry 70 in [decisions.md](decisions.md).
- Sixteen different outputs of a PCA9685 with 1000 Hz are 17,000 changes in a second. This is the only new part that can be slower than a clock on
  the wall. With `setPWMFreq(200)`, which is enough for lamps, it needs a fifth of that.
- Before entry 75 a switched pin cost two to three times as much: 1290 ms for the serial port, 2400 ms and 9770 ms for the MCP3008, 460 ms for the DS18B20.

With automatic speed the window needs a few hundred steps per second, so there is much
room. A circuit that is too large for the chosen speed runs slower and does not block.

Since 2027-01-01 the solver leaves out the zeros of the matrix (entry 96 in [decisions.md](decisions.md)). The version
before and the new one, one after the other on the same day:

| Circuit | Before | Now |
|---|---|---|
| One complete solution, ladder of 100 nodes | 0.37 ms | 0.44 ms |
| One complete solution, net of 10 x 10 nodes | 0.38 ms | 0.57 ms |
| One complete solution, net of 20 x 20 nodes | 3.2 ms | 3.5 ms |
| One step, 50 low-pass filters | 31 us | 6.1 us |
| One step, 1 bridge rectifier | 4.5 us | 4.6 us |
| One step, 10 bridge rectifiers | 47 us | 35 us |
| One step, 10 amplifiers | 57 us | 29 us |
| One step, 10 CMOS inverters | 73 us | 45 us |
| One step, 1 op-amp | 8.4 us | 4.2 us |
| One step, 10 op-amps | 307 us | 68 us |
| One step, lamp dimmer with a triac | 465 us | 96 us |
| One step, 555 that blinks | 51 us | 24 us |

The first solution is a little slower, because it makes the plan. It happens once after each change of the circuit;
the steps come by the hundred in every second.

## The real window

`window_bench [seconds for each] [part of a name] [seconds the circuit has run before]` opens every example, and some large
circuits, in the real window. It tells how much of the time the window is busy, how long it does not answer at most, and whether the circuit keeps
up with the clock on the wall. `WIDGETS=1` also shows what each panel needs for drawing. A frame has 16 ms.

Measured on 2027-01-01 without a screen (`QT_QPA_PLATFORM=offscreen`), 127 examples and 4 large circuits:

| | Before | Now |
|---|---|---|
| Busy, mean of all | 22.5 % | 11.3 % |
| Unijunction oscillator, busy | 92 % | 57 % |
| Lamp dimmer with a triac, busy | 88 % | 36 % |
| The same: speed it reaches | 59 % | 90 % |
| Rainbow on 24 LEDs, busy | 84 % | 25 % |
| Transistor amplifier, busy | 62 % | 20 % |
| Dragging one part among 50 full adders | 42 ms | 5 ms |
| Dragging one part among 200 voltage dividers | 117 ms | 17 ms |
| Undo and redo among 200 voltage dividers | 143 ms | 33 ms |

The curves are drawn most slowly when they are full: a low-pass filter that has run for two minutes needs 6.4 ms for a frame
instead of 3.1 ms.

Moving all parts of a large circuit at once is still slow: 50 ms for 50 full adders, 128 ms for 200 voltage dividers.

2,400 circuits of any parts, wired at random (`any_circuit_test.cpp`), needed 19 ms at most for a frame of the simulation,
129 ms before the changes.
With the memory checker, which makes everything many times slower, the longest took 250 ms.

## Next

- The unijunction oscillator: after each switching the solver begins with the shortest step again.
- Programs that change a pin ten thousand times in a second, see the table of the boards.
- The event queue of the digital engine is a plain binary heap. Nothing has been too slow for it so far.
