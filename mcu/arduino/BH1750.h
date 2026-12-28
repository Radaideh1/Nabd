// SPDX-License-Identifier: GPL-3.0-or-later
// Light in lux from a BH1750, over I2C.
#include <Wire.h>

#define BH1750_POWER_DOWN 0x00
#define BH1750_POWER_ON 0x01
#define BH1750_RESET 0x07

class BH1750 {
public:
  enum Mode {
    UNCONFIGURED = 0,
    CONTINUOUS_HIGH_RES_MODE = 0x10, CONTINUOUS_HIGH_RES_MODE_2 = 0x11, CONTINUOUS_LOW_RES_MODE = 0x13,
    ONE_TIME_HIGH_RES_MODE = 0x20, ONE_TIME_HIGH_RES_MODE_2 = 0x21, ONE_TIME_LOW_RES_MODE = 0x23
  };

  BH1750(uint8_t address = 0x23) : address_(address) { }

  bool begin(int mode = CONTINUOUS_HIGH_RES_MODE, uint8_t address = 0, TwoWire *wire = nullptr) {
    if (address != 0) address_ = address;
    if (wire) wire_ = wire;
    wire_->begin();
    return send(BH1750_POWER_ON) && configure(mode);
  }
  bool configure(int mode) {
    mode_ = mode;
    since_ = millis();
    return send(mode);
  }
  bool setMTreg(uint8_t time) {
    if (time < 31 || time > 254) return false;
    time_ = time;
    return send(0x40 | time >> 5) && send(0x60 | (time & 0x1F)) && configure(mode_);
  }
  bool measurementReady(bool maxWait = false) { return millis() - since_ >= needed(); }

  // Waits for the first measurement; -1 or less if something is wrong.
  float readLightLevel() {
    if (mode_ == UNCONFIGURED) return -2;
    while (!measurementReady()) delay(1);
    if (wire_->requestFrom(address_, 2) != 2) return -1;
    float level = wire_->read() << 8;
    level += wire_->read();
    level = level / 1.2f * 69 / time_;
    if ((mode_ & 3) == 1) level /= 2;
    return level;
  }

private:
  unsigned long needed() { return ((mode_ & 3) == 3 ? 16 : 120) * time_ / 69 + 1; }
  bool send(uint8_t value) {
    wire_->beginTransmission(address_);
    wire_->write(value);
    return wire_->endTransmission() == 0;
  }
  uint8_t address_;
  TwoWire *wire_ = &Wire;
  int mode_ = 0;
  uint8_t time_ = 69;
  unsigned long since_ = 0;
};
