// SPDX-License-Identifier: GPL-3.0-or-later
// Eight more pins from a PCF8574, over I2C, with the usual names of functions.
#include <Wire.h>

#define PCF8574_I2CADDR_DEFAULT 0x20

class Adafruit_PCF8574 {
public:
  Adafruit_PCF8574() { }
  bool begin(uint8_t address = PCF8574_I2CADDR_DEFAULT, TwoWire *wire = &Wire) {
    address_ = address;
    wire_ = wire;
    wire_->begin();
    return digitalWriteByte(0xFF);
  }
  bool digitalWriteByte(uint8_t value) {
    out_ = value;
    wire_->beginTransmission(address_);
    wire_->write(value);
    return wire_->endTransmission() == 0;
  }
  uint8_t digitalReadByte() { return wire_->requestFrom(address_, 1) == 1 ? wire_->read() : 0; }
  bool digitalWrite(uint8_t pin, bool value) { return digitalWriteByte(value ? out_ | 1 << pin : out_ & ~(1 << pin)); }
  bool digitalRead(uint8_t pin) { return digitalReadByte() >> pin & 1; }
  bool pinMode(uint8_t pin, uint8_t mode) { return digitalWrite(pin, mode == INPUT || mode == INPUT_PULLUP); }

private:
  TwoWire *wire_ = &Wire;
  uint8_t address_ = 0x20, out_ = 0xFF;
};
