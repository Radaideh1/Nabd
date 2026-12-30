# Programs for the boards

Write the program in Visual Studio Code or any other editor, choose the file at the board (double-click it), and it runs.
Each time the file is saved, the board starts with the new version. No compiler and no Arduino software is needed.

## Boards

| Board | `LED_BUILTIN` | I²C: SDA, SCL | `analogRead()` at |
|---|---|---|---|
| ESP32 DevKit, 30 pins | 2 | 21, 22 | 32 to 36, 39, 25 to 27, 0, 2, 4, 12 to 15 |
| ESP32-S3 DevKitC-1 | RGB LED, 48 | 8, 9 | 1 to 20 |
| ESP32-C3 DevKitM-1 | RGB LED, 8 | 8, 9 | 0 to 5 |
| ESP32-C3 SuperMini | 8, on when LOW | 8, 9 | 0 to 5 |
| ESP32-C6 DevKitC-1 | RGB LED, 8 | 23, 22 | 0 to 6 |
| ESP32-S2 Saola | RGB LED, 18 | 8, 9 | 1 to 20 |

The numbers at the pins are those for the program.

- ESP32: pins 34, 35, 36 and 39 are only inputs and have no resistors inside. The S2 has this at pin 46.
- The pins stand 3.3 V and 40 mA. 5 V gives a warning, like a short circuit.
- 3V3 gives up to 500 mA. VIN or 5V has the 5 V of USB. EN or RST at ground holds the program; let go, it starts again.
- The board is supplied over USB. Its GND is the ground of the circuit.
- An RGB LED is used with `rgbLedWrite(RGB_BUILTIN, red, green, blue)`, `Adafruit_NeoPixel`, or `digitalWrite(LED_BUILTIN, HIGH)` for white.

## Functions

| Group | What works |
|---|---|
| Pins | `pinMode` (also `INPUT_PULLUP`, `INPUT_PULLDOWN`), `digitalWrite`, `digitalRead` |
| Analog | `analogRead`, `analogReadMilliVolts`, `analogReadResolution`, `analogWrite` with its resolution and frequency, `dacWrite` |
| PWM of the ESP32 | `ledcAttach`, `ledcSetup`, `ledcAttachPin`, `ledcWrite`, `ledcWriteTone`, `ledcDetach`; `tone`, `noTone` |
| Time | `delay`, `delayMicroseconds`, `millis`, `micros`, `pulseIn` |
| Interrupts | `attachInterrupt`, `attachInterruptArg`, `detachInterrupt`, `noInterrupts`, `interrupts` |
| Touch | `touchRead` on ESP32, S3 and S2, see below |
| Tasks | `xTaskCreate`, `xTaskCreatePinnedToCore`, `vTaskDelay`, `vTaskDelayUntil`, `vTaskDelete`, `vTaskSuspend`, `vTaskResume`, priorities, notifications |
| Between tasks | `xQueueCreate`, `xQueueSend`, `xQueueReceive` ...; `xSemaphoreCreateBinary`, `...Counting`, `...Mutex`, `xSemaphoreTake`, `xSemaphoreGive` ..., also those that end with `FromISR`; `portENTER_CRITICAL` |
| Timers | `timerBegin`, `timerAttachInterrupt`, `timerAlarm` of version 3 and `timerAlarmWrite`, `timerAlarmEnable` of version 2; `Ticker.h`; `esp_timer_...`; `xTimerCreate` ... |
| Memory | `new`, `delete`, `malloc`, `free`, `ESP.getFreeHeap`; `PROGMEM`, `F()`, `pgm_read_byte` ... |
| Serial | `begin`, `print`, `println`, `printf`, `write`, `available`, `read`, `peek`, `readString`, `readStringUntil`, `parseInt`, `parseFloat`, `setTimeout`, `flush` |
| More serial ports | `Serial1`, `Serial2` (ESP32 and S3), `HardwareSerial`, `SoftwareSerial`: the same functions as `Serial` |
| Bits on wires | `shiftOut`, `shiftIn`; `SPI.begin`, `beginTransaction`, `transfer`, `transfer16` |
| Numbers | `map`, `constrain`, `min`, `max`, `abs`, `round`, `random`, `pow`, `sqrt`, `sin` and the other usual ones, `bitRead`, `bitSet` ... |
| Text | `String` with its usual functions; `strlen`, `strcmp`, `strcpy`, `strtok`, `strstr`, `strtol`, `atoi`, `sprintf`, `snprintf` ... |

