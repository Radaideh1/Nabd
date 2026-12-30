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
| I5 | Buses (UART, I²C, SPI, 1-Wire) and the sensors on them | **Done:** a weather station prints temperature, humidity and pressure |
| I6 | Displays, clocks and memory | **Done:** the weather station shows its values and writes them to an SD card with the time |
| I7 | Movement: motors, drivers, distance and motion sensors | **Done:** a servo points to the measured distance |
| I8 | Network inside the simulator: Wi-Fi, HTTP, MQTT, dashboard | **Done:** two boards exchange values through an MQTT broker, and a dashboard shows them and switches a lamp |
| I9 | LoRa, BLE, RFID, GNSS, infrared, RS-485 with Modbus, CAN, Ethernet | **Done:** a sensor node reaches a gateway through LoRa, and the gateway passes the values on through MQTT |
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

**I5, buses and sensors (done).** I²C, SPI, 1-Wire and serial ports (UART), and a view of the messages on them.
DHT11, DHT22, DS18B20, HC-SR04, SHT31, AHT20, BME280, BMP280, BH1750, MPU6050, ADS1115, INA219; BME680; VEML7700,
TSL2561, TCS34725, APDS-9960; SGP30, CCS811, SCD41, MH-Z19B, PMS5003; MCP3008, MCP4725; PCF8574, MCP23017, TCA9548A;
INA226, ACS712; MPR121; thermocouple with MAX6675.

**I6, displays, clocks and memory (done).** OLED 128×64 with SSD1306 and SH1106; LCD 16×2 and 20×4 over I²C and with sixteen wires; colour displays
ST7735, ST7789, ILI9341; TM1637 with four digits, MAX7219 with digits and with matrices; strip and ring of WS2812B; key pad 4×4. Clocks DS1307 and DS3231;
AT24C32, W25Q80, SD card; `Preferences` and `EEPROM` of the board.

**I7, movement (done).** Servos SG90 and MG996R, FS90R that turns without end, stepper motors 28BYJ-48 and NEMA 17, brushless motor with its controller;
drivers L293D, L298N, TB6612, DRV8833, A4988, DRV8825; PCA9685 for sixteen servos. Distance: HC-SR04 (of step I5), VL53L0X, Sharp GP2Y0A21.
Position: ADXL345, BNO055, HMC5883L. Load cell with HX711, rotary encoder, water flow sensor YF-S201, anemometer, rain gauge.

**I8, network inside the simulator (done).** Router, MQTT broker, web server; dashboard with value, gauge, switch, slider and curve; a small browser.
Joining with failures, connections, HTTP, MQTT with retained messages, last will and quality of service, ESP-NOW, time ([programs.md](programs.md)).

**I9, radio and industrial links (done).** LoRa (SX1276, SX1262), Bluetooth Low Energy between boards and with the phone
of the simulator, RFID (MFRC522), GNSS (NEO-6M) with a position to choose, infrared remote control, RS-485 (MAX485) with a
Modbus sensor, CAN (MCP2515, and the controller of the ESP32 with an SN65HVD230), Ethernet (W5500).

**I10, power (done).** A lithium cell that runs empty, TP4056, LM2596 and MT3608, solar cell, MAX17048, a fuse that recovers,
TVS diode, supervisor, deep and light sleep, boards without the USB cable, and a power report. Other kinds of batteries are not there.

## What stays out

- Real networks, cloud services and accounts. The network of step I8 is inside the program,
  so that it works in every classroom and without the internet.
- Radio waves as physics. A range and losses can be chosen.
- Exact copies of chips. As with the transistors, the parts are teaching models: right in
  what a program and a meter can see, not in every register.
- PCB design.

## Where programs are written: Visual Studio Code

Decided on 2026-12-28 by the project owner. There is no editor for code in NabdCircuit. A board
has a file (`.ino`):

- "Open in VS Code" opens it, and makes a small example first if there is none.
- NabdCircuit watches the file. After each saving it takes over the new program and starts the board again.
- Mistakes are shown with the number of the line, and a click opens that line in VS Code.
- The project file keeps the path relative to itself, so that a folder can be handed in or passed on.
- Any other editor works too. If VS Code is missing, the program says so and offers the usual editor of the system.

An extension for VS Code, with the simulation or its messages inside of it, can come later. It is not needed for this.

## What runs the program

VS Code writes a program but does not run it. NabdCircuit does that with an interpreter of its own (`mcu/`), decided on 2026-12-28.
It works offline and without installing anything, is the same for all boards, and can say in plain words what is wrong in which line.
It knows a part of C++ and the usual functions, see [programs.md](programs.md), and not every library.

The other way was to imitate the processor itself. That runs real firmware, but needs an emulator for each family
(AVR, Xtensa, RISC-V, ARM) and a compiler that the student must install. It can follow later for programs that need a library which
the interpreter does not know.
