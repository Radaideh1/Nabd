// SPDX-License-Identifier: GPL-3.0-or-later
// Sixteen more pins from an MCP23017, over I2C: 0 to 7 are GPA0 to GPA7, 8 to 15
// are GPB0 to GPB7.
#include <__chip.h>

#define MCP23XXX_ADDR 0x20

class Adafruit_MCP23X17 {
public:
  Adafruit_MCP23X17() { }
  bool begin_I2C(uint8_t address = MCP23XXX_ADDR, TwoWire *wire = &Wire) { return chip_.begin(address, wire); }

  void pinMode(uint8_t pin, uint8_t mode) {
    change(0x00, pin, mode != OUTPUT);
    change(0x0C, pin, mode == INPUT_PULLUP);
  }
  uint8_t digitalRead(uint8_t pin) { return chip_.read(0x12 + (pin >> 3)) >> (pin & 7) & 1; }
  void digitalWrite(uint8_t pin, uint8_t value) {
    uint8_t all = chip_.read(0x14 + (pin >> 3)), bit = 1 << (pin & 7);
    chip_.write(0x12 + (pin >> 3), value ? all | bit : all & ~bit);
  }
  uint8_t readGPIO(uint8_t port = 0) { return chip_.read(0x12 + port); }
  void writeGPIO(uint8_t value, uint8_t port = 0) { chip_.write(0x12 + port, value); }
  uint8_t readGPIOA() { return readGPIO(0); }
  uint8_t readGPIOB() { return readGPIO(1); }
  void writeGPIOA(uint8_t value) { writeGPIO(value, 0); }
  void writeGPIOB(uint8_t value) { writeGPIO(value, 1); }
  uint16_t readGPIOAB() { return chip_.read16low(0x12); }
  void writeGPIOAB(uint16_t value) { chip_.write16low(0x12, value); }

  void setupInterrupts(bool mirroring, bool openDrain, uint8_t polarity) { chip_.write(0x0A, (mirroring ? 0x40 : 0) | (openDrain ? 4 : 0) | (polarity == HIGH ? 2 : 0)); }
  void setupInterruptPin(uint8_t pin, uint8_t mode = CHANGE) {
    change(0x08, pin, mode != CHANGE);
    change(0x06, pin, mode == LOW);
    change(0x04, pin, true);
  }
  void disableInterruptPin(uint8_t pin) { change(0x04, pin, false); }
  void clearInterrupts() { getCapturedInterrupt(); }
  uint8_t getLastInterruptPin() { // 255 if there is none
    for (int port = 0; port < 2; port++) {
      uint8_t flags = chip_.read(0x0E + port);
      for (int bit = 0; bit < 8; bit++)
        if (flags >> bit & 1) return 8 * port + bit;
    }
    return 255;
  }
  uint16_t getCapturedInterrupt() { return chip_.read16low(0x10); }

private:
  void change(uint8_t place, uint8_t pin, bool value) {
    place += pin >> 3;
    uint8_t all = chip_.read(place), bit = 1 << (pin & 7);
    chip_.write(place, value ? all | bit : all & ~bit);
  }
  __Chip chip_;
};