## Language

Works: variables of all usual types, arrays, `struct` (its values also with names: `{.pin = 4}`), `enum`, `enum class`, `typedef`, `using`, pointers and references,
functions, several functions with one name, `if`, `for`, `while`, `do`, `switch`, `const`, `static`, `#define`, `#ifdef` and `#if`, and

- **functions as values:** pointers to functions, `std::function`, and functions without a name: `[]() { }`, also with `[&]`, `[=]`, `[this]` or named variables,
- **classes:** constructors, a class from another one (`class Lamp : public Device`), `virtual`, `override`, `= 0`, operators such as `+`, `==`, `[]`,
- **templates** of functions and classes, `std::vector`, `std::array`, `std::pair`, `std::sort` and its neighbours.

Does not work yet, and gives a message with the line: event groups of FreeRTOS, a destructor that does something, two classes before one, a class template inside of a class,
`[n = 0]` and `auto` as a parameter of a function without a name, `#` and `##` in a macro, `sscanf`.
The libraries come with the parts they belong to, see [iot.md](iot.md).

## Several files

- `#include "pins.h"` takes the file from the folder of the program, also from folders in it: `#include "src/motor.h"`. If there is a `motor.cpp` beside
  `motor.h`, it belongs to the program too.
- In a folder with the same name as the program, all other `.ino` files belong to it, as in the Arduino software.
- Each of these files is watched, and a message names the file. A click on it opens the right one.
- The project keeps a copy of all of them, so it also runs on a computer without the folder.
- At most 64 files with 512 KB together.

## Tasks and timers

- An ESP32 and an ESP32-S3 have two cores, the others one. `setup()` and `loop()` are a task themselves, with priority 1, on core 1 if there are two.
- The most important task that has something to do gets the core. Those with the same priority take turns every millisecond.
- Every task needs `vTaskDelay()` or something else that waits. One that never waits keeps the less important ones from running, and gets a note after 5 seconds.
- A task must not come to its end: use a loop without an end, or `vTaskDelete(NULL)` as its last line.
- The stack that you name counts. The simulator needs less of it than a real board, so leave some more. `uxTaskGetStackHighWaterMark` does not exist here for this reason.
- `touchRead()`: a pin with nothing at it counts as not touched, one that is connected to something as touched. So a button between the pin and GND is the finger.
  On an ESP32 the number gets smaller (about 70, then 8), on S3 and S2 larger (20000, then 120000). Real numbers depend on the wires: print them first, then choose the limit.

## Libraries

They are built in, so nothing has to be installed here. They are written for NabdCircuit and have the names and functions of the known ones, so
the same program runs on a real board after installing those in the Arduino software.

