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
| Analog parts | ground, resistor, potentiometer, capacitor, inductor |
| Analog switches | switch and push button in a line, changeover switch, relay, fuse |
| Analog chips | op-amp, comparator, optocoupler, ULN2003, regulators 7805, 7812, AMS1117 and LM317 |
| Sensors | photo resistor, photo diode, photo transistor, NTC, PTC, LM35, TMP36, soil moisture, water level, rain, gas, force, flex, microphone, reed switch, Hall sensor, tilt, vibration, touch, motion |
| Boards with a program | ESP32, ESP32-S3, C3, C6 and S2 board, ESP32-C3 SuperMini ([programs.md](programs.md)) |
| Climate and air sensors, for programs | DHT11, DHT22, DS18B20, thermocouple with MAX6675, SHT31, AHT20, BMP280, BME280, BME680, SGP30, CCS811, SCD41, MH-Z19B, PMS5003 |
| Light, colour and gestures, for programs | APDS-9960, BH1750, VEML7700, TSL2561, TCS34725 |
| Distance, position and motion, for programs | HC-SR04, VL53L0X, Sharp GP2Y0A21, MPU6050, ADXL345, BNO055, HMC5883L |
| Weight, turning, flow, wind, rain, for programs | load cell, HX711, rotary encoder, water flow sensor YF-S201, anemometer, rain gauge |
| Converters, meters, more pins, for programs | ADS1115, MCP3008, MCP4725, INA219, INA226, ACS712, PCF8574, MCP23017, PCA9685, TCA9548A, MPR121 |
| Clocks and memory, for programs | DS1307, DS3231, AT24C32, W25Q80, SD card |
| Displays and keys for programs | OLED 128×64 (SSD1306, SH1106), colour displays ST7735, ST7789 and ILI9341, four digits with TM1637, eight digits, an 8×8 and a 32×8 LED matrix with MAX7219, LCD 16×2 and 20×4 over I²C and with sixteen wires, key pad 4×4, LED strip with 8 and LED ring with 16 WS2812B |
| Network and dashboard | Wi-Fi router, MQTT broker, web server; value, gauge, switch, slider and curve that show or send an MQTT topic |
| Motors and drivers | servos SG90 and MG996R, FS90R that turns without end, brushless motor with controller, stepper motors 28BYJ-48 and NEMA 17; drivers L298N, L293D, TB6612, DRV8833, A4988, DRV8825 |
| Lamps, motors and sound | lamp, RGB LED, buzzer, DC motor, fan, water pump, solenoid |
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

Radio and industrial links: SX1276 and SX1262 (LoRa), Bluetooth between boards and with a phone, MFRC522 (RFID), NEO-6M (GPS),
infrared receiver with remote, MAX485 and a Modbus sensor, MCP2515 and SN65HVD230 (CAN), W5500 (Ethernet).

Power: a lithium cell, TP4056, solar cell, LM2596, MT3608, MAX17048, a fuse that recovers (PTC), TVS diode, voltage supervisor.
Simulation, Power report tells what each part takes and how long the battery lasts.

## Digital parts still missing

| Part | Why |
|---|---|
| 4006, 4505, 4519, 4531, 4731, 7439, 74199 | No pinout that we are sure of. A chip with wrong pins would teach something wrong. Each one can be added when we have its data sheet |
| ASCII key | Not begun. For boards there is a 4×4 key pad with rows and columns |
| Car, rocket, window | Animations; possible with the present engine |
| 4051 to 4053, 4066 | Analog switches: signals pass in both directions |
| Bus with several bits as one wire | Changes the editor and the file format |

Analog, second round, first part: N- and P-channel JFET, a transformer, the 555 timer, and
the frequency response (Simulation, Frequency response: gain and phase from a voltage source to
any part with two pins).

Analog, second round, second part: quartz crystal, NPN and PNP Darlington, the four controlled
sources, IGBT, SCR, triac, diac and unijunction transistor.

## Analog parts still missing

By how many students need it:

| Order | Parts | Used by |
|---|---|---|
| 1 | voltage reference, 7905 | electronics, biomedical |
| 2 | A/D and D/A converter: here both engines meet | mechatronics, embedded systems |
| 3 | speaker, multimeter, signal generator | mechatronics, IoT |
| 4 | function blocks: integrator, differentiator, summer, gain, limiter, multiplier, divider, transfer function, slew rate | control |
| 5 | PLL, VCO, modulators, variable gain amplifiers, analog multiplexers, named amplifiers and references (AD620, AD633, REFxx ...) | communications, instrumentation |
| 6 | MESFETs, vacuum tubes, tunnel and Shockley diodes, coupled cores | few courses |

Only for drawing, without any function in a simulation: connectors (DB, IDC, SIP,
jacks, AC plugs), antennas, cables, warning signs, resistor packs as a package. They
belong to PCB design, which is not in scope.
SPICE controls (`.IC`, `.NODESET`, plot variables) become settings of the analog
engine and not parts.
