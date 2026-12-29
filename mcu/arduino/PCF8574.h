// SPDX-License-Identifier: GPL-3.0-or-later
// Eight more pins from a PCF8574, over I2C. A pin that reads must be HIGH.
#include <Wire.h>

#define PCF8574_OK 0x00
#define PCF8574_PIN_ERROR 0x81
#define PCF8574_I2C_ERROR 0x82
#define PCF8574_INITIAL_VALUE 0xFF

class PCF8574 {
public:
  PCF8574(uint8_t address = 0x20, TwoWire *wire = &Wire) : address_(address) { wire_ = wire; }
  bool begin(uint8_t value = PCF8574_INITIAL_VALUE) {
    wire_->begin();
    if (!isConnected()) return false;
    write8(value);
    return true;
  }
  bool isConnected() {
    wire_->beginTransmission(address_);
    return wire_->endTransmission() == 0;
  }
  bool setAddress(uint8_t address) {
    address_ = address;
    return isConnected();
  }
  uint8_t getAddress() { return address_; }

  uint8_t read8() {
    if (wire_->requestFrom(address_, 1) != 1) error_ = PCF8574_I2C_ERROR;
    else in_ = wire_->read();
    return in_;
  }
  uint8_t read(uint8_t pin) {
    if (pin > 7) error_ = PCF8574_PIN_ERROR;
    return pin > 7 ? 0 : read8() >> pin & 1;
  }
  uint8_t value() { return in_; }
  uint8_t valueOut() { return out_; }
  void write8(uint8_t value) {
    out_ = value;
    wire_->beginTransmission(address_);
    wire_->write(value);
    if (wire_->endTransmission() != 0) error_ = PCF8574_I2C_ERROR;
  }
  void write(uint8_t pin, uint8_t value) {
    if (pin > 7) error_ = PCF8574_PIN_ERROR;
    else write8(value ? out_ | 1 << pin : out_ & ~(1 << pin));
  }
  void toggle(uint8_t pin) { write(pin, !(out_ >> pin & 1)); }
  void toggleMask(uint8_t mask = 0xFF) { write8(out_ ^ mask); }
  void setButtonMask(uint8_t mask) { buttons_ = mask; }
  uint8_t readButton8() { return readButton8(buttons_); }
  uint8_t readButton8(uint8_t mask) {
    uint8_t before = out_;
    write8(mask | out_);
    read8();
    write8(before);
    return in_;
  }
  uint8_t readButton(uint8_t pin) { return pin > 7 ? 0 : readButton8(1 << pin) >> pin & 1; }
  int lastError() {
    int result = error_;
    error_ = PCF8574_OK;
    return result;
  }

private:
  TwoWire *wire_;
  uint8_t address_;
  uint8_t in_ = 0, out_ = 0xFF, buttons_ = 0xFF;
  int error_ = 0;
};