| `#include` | For | Pins |
|---|---|---|
| `Wire.h` | I²C: `Wire` and, on ESP32, S3 and S2, `Wire1` | `Wire.begin()` takes the usual pins, `Wire.begin(sda, scl)` any others |
| `DHT.h` | DHT11, DHT22 | any |
| `OneWire.h`, `DallasTemperature.h` | DS18B20, also many on one wire | any, with 4.7 kΩ to 3V3 |
| `Adafruit_BME280.h`, `Adafruit_BMP280.h` | temperature, pressure, with the BME280 also humidity | I²C, 0x76 or 0x77 |
| `Adafruit_SHT31.h` | temperature, humidity | I²C, 0x44 or 0x45 |
| `Adafruit_AHTX0.h` | temperature, humidity (AHT20) | I²C, 0x38 |
| `BH1750.h` | light | I²C, 0x23 or 0x5C |
| `Adafruit_MPU6050.h` | acceleration, rotation | I²C, 0x68 or 0x69 |
| `Adafruit_ADXL345_U.h` | acceleration | I²C, 0x53 or 0x1D |
| `Adafruit_BNO055.h`, `utility/imumaths.h` | position in space, in angles or as a quaternion | I²C, 0x28 or 0x29 |
| `Adafruit_HMC5883_U.h` | compass (HMC5883L) | I²C, 0x1E |
| `Adafruit_VL53L0X.h`, `VL53L0X.h` | distance with a laser, up to 1.2 m, or 2 m | I²C, 0x29 or one that the program chooses |
| `HX711.h` | weight, with a load cell | any two |
| `ESP32Encoder.h`, `Encoder.h` | steps of a rotary encoder, counted with interrupts | any two that can be inputs |
| `Adafruit_ADS1X15.h` | four voltages with 16 bits (ADS1115) | I²C, 0x48 to 0x4B |
| `Adafruit_INA219.h` | voltage and current of a load | I²C, 0x40, 0x41, 0x44, 0x45 |
| `INA226.h` | voltage and current of a load, finer | I²C, 0x40 to 0x4F |
| `Adafruit_BME680.h` | temperature, humidity, pressure, gas | I²C, 0x77 or 0x76 |
| `Adafruit_SGP30.h`, `Adafruit_CCS811.h` | vapours (TVOC) and an estimate of CO₂ | I²C, 0x58; 0x5A or 0x5B |
| `SensirionI2cScd4x.h`, `SparkFun_SCD4x_Arduino_Library.h` | CO₂, temperature, humidity (SCD41) | I²C, 0x62 |
| `MHZ19.h` | CO₂ (MH-Z19B) | serial port, 9600 baud |
| `PMS.h`, `Adafruit_PM25AQI.h` | dust (PMS5003) | serial port, 9600 baud |
| `Adafruit_VEML7700.h`, `Adafruit_TSL2561_U.h` | light | I²C, 0x10; 0x39, 0x29 or 0x49 |
| `Adafruit_TCS34725.h` | colour | I²C, 0x29 |
| `Adafruit_APDS9960.h` | nearness and movements of a hand | I²C, 0x39 |
| `max6675.h` | thermocouple, up to 1000 °C | any three |
| `Adafruit_MCP3008.h` | eight voltages with 10 bits | SPI, or any four |
| `Adafruit_MCP4725.h` | gives a voltage | I²C, 0x60 to 0x67 |
| `PCF8574.h`, `Adafruit_PCF8574.h` | eight more pins | I²C, 0x20 to 0x27 |
| `Adafruit_MCP23X17.h` | sixteen more pins (MCP23017) | I²C, 0x20 to 0x27 |
| `TCA9548.h` | eight buses out of one | I²C, 0x70 to 0x77 |
| `Adafruit_MPR121.h` | twelve touch keys | I²C, 0x5A to 0x5D |
| `HardwareSerial.h`, `SoftwareSerial.h` | serial ports | any |
| `Preferences.h`, `EEPROM.h` | values that stay in the board after a reset | |
| `RTClib.h` | clocks DS1307 and DS3231 | I²C, 0x68 |
| `SD.h`, `FS.h` | files on an SD card | SPI, CS at any pin |
| `SPIMemory.h` | flash memory W25Q80 | SPI, CS at any pin |
| `Keypad.h` | key pad 4×4 | any eight |
| `WiFi.h`, `WiFiClient.h`, `WiFiClientSecure.h`, `ESPmDNS.h` | joining a router, an access point of its own, connections, names | |
| `HTTPClient.h` | asks a web server | |
| `WebServer.h` | pages that the board gives | |
| `PubSubClient.h` | MQTT | |
| `ArduinoJson.h` | reads and writes JSON, versions 6 and 7 | |
| `time.h` | the time from the network, with `configTime()` | |
| `esp_now.h` | messages from board to board without a router | |
| `Ticker.h` | calls a function again and again | |
| `PID_v1.h` | a controller, for example for a heater | |
| `SPI.h` | SPI | `SPI.begin()` takes the usual pins, `SPI.begin(sck, miso, mosi, ss)` any others |
| `Adafruit_SSD1306.h`, `Adafruit_GFX.h` | OLED display with 128 × 64 dots | I²C, 0x3C or 0x3D |
| `Adafruit_SH110X.h` | the same with an SH1106 | I²C, 0x3C or 0x3D |
| `Adafruit_ST7735.h`, `Adafruit_ST7789.h`, `Adafruit_ILI9341.h` | colour displays | SPI, with CS, DC and RST at any pins |
| `LiquidCrystal_I2C.h` | LCD with 16 × 2 or 20 × 4 letters | I²C, 0x27 or 0x3F |
| `LiquidCrystal.h` | the same with sixteen wires | any six or ten |
| `TM1637Display.h` | four digits | any two |
| `LedControl.h`, `MD_MAX72xx.h`, `MD_Parola.h` | digits and LED matrices with a MAX7219 | any three, or SPI |
| `ESP32Servo.h` | servos SG90, MG996R and FS90R, brushless motor | any that can be an output |
| `Adafruit_PWMServoDriver.h` | sixteen servos or lamps (PCA9685) | I²C, 0x40 to 0x4F |
| `Stepper.h` | stepper motors at two or four pins, `step()` waits | any that can be outputs |
| `AccelStepper.h` | stepper motors that start and stop softly, also with STEP and DIR | any that can be outputs |
| `Adafruit_NeoPixel.h`, `FastLED.h` | strips and rings of WS2812B, and the RGB LED of a board | any that can be an output; `RGB_BUILTIN` |

