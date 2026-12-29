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
| Interrupts | `attachInterrupt`, `detachInterrupt`, `noInterrupts`, `interrupts` |
| Serial | `begin`, `print`, `println`, `printf`, `write`, `available`, `read`, `peek`, `readString`, `readStringUntil`, `parseInt`, `parseFloat`, `setTimeout`, `flush` |
| More serial ports | `Serial1`, `Serial2` (ESP32 and S3), `HardwareSerial`, `SoftwareSerial`: the same functions as `Serial` |
| Bits on wires | `shiftOut`, `shiftIn`; `SPI.begin`, `beginTransaction`, `transfer`, `transfer16` |
| Numbers | `map`, `constrain`, `min`, `max`, `abs`, `round`, `random`, `pow`, `sqrt`, `sin` and the other usual ones, `bitRead`, `bitSet` ... |
| Text | `String` with its usual functions; `strlen`, `strcmp`, `strcpy`, `atoi`, `sprintf`, `snprintf` ... |

## Language

Works: variables of all usual types, arrays, `struct`, `class` with constructors, `public` and `private`, `enum`, `typedef`, `using`, pointers,
references as parameters, functions, several functions with one name, `if`, `for`, `while`, `do`, `switch`, `const`, `static`, `#define`, `#ifdef` and `#if`.

A class can start with `: public Print` (after `#include <Print.h>`): with its own `write()` it has `print`, `println` and `printf`.

Does not work yet: classes that inherit from any other, templates, functions without a name (`[]`), and libraries such as `WiFi.h`.
The board then shows a message with the line. The libraries come with the parts they belong to, see [iot.md](iot.md).

## Libraries

They are built in, so nothing has to be installed here. They are written for CircuitLab and have the names and functions of the known ones, so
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
| `SPI.h` | SPI | `SPI.begin()` takes the usual pins, `SPI.begin(sck, miso, mosi, ss)` any others |
| `Adafruit_SSD1306.h`, `Adafruit_GFX.h` | OLED display with 128 × 64 dots | I²C, 0x3C or 0x3D |
| `LiquidCrystal_I2C.h` | LCD with 16 × 2 or 20 × 4 letters | I²C, 0x27 or 0x3F |
| `ESP32Servo.h` | servos SG90 and MG996R | any that can be an output |
| `Stepper.h` | stepper motors at two or four pins, `step()` waits | any that can be outputs |
| `AccelStepper.h` | stepper motors that start and stop softly, also with STEP and DIR | any that can be outputs |
| `Adafruit_NeoPixel.h` | the RGB LED of a board | `RGB_BUILTIN` |

The HC-SR04 needs no library: `pulseIn()` measures its echo. The ACS712 needs only `analogRead()`. Every sensor can also be used without a library, with `Wire` and the registers of its data sheet.

Displays:

- OLED: draw first, then call `display()`. Works: text in all sizes, lines, rectangles, circles, triangles, round corners, `drawBitmap`,
  `setRotation`, `getTextBounds`, `dim`, `invertDisplay` and scrolling. The degree sign is `(char)247`. Fonts from other files do not work yet.
- `begin()` of the OLED is also true without a display, as in the original. The Board panel tells when nobody has the address.
- A program for 128 × 32 dots leaves every second row of this display dark, as a real one does.
- LCD: it needs 5 V (VIN or 5V). With 3.3 V, or with the contrast turned down, nothing can be seen. Dark boxes in the first line
  mean that the program has not started it: `lcd.init()` is missing.
- Text stays on an LCD until something else is written there, so put spaces behind a number that can get shorter. The degree sign is `(char)223`.
  `println()` writes two strange signs, because an LCD knows no new line. Use `setCursor(column, row)`.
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

**Messages on the wires:** the second tab of the Board panel lists what goes over I²C, SPI and serial ports: the time, the address, the bytes sent (→)
and received (←), and ✗ if nobody answered. The bits of 1-Wire and of the DHT are not listed there; the curves show them.

Motors:

- A pin of the board gives 40 mA at most, so a motor always needs a driver. The motor gets its own supply, and all grounds are joined.
- `Servo.h` is for other boards. On an ESP32 the library is called `ESP32Servo.h`; the functions are the same.
- A servo gets 5 V. `write(90)` is a pulse of 1472 µs, fifty times in a second. The servo needs time for the way: an SG90 about 0.36 s for half a turn.
- 28BYJ-48 with a ULN2003: a whole turn has 2048 steps. Name the pins in the order IN1, **IN3, IN2,** IN4, or the motor only
  shakes. More than about 17 turns in a minute are too fast for it.
- A4988 and DRV8825: join RESET and SLEEP, or the A4988 does nothing. MS1 to MS3 choose the microsteps, up to 16 (A4988) or 32 (DRV8825).
  Set the current limit to not more than the motor stands (double-click the driver).
- L298N: ENA and ENB have a jumper on the module, so an open pin means "on". `analogWrite()` there sets the speed. It keeps about
  2 V for itself; a TB6612 or DRV8833 keeps nearly nothing.
- A TB6612 needs STBY at 3.3 V, a DRV8833 needs EEP at 3.3 V or open.
- Point at a driver or motor that does nothing: it says why.

## What is different from a real board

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
- `analogRead()` has no noise and is linear up to 3.3 V.
