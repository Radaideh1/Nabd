# Programs for the boards

Write the program in Visual Studio Code or any other editor, choose the file at the board (double-click it), and it runs.
Each time the file is saved, the board starts with the new version. No compiler and no Arduino software is needed.

## Board

**ESP32 DevKit, 30 pins.** The numbers at the pins are those for the program. `LED_BUILTIN` is pin 2.

- Pins 34, 35, 36 and 39 are only inputs and have no resistors inside.
- The pins stand 3.3 V and 40 mA. 5 V gives a warning, like a short circuit.
- 3V3 gives up to 500 mA. VIN has the 5 V of USB. EN at ground holds the program; let go, it starts again.
- The board is supplied over USB. Its GND is the ground of the circuit.

## Functions

| Group | What works |
|---|---|
| Pins | `pinMode` (also `INPUT_PULLUP`, `INPUT_PULLDOWN`), `digitalWrite`, `digitalRead` |
| Analog | `analogRead`, `analogReadMilliVolts`, `analogReadResolution`, `analogWrite` with its resolution and frequency, `dacWrite` |
| PWM of the ESP32 | `ledcAttach`, `ledcSetup`, `ledcAttachPin`, `ledcWrite`, `ledcWriteTone`, `ledcDetach`; `tone`, `noTone` |
| Time | `delay`, `delayMicroseconds`, `millis`, `micros`, `pulseIn` |
| Interrupts | `attachInterrupt`, `detachInterrupt`, `noInterrupts`, `interrupts` |
| Serial | `begin`, `print`, `println`, `printf`, `write`, `available`, `read`, `peek`, `readString`, `readStringUntil`, `parseInt`, `parseFloat`, `setTimeout`, `flush` |
| Numbers | `map`, `constrain`, `min`, `max`, `abs`, `round`, `random`, `pow`, `sqrt`, `sin` and the other usual ones, `bitRead`, `bitSet` ... |
| Text | `String` with its usual functions; `strlen`, `strcmp`, `strcpy`, `atoi`, `sprintf`, `snprintf` ... |

## Language

Works: variables of all usual types, arrays, `struct`, `enum`, pointers, references as parameters, functions, `if`, `for`, `while`, `do`,
`switch`, `const`, `static`, `#define`, `#ifdef` and `#if`.

Does not work yet: classes with functions of their own, templates, functions without a name (`[]`), and libraries such as `WiFi.h` or `Servo.h`.
The board then shows a message with the line. The libraries come with the parts they belong to, see [iot.md](iot.md).

## What is different from a real board

- The speed of calculations is an estimate. `delay()`, `millis()`, PWM and pulses are exact.
- A mistake such as an array index that is too large stops the program with a message. A real board would restart or go on with wrong values.
- `analogRead()` has no noise and is linear up to 3.3 V.
