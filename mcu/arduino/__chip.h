// SPDX-License-Identifier: GPL-3.0-or-later
// A chip on I2C whose values have numbers. The other libraries are made with it.
#include <Wire.h>

class __Chip {
public:
  __Chip() { }
  bool begin(uint8_t address, TwoWire *wire) {
    address_ = address;
    wire_ = wire;
    wire_->begin();
    return isThere();
  }
  bool isThere() {
    wire_->beginTransmission(address_);
    return done();
  }
  bool good() { return good_; }
  uint8_t address() { return address_; }

  bool write(uint8_t place) {
    wire_->beginTransmission(address_);
    wire_->write(place);
    return done();
  }
  bool write(uint8_t place, uint8_t value) {
    wire_->beginTransmission(address_);
    wire_->write(place);
    wire_->write(value);
    return done();
  }
  bool write16(uint8_t place, uint16_t value) { // the high byte first
    wire_->beginTransmission(address_);
    wire_->write(place);
    wire_->write(value >> 8);
    wire_->write(value & 0xFF);
    return done();
  }
  bool write16low(uint8_t place, uint16_t value) { return write16(place, value << 8 | value >> 8); }
  bool read(uint8_t place, uint8_t *to, int count) {
    if (!write(place)) return false;
    good_ = wire_->requestFrom(address_, count) == count;
    for (int i = 0; i < count; i++) to[i] = good_ ? wire_->read() : 0;
    return good_;
  }
  uint8_t read(uint8_t place) {
    uint8_t value[1];
    read(place, value, 1);
    return value[0];
  }
  uint16_t read16(uint8_t place) {
    uint8_t value[2];
    read(place, value, 2);
    return value[0] << 8 | value[1];
  }
  uint16_t read16low(uint8_t place) {
    uint16_t value = read16(place);
    return value << 8 | value >> 8;
  }

private:
  bool done() { return good_ = wire_->endTransmission() == 0; }
  TwoWire *wire_ = &Wire;
  uint8_t address_ = 0;
  bool good_ = false;
};