The HC-SR04 needs no library: `pulseIn()` measures its echo. The ACS712 and the GP2Y0A21 need only `analogRead()`, and an interrupt counts the pulses of the flow sensor, the anemometer and the rain gauge. Every sensor can also be used without a library, with `Wire` and the registers of its data sheet.

Displays:

- OLED: draw first, then call `display()`. Works: text in all sizes, lines, rectangles, circles, triangles, round corners, `drawBitmap`,
  `setRotation`, `getTextBounds`, `dim`, `invertDisplay` and scrolling. The degree sign is `(char)247`. Fonts from other files do not work yet.
- `begin()` of the OLED is also true without a display, as in the original. The Board panel tells when nobody has the address.
- A program for 128 × 32 dots leaves every second row of this display dark, as a real one does.
- LCD: it needs 5 V (VIN or 5V). With 3.3 V, or with the contrast turned down, nothing can be seen. Dark boxes in the first line
  mean that the program has not started it: `lcd.init()` is missing.
- Text stays on an LCD until something else is written there, so put spaces behind a number that can get shorter. The degree sign is `(char)223`.
  `println()` writes two strange signs, because an LCD knows no new line. Use `setCursor(column, row)`.
- LCD with sixteen wires: RW goes to GND, and V0 to a potentiometer between 5 V and GND. About 0.5 V there is right. A and K are its light.
- Colour displays: LED is their light and needs 3.3 V. If DC has the wrong wire or number, the Board panel says so.
- `createChar()` makes up to eight letters of your own. Japanese letters of the chip are shown as an empty box.

- Begin with the address `0x76` for a BME280: `begin()` without one asks at 0x77, as the original does.
- If a sensor does not answer, the Board panel says why: wrong address, swapped wires, no supply, a wire that is held LOW.
- A module with HC-SR04 answers with 5 V. Two resistors make 3.3 V out of it, see the example "Parking aid".

Serial ports (UART):

- The TX of one side goes to the RX of the other, and the grounds are joined. Swapped wires give a message.
- Name the pins: `Serial2.begin(9600, SERIAL_8N1, 16, 17)` has RX at GPIO 16 and TX at GPIO 17. The usual pins changed with version 3 of the
  Arduino software for the ESP32, so many tutorials name others than the ones that `Serial2.begin(9600)` takes now.
- Both sides need the same baud. With another one strange signs arrive, as on a real board, and the Board panel tells why.
- MH-Z19B and PMS5003 need 5 V, but their serial ports speak with 3.3 V.

SPI and more pins:

