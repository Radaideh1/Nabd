// SPDX-License-Identifier: GPL-3.0-or-later
// The way of Sensirion: a command, then words with a checksum behind each of them.
#include <Wire.h>

class __Commands {
public:
  __Commands() { }
  void begin(uint8_t address, TwoWire *wire) {
    address_ = address;
    wire_ = wire;
    wire_->begin();
  }
  bool send(uint16_t command) {
    wire_->beginTransmission(address_);
    wire_->write(command >> 8);
    wire_->write(command & 0xFF);
    return wire_->endTransmission() == 0;
  }
  bool send(uint16_t command, uint16_t a) {
    start(command);
    append(a);
    return wire_->endTransmission() == 0;
  }
  bool send(uint16_t command, uint16_t a, uint16_t b) {
    start(command);
    append(a);
    append(b);
    return wire_->endTransmission() == 0;
  }
  bool receive(uint16_t *to, int count) {
    if (wire_->requestFrom(address_, 3 * count) != 3 * count) return false;
    for (int i = 0; i < count; i++) {
      uint8_t high = wire_->read(), low = wire_->read();
      if (wire_->read() != check(high, low)) return false;
      to[i] = high << 8 | low;
    }
    return true;
  }
  bool ask(uint16_t command, int milliseconds, uint16_t *to, int count) {
    if (!send(command)) return false;
    delay(milliseconds);
    return receive(to, count);
  }

private:
  void start(uint16_t command) {
    wire_->beginTransmission(address_);
    wire_->write(command >> 8);
    wire_->write(command & 0xFF);
  }
  void append(uint16_t value) {
    wire_->write(value >> 8);
    wire_->write(value & 0xFF);
    wire_->write(check(value >> 8, value & 0xFF));
  }
  uint8_t check(uint8_t high, uint8_t low) {
    uint8_t crc = 0xFF;
    for (int k = 0; k < 2; k++) {
      crc ^= k == 0 ? high : low;
      for (int i = 0; i < 8; i++) crc = crc & 0x80 ? crc << 1 ^ 0x31 : crc << 1;
    }
    return crc;
  }
  TwoWire *wire_ = &Wire;
  uint8_t address_ = 0;
};
