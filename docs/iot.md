# IoT: what is planned, in which order

Decided on 2026-12-28. The source for the list of parts is the reference that the project owner
collected (platforms, sensors, actuators, power, displays, communication, labs). This file says
in which step each group comes. A part is only marked as done when it works in the window
and has a test.

## Steps

| # | Adds | Done when |
|---|------|-----------|
| I1 | Digital and analog parts in one circuit | **Done.** A gate drives an LED through a resistor and a transistor |
| I2 | Sensors and outputs that need no program | **Done.** A light sensor with a comparator switches a lamp through a relay |
| I3 | The first board with a program: pins, analog inputs, PWM, time, serial monitor | **Done.** "Blink", "button" and "read a potentiometer" run on an ESP32 |
| I4 | More boards of the ESP32 family | **Done.** The same program runs on the ESP32, S3, C3, C6, S2 and the C3 SuperMini |
| I5 | Buses (UART, I²C, SPI, 1-Wire) and the sensors on them | **I²C, 1-Wire and twelve sensors are done:** a weather station prints temperature, humidity and pressure. UART, SPI and the other sensors are missing |
| I6 | Displays, clocks and memory | **OLED and LCD over I²C are done:** the weather station shows its values. Clocks and memory, which store them, are missing |
| I7 | Movement: motors, drivers, distance and motion sensors | **Servos, stepper motors and six drivers are done:** a servo points to the measured distance. The other sensors, the brushless motor and the PCA9685 are missing |
| I8 | Network inside the simulator: Wi-Fi, HTTP, MQTT, dashboard | Two boards exchange values through an MQTT broker, and a dashboard shows them |
| I9 | LoRa, BLE, RFID, GNSS, RS-485 with Modbus, CAN | A sensor node reaches a gateway through LoRa |
| I10 | Power: batteries, chargers, sleep, power budget | The simulator tells how long a node runs on its battery |

Each step ends like the milestones: tested, described, committed, tried by the user.

## Parts of each step

**I2, without a program (done).** Photo resistor, photo diode, photo transistor; NTC and PTC
thermistor, LM35, TMP36; soil moisture, rain and water level; gas sensors of the MQ family;
force and flex sensor; microphone; reed switch, Hall sensor, tilt and vibration
switch, touch sensor, PIR motion sensor; push button, changeover switch. Lamp, active buzzer
(the passive one needs a program: I3), DC motor, fan, pump, solenoid, relay, fuse, RGB LED. Op-amp (LM358), comparator (LM393),
opto isolator (PC817), Darlington driver (ULN2003); regulators 7805, 7812, LM317, AMS1117.

**I3, the first board (done).** ESP32 DevKit with 30 pins. It came before the Arduino UNO because the project owner wished so.
5 V at one of its pins already gives a warning. What its programs can use is listed in [programs.md](programs.md).

**I4, more boards (done).** ESP32-S3, C3, C6, S2 and the C3 SuperMini. Set aside on 2026-12-28, because the project owner wants to
concentrate on the ESP32: Arduino UNO, NANO, MEGA 2560; ESP8266; Raspberry Pi Pico and Pico W; STM32 Nucleo, Blue Pill, Black Pill;
level shifters (BSS138, TXS0108E).

**I5, buses and sensors.** Done: DHT11, DHT22, DS18B20, HC-SR04, SHT31, AHT20, BME280, BMP280, BH1750, MPU6050, ADS1115, INA219.
Missing: UART and SPI; BME680; VEML7700,
TSL2561, TCS34725, APDS-9960; SGP30, CCS811, SCD41, MH-Z19, PMS5003; MCP3008, MCP4725; PCF8574, MCP23017, TCA9548A;
INA226, ACS712; MPR121; thermocouple with MAX6675. A view that decodes what is on a bus.

**I6, displays, clocks and memory.** Done: OLED 128×64 with SSD1306, LCD 16×2 and 20×4, all over I²C.
Missing: LCD with parallel wires, SH1106, small colour TFT,
TM1637, MAX7219 with a matrix, WS2812B; DS1307, DS3231; AT24C32, W25Q flash, SD card.

**I7, movement.** Done: servos SG90 and MG996R, stepper motors 28BYJ-48 and NEMA 17; drivers L293D, L298N, TB6612, DRV8833, A4988, DRV8825.
The distance comes from the HC-SR04 of step I5. Missing: brushless motor with controller, servo that turns without end, PCA9685; VL53L0X, Sharp infrared; ADXL345, BNO055, HMC5883L;
load cell with HX711, encoder, flow sensor, anemometer, rain gauge.

**I8 and I9, network.** Wi-Fi with access points and failures, HTTP, MQTT with topics, retained messages and
quality of service, dashboard; LoRa (SX1276, SX1262), BLE, RFID (MFRC522), GNSS (NEO-6M) with a position
to choose, RS-485 with Modbus, CAN (MCP2515), Ethernet (W5500).

**I10, power.** Li-ion and other batteries that run empty, TP4056, buck and boost converters, solar cell,
TVS diode and protection, supervisor, sleep of the boards.

## What stays out

- Real networks, cloud services and accounts. The network of step I8 is inside the program,
  so that it works in every classroom and without the internet.
- Radio waves as physics. A range and losses can be chosen.
- Exact copies of chips. As with the transistors, the parts are teaching models: right in
  what a program and a meter can see, not in every register.
- PCB design.

## Where programs are written: Visual Studio Code

Decided on 2026-12-28 by the project owner. There is no editor for code in CircuitLab. A board
has a file (`.ino`):

- "Open in VS Code" opens it, and makes a small example first if there is none.
- CircuitLab watches the file. After each saving it takes over the new program and starts the board again.
- Mistakes are shown with the number of the line, and a click opens that line in VS Code.
- The project file keeps the path relative to itself, so that a folder can be handed in or passed on.
- Any other editor works too. If VS Code is missing, the program says so and offers the usual editor of the system.

An extension for VS Code, with the simulation or its messages inside of it, can come later. It is not needed for this.

## What runs the program

VS Code writes a program but does not run it. CircuitLab does that with an interpreter of its own (`mcu/`), decided on 2026-12-28.
It works offline and without installing anything, is the same for all boards, and can say in plain words what is wrong in which line.
It knows a part of C++ and the usual functions, see [programs.md](programs.md), and not every library.

The other way was to imitate the processor itself. That runs real firmware, but needs an emulator for each family
(AVR, Xtensa, RISC-V, ARM) and a compiler that the student must install. It can follow later for programs that need a library which
the interpreter does not know.
