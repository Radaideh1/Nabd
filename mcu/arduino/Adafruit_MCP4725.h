// SPDX-License-Identifier: GPL-3.0-or-later
// An output with 4096 steps between 0 V and the supply, from an MCP4725 over I2C.
#include <Wire.h>

#define MCP4725_I2CADDR_DEFAULT 0x62

class Adafruit_MCP4725 {
public:
  Adafruit_MCP4725() { }
  bool begin(uint8_t address = MCP4725_I2CADDR_DEFAULT, TwoWire *wire = &Wire) {
    address_ = address;
    wire_ = wire;
    wire_->begin();
    wire_->beginTransmission(address_);
    return wire_->endTransmission() == 0;
  }
  bool setVoltage(uint16_t output, bool writeEEPROM, uint32_t frequency = 400000) {
    wire_->beginTransmission(address_);
    wire_->write(writeEEPROM ? 0x60 : 0x40);
    wire_->write(output / 16);
    wire_->write(output % 16 << 4);
    return wire_->endTransmission() == 0;
  }

private:
  TwoWire *wire_ = &Wire;
  uint8_t address_ = 0;
};
