// SPDX-License-Identifier: GPL-3.0-or-later
// The voltage and the charge of a lithium cell from a MAX17048, over I2C.
#include <Wire.h>

#define MAX17048_ADDRESS 0x36

class Adafruit_MAX17048 {
public:
  bool begin(TwoWire *wire = &Wire) {
    wire_ = wire;
    wire_->begin();
    read(0x08);
    return good_;
  }
  float cellVoltage() { return read(0x02) * 0.000078125f; }
  float cellPercent() { return read(0x04) / 256.0f; }

private:
  uint16_t read(uint8_t place) {
    wire_->beginTransmission(MAX17048_ADDRESS);
    wire_->write(place);
    good_ = wire_->endTransmission() == 0;
    if (!good_ || wire_->requestFrom(MAX17048_ADDRESS, 2) != 2) return 0;
    uint16_t high = wire_->read();
    return high << 8 | wire_->read();
  }
  TwoWire *wire_;
  bool good_ = false;
};
