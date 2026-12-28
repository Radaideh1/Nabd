# Component library: what is there and what is missing

Compared with the component list of CircuitMaker (49 groups, many parts are in
several of them). Names of that program are only used to find the same function here.
Pins, symbols and texts are our own work.

## Works today

| Group | Parts |
|---|---|
| Inputs | switch, push button, clock, constant 0 and 1, pulser, hex key pad, data sequencer, pull-up and pull-down resistor |
| Outputs | LED, logic display, digit display, 7-segment display (common cathode and common anode), ASCII display, traffic light |
| Gates | AND, OR, NOT, NAND, NOR, XOR, XNOR with 2 to 8 inputs, the same with open collector (except OR and NOR), De Morgan symbols, buffer, tri-state buffers with both kinds of enable |
| Memory | SR and D latch, D, JK and T flip-flop, register, counter, ROM (32 bytes), RAM (1024 bytes) |
| Blocks | multiplexers, decoders, 7-segment decoder |
| 74 series | 117 chips |
| 4000 series | 67 chips |
| Analog parts | ground, resistor, potentiometer, capacitor, inductor, switch in a line |
| Analog diodes | diode, Schottky diode, Zener diode, LED with two pins, bridge rectifier |
| Analog transistors | NPN and PNP transistor, N-channel and P-channel MOSFET |
| Analog sources | battery, voltage source, current source, sine source, square wave source |
| Analog meters | voltmeter, ammeter |
| Instruments | timing diagram and curves of voltage and current (in place of SCOPE) |

Other names for parts we have: Logic Switch is our switch, +V is the constant 1
or a voltage source, Ground is the constant 0 or our analog ground, Lamp is the LED, "Buffer 3S Quad" is the 74125, the flip-flops
with set and reset (SR, SRN, RN) are ours with S and R, or the 7474, 7476 and 74107.

Digital and analog parts can be wired together (docs/decisions.md, entry 53).

## IoT

The parts for sensors, boards, displays and networks and their order are in [iot.md](iot.md).

## Digital parts still missing

| Part | Why |
|---|---|
| 4006, 4505, 4519, 4531, 4731, 7439, 74199 | No pinout that we are sure of. A chip with wrong pins would teach something wrong. Each one can be added when we have its data sheet |
| ASCII key, 4x4 matrix switch | The matrix needs contacts that conduct in both directions |
| Stepper and DC motor, car, rocket, window | Animations; possible with the present engine |
| 4051 to 4053, 4066 | Analog switches: signals pass in both directions |
| Bus with several bits as one wire | Changes the editor and the file format |

## Analog parts still missing

The analog engine (folder `analog/`) follows circuits through time. The next
steps are agreed in `CLAUDE.md`: analog and digital parts in one circuit comes next.

What is not part of these steps, by how many students need it:

| Order | Parts | Used by |
|---|---|---|
| 1 | fuse, lamp, push button and changeover switch | all fields of engineering, physics |
| 2 | frequency response, transformer, crystal | communications, power |
| 3 | Darlington pairs, JFETs | electronics |
| 4 | ideal op-amp, comparator, controlled sources, voltage reference and regulator | electronics, control, biomedical |
| 5 | 555 timer, A/D and D/A converter, opto isolator, relay: here both engines meet | mechatronics, embedded systems |
| 6 | DC and stepper motor, buzzer, speaker, photo diode, photo transistor, photo resistor | mechatronics, IoT |
| 7 | SCR, triac, diac, IGBT, unijunction transistor | power electronics |
| 8 | function blocks: integrator, differentiator, summer, gain, limiter, multiplier, divider, transfer function, slew rate | control |
| 9 | PLL, VCO, modulators, variable gain amplifiers, analog multiplexers, named amplifiers and references (AD620, AD633, REFxx ...) | communications, instrumentation |
| 10 | MESFETs, vacuum tubes, tunnel and Shockley diodes, coupled cores | few courses |

Only for drawing, without any function in a simulation: connectors (DB, IDC, SIP,
jacks, AC plugs), antennas, cables, warning signs, resistor packs as a package. They
belong to PCB design, which is not in scope.
SPICE controls (`.IC`, `.NODESET`, plot variables) become settings of the analog
engine and not parts.