- SCK, MISO and MOSI are shared by all chips, and each has a CS of its own, which is LOW while it is meant.
- An MCP3008 gets 3.3 V at VDD and VREF. With 5 V its answers would be too high for the board.
- A MAX6675 needs 0.22 s for each measurement. Asked more often, it gives the old value.
- A PCF8574 holds a pin HIGH only weakly. An LED belongs between 3.3 V and the pin, and shines when the program writes LOW.
- An open RST of a MCP23017 or TCA9548A counts as HIGH here, as on a module with its resistor.
- Two sensors with the same address work behind a TCA9548A: choose one of its ways, then talk to the sensor.
- `eCO₂` of SGP30 and CCS811 is calculated from vapours. Only SCD41 and MH-Z19B measure CO₂.

What stays after a reset:

- `Preferences`: names have at most 15 letters, as on a real board. A longer one is refused with a message.
- `EEPROM`: a new one is full of 0xFF. Nothing is kept before `commit()`.
- SD card: it holds 1 MB. Names begin with `/`. `FILE_WRITE` begins the file anew, `FILE_APPEND` adds to it.
- W25Q80: a place can be written again only after `eraseSector()`.
- `RTC_DATA_ATTR` can be written, but does nothing yet: such a value begins anew after a reset.
- All but such values are saved in the project. The tab "Stored data" of the Board panel shows them and can erase them.
- Clocks go on without a supply, like with their battery, until the simulation is reset. Then they begin again at the date in their values.
- Key pad: the mouse holds one key at a time.

Two chips on the same wires of SPI: make both CS pins an output and HIGH before the first `begin()`. Otherwise the other chip listens too, and the
Board panel says that two chips are selected. See the example "Recorder with a flash memory".

The module TM1637 holds both of its wires at its supply. Give it 3.3 V, because 5 V there are too much for the pins of an ESP32.

LED strips and rings (WS2812B):

- They need 5 V and GND, and DIN at a pin of the board, directly or with the usual resistor of 330 Ω. DOUT goes to DIN of the next one; the program then counts all of them as one long strip.
- Nothing can be seen before `show()`. The LEDs keep their colours while the board starts again, and lose them with their supply.
- The order of the colours is `GRB`. In FastLED `NEOPIXEL` knows that; `addLeds<WS2812B, 4>` without `GRB` takes red for green, as on a real one.
- Each LED takes up to 60 mA. All 24 of a strip and a ring in white need 1.4 A, which is too much for USB: use `setBrightness()`, `FastLED.setMaxPowerInVoltsAndMilliamps(5, 500)`, or a supply of their own with a common GND. The simulator shows the current but does not warn.
- FastLED knows here: `CRGB`, `CHSV`, `fill_rainbow`, `fill_solid`, `fadeToBlackBy`, `beatsin8`, palettes with 16 colours, `EVERY_N_MILLISECONDS` and their neighbours. Missing: noise, `CRGBSet`, palettes made with `DEFINE_GRADIENT_PALETTE`,
  the names `.red`, `.green`, `.blue` (use `.r`, `.g`, `.b`), and LEDs with a clock wire such as APA102. It does not dither.
- 3.3 V at DIN with a supply of 5 V works here and nearly always on a desk. The data sheet asks for 3.5 V, so a long wire can need a level shifter.

Distance, position, weight and weather:

- VL53L0X: `RangeStatus` 4, or 8190 mm, means that nothing is near enough. `startContinuous(100)` measures every 100 ms. Two of them have the same address at first: hold XSHUT of one LOW,
  give the other a new address with `setAddress()`, then let the first one go.
- GP2Y0A21: distance in cm = 27.86 · volts^(−1.15), from 10 to 80 cm. Nearer than 6 cm it looks as if it was farther away again.
- BNO055: `getVector(Adafruit_BNO055::VECTOR_EULER)` gives turn, roll and pitch in degrees. `imu::Vector<3>` works. It needs 0.4 s after its supply comes.
- HMC5883L: **many modules that are sold under this name have a QMC5883L inside,** with another address and another library.
- Load cell: E+, E−, A+ and A− go to the pins with the same names of the HX711. `tare()` while it is empty, then `set_scale()`. Here one
  gram is 429.5 with the usual load cell for 5 kg; on a real one you find the number with a weight that you know. The HX711 measures ten times in a second.
- Rotary encoder: 20 steps are a turn. SW needs `INPUT_PULLUP`. `attachHalfQuad()` counts 2 for each step, `attachFullQuad()` and `Encoder.h` 4. If it counts
  the wrong way, swap the two pins.
