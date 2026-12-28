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
| Instruments | timing diagram (in place of SCOPE) |

Other names for parts we have: Logic Switch is our switch, +V and Ground are the
constants 1 and 0, Lamp is the LED, "Buffer 3S Quad" is the 74125, the flip-flops
with set and reset (SR, SRN, RN) are ours with S and R, or the 7474, 7476 and 74107.

## Digital parts still missing

| Part | Why |
|---|---|
| 4006, 4505, 4519, 4531, 4731, 7439, 74199 | No pinout that we are sure of. A chip with wrong pins would teach something wrong. Each one can be added when we have its data sheet |
| ASCII key, 4x4 matrix switch | The matrix needs contacts that conduct in both directions |
| Stepper and DC motor, car, rocket, window | Animations; possible with the present engine |
| 4051 to 4053, 4066 | Analog switches: signals pass in both directions |
| Bus with several bits as one wire | Changes the editor and the file format |

## Parts that need an analog engine

These parts work with voltage and current. Our engine knows only 0, 1, Z and X, so
they could be drawn but would not do anything. They are **not in the library**, so that
everything in it works. They need a second engine that solves the
circuit equations (as SPICE does). `CLAUDE.md` lists this as not in scope, so it is
a decision of its own. If it is taken, this is a sensible order, by how many
students need the parts:

| Step | Parts | Used by |
|---|---|---|
| 1 | resistor, variable resistor, capacitor, inductor, battery, voltage and current source, ground, switches, multimeter, voltage and current over time | all fields of engineering, physics |
| 2 | diode, Zener and Schottky diode, LED, bridge rectifier, fuse, lamp | electronics, power, mechatronics |
| 3 | signal generator, sine and pulse sources, frequency response, transformer, crystal | communications, power |
| 4 | bipolar transistors, Darlington pairs, MOSFETs, JFETs | electronics |
| 5 | ideal op-amp, comparator, controlled sources, voltage reference and regulator | electronics, control, biomedical |
| 6 | 555 timer, A/D and D/A converter, opto isolator, relay: here both engines meet | mechatronics, embedded systems |
| 7 | DC and stepper motor, buzzer, speaker, photo diode, photo transistor, photo resistor | mechatronics, IoT |
| 8 | SCR, triac, diac, IGBT, unijunction transistor | power electronics |
| 9 | function blocks: integrator, differentiator, summer, gain, limiter, multiplier, divider, transfer function, slew rate | control |
| 10 | PLL, VCO, modulators, variable gain amplifiers, analog multiplexers, named amplifiers and references (AD620, AD633, REFxx ...) | communications, instrumentation |
| 11 | MESFETs, vacuum tubes, tunnel and Shockley diodes, coupled cores | few courses |

Only for drawing, without any function in a simulation: connectors (DB, IDC, SIP,
jacks, AC plugs), antennas, cables, warning signs, resistor packs as a package. They
belong to PCB design, which is not in scope.
SPICE controls (`.IC`, `.NODESET`, plot variables) become settings of the analog
engine and not parts.