- Flow sensor YF-S201: 7.5 pulses in a second for each litre in a minute. It needs 5 V and its pulses have 5 V, so it also needs the two resistors of the HC-SR04.
- Anemometer: one closing in a second is 2.4 km/h. Rain gauge: each closing is 0.2794 mm. Both are contacts: one wire to the pin with `INPUT_PULLUP`, the other to GND.

**Messages on the wires:** the second tab of the Board panel lists what goes over I²C, SPI and serial ports: the time, the address, the bytes sent (→)
and received (←), and ✗ if nobody answered. The bits of 1-Wire and of the DHT are not listed there; the curves show them.

Motors:

- A pin of the board gives 40 mA at most, so a motor always needs a driver. The motor gets its own supply, and all grounds are joined.
- `Servo.h` is for other boards. On an ESP32 the library is called `ESP32Servo.h`; the functions are the same.
- A servo gets 5 V. `write(90)` is a pulse of 1472 µs, fifty times in a second. The servo needs time for the way: an SG90 about 0.36 s for half a turn.
- FS90R: 1500 µs, or `write(90)`, is standstill; `write(0)` and `write(180)` are full speed in both directions.
- Brushless motor: `attach(pin, 1000, 2000)`, then `writeMicroseconds(1000)` for two seconds, or it does not start. That is a protection of its controller. 2000 µs are
  full speed. When the pulses stop, it stops too and wants to be started again.
- PCA9685: `setPWMFreq(50)` for servos, then `writeMicroseconds(number, 1500)`. Its outputs have the voltage of VCC. The servos get their 5 V from a supply
  of their own; the module here does not have the two extra pins V+ for it. OE is LOW if it is open.
- 28BYJ-48 with a ULN2003: a whole turn has 2048 steps. Name the pins in the order IN1, **IN3, IN2,** IN4, or the motor only
  shakes. More than about 17 turns in a minute are too fast for it.
- A4988 and DRV8825: join RESET and SLEEP, or the A4988 does nothing. MS1 to MS3 choose the microsteps, up to 16 (A4988) or 32 (DRV8825).
  Set the current limit to not more than the motor stands (double-click the driver).
- L298N: ENA and ENB have a jumper on the module, so an open pin means "on". `analogWrite()` there sets the speed. It keeps about
  2 V for itself; a TB6612 or DRV8833 keeps nearly nothing.
- A TB6612 needs STBY at 3.3 V, a DRV8833 needs EEP at 3.3 V or open.
- Point at a driver or motor that does nothing: it says why.

Network:

- Everything stays inside NabdCircuit: nothing reaches the real network or the internet, and no address of it can be reached.
- Place a Wi-Fi router and double-click it for its name and password, at first `lab` and `secret123`. The project holds the password as plain text, so do not use a real one. Its slider is the strength of the signal at all boards.
- An MQTT broker and a web server are reached by their names: `mqtt.setServer("broker", 1883)`, `http.begin("http://server/data")`. A click switches them off, to see
  what the program does then. A board can also be asked: give it a name with `MDNS.begin("lamp")`, then it is `lamp.local`.
- `WiFi.status()` says why it did not work: 1 the name is unknown, 4 the password is wrong. The Board panel says it in words.
- `WebServer`: `handleClient()` belongs into `loop()`, and a long `delay()` makes the page slow. Open the page in the tab "Browser" of the Network panel (N). It shows text, links and forms,
  but no CSS and no JavaScript, so a page that loads its values with `fetch()` stays as it came.
- `PubSubClient`: `loop()` belongs into `loop()`. A message with its topic may have 256 bytes, or more after `setBufferSize()`. It sends with QoS 0 only, as the original does.
- The dashboard needs an MQTT broker. Each of its parts has a topic: value, gauge and curve show what was sent there, switch and slider send. What they send is retained, so a board that starts later gets it too.
- `time()` begins at 1 January 1970 until `configTime()` has asked. The simulation always begins on 1 January 2027 at 12:00 UTC, so results can be repeated.
  The router can be without internet; then the time does not come.
- ESP-NOW: both boards need `WiFi.mode(WIFI_STA)`. The address of a board is printed by `WiFi.macAddress()`; `FF:FF:FF:FF:FF:FF` reaches all.
- The tab "Messages in the network" of the Network panel lists everything that was sent and what went wrong.
- Not there: `ESPAsyncWebServer`, `WiFiUDP`, `NTPClient`, WebSockets, updates over the network. `WiFiClientSecure` works, but nothing is encrypted and no certificate is checked.
- `server.authenticate()` lets everybody in, because the browser here cannot log in. The Board panel says so. A real board asks for the password.

## What is different from a real board

- Sleep: `esp_sleep_enable_timer_wakeup`, `esp_sleep_enable_ext0_wakeup`, `esp_deep_sleep_start`, `esp_deep_sleep`,
  `esp_light_sleep_start` and `esp_sleep_get_wakeup_cause` work. After a deep sleep the program starts again, and only
  `RTC_DATA_ATTR` variables keep their values. Not there: wake by touch or by several pins, and `gpio_hold_en`.
- Power: a board takes 45 mA awake, about 145 mA with the radio on, 0.8 mA in light and 10 µA in deep sleep, at 3.3 V, plus what
  its pins give. These are values of the chip and its module; a development board takes some mA more. Untick "USB cable"
  in the Board panel to feed it at 5V/VIN or 3V3. It stops below 2.6 V and starts again at 2.9 V.
- Radio: LoRa modules stand along a line. The slider "Distance" says where, and what gets lost comes from a fixed series,
  so the same circuit gives the same result. Real walls, antennas and other users of the band are not there.
- CAN is moved frame by frame, not bit by bit: no arbitration or error counters. All nodes of one bus join CANH to CANH and CANL to CANL.
  `twai_*` (include `driver/twai.h`) needs an SN65HVD230, and takes `Serial1` while it runs. Its filters accept everything.
- Ethernet: the cable goes to the router of the circuit. Of the W5500 only its presence and the link are there;
  `EthernetClient` and `EthernetServer` are those of the Wi-Fi library.
- The GPS receiver starts its clock on 1 January 2027, and needs four satellites (its slider) for a position.
- The speed of calculations is an estimate. `delay()`, `millis()`, PWM and pulses are exact.
- A mistake such as an array index that is too large stops the program with a message. A real board would restart or go on with wrong values.
- I²C is not shown as single bits: a message of `Wire` arrives as a whole after the time that it needs. An I²C that a program makes by
  itself with `digitalWrite()` does not work, and both wires must go directly from the board to the sensor, or over a TCA9548A.
  The same is true for `SPI.transfer()`, but its CS is a real level, and SPI made with `digitalWrite()` or `shiftOut()` works too.
  Serial ports, 1-Wire, DHT and the echo of the HC-SR04 are real pulses on the wire.
- `Serial`, the port of the USB cable, is not on the pins TX and RX.
- Gas sensors need no days or minutes to warm up. Only the SGP30 says 400 ppm in its first 15 seconds, as its data sheet tells.
- The PMS5003 has one slider for PM2.5. PM1 and PM10 follow it.
- The module of the LCD keeps both wires of I²C near 3.3 V. **Many real ones pull them up to their 5 V, which is too much for an ESP32:**
  use a level shifter there, or remove the resistors of the module.
- An OLED starts empty. The original library shows a logo when `display()` comes before `clearDisplay()`.
- Sensors have no noise and feel a change at once.
- Motors are teaching models. A servo turns with a constant speed and always has enough strength. A stepper motor follows the field of its coils and loses
  steps if it is too fast or its load too large; its coils have a resistance but no inductance, so
  the current of an A4988 or DRV8825 is right at once and its chopping is not shown.
- The BNO055 finds its calibration by itself in three seconds. A real one has to be moved for that.
- The field of the earth is 30 µT level and 40 µT down, wherever you are, and no iron is near the compass.
- `ESP32Encoder.h` counts with interrupts. The real one uses counters of the chip, and needs no time of the program.
- A brushless motor always has its propeller. Its current grows with the third power of the speed.
- `analogRead()` has no noise and is linear up to 3.3 V.
