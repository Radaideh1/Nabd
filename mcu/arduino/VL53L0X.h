// SPDX-License-Identifier: GPL-3.0-or-later
// The distance from a VL53L0X in millimetres, over I2C.
#include <__chip.h>

class VL53L0X {
public:
  enum vcselPeriodType { VcselPeriodPreRange, VcselPeriodFinalRange };
  uint8_t last_status = 0;

  VL53L0X() { }
  void setBus(TwoWire *wire) { wire_ = wire; }
  TwoWire *getBus() { return wire_; }
  void setAddress(uint8_t address) {
    writeReg(0x8A, address & 0x7F);
    address_ = address;
    chip_.begin(address_, wire_);
  }
  uint8_t getAddress() { return address_; }

  bool init(bool io_2v8 = true) {
    if (!chip_.begin(address_, wire_) || readReg(0xC0) != 0xEE) return false;
    setSignalRateLimit(0.25);
    setMeasurementTimingBudget(33000);
    return true;
  }
  void writeReg(uint8_t place, uint8_t value) { last_status = chip_.write(place, value) ? 0 : 2; }
  void writeReg16Bit(uint8_t place, uint16_t value) { last_status = chip_.write16(place, value) ? 0 : 2; }
  uint8_t readReg(uint8_t place) { return chip_.read(place); }
  uint16_t readReg16Bit(uint8_t place) { return chip_.read16(place); }

  // With 0.1 instead of 0.25 it sees up to 2 m instead of 1.2 m.
  bool setSignalRateLimit(float limit) {
    if (limit < 0 || limit > 511.99) return false;
    writeReg16Bit(0x44, limit * 128);
    return true;
  }
  float getSignalRateLimit() { return readReg16Bit(0x44) / 128.0; }
  bool setMeasurementTimingBudget(uint32_t microseconds) {
    if (microseconds < 20000) return false;
    writeReg16Bit(0x71, microseconds / 1000);
    return true;
  }
  uint32_t getMeasurementTimingBudget() { return readReg16Bit(0x71) * 1000; }
  bool setVcselPulsePeriod(vcselPeriodType type, uint8_t clocks) {
    if (type == VcselPeriodPreRange ? clocks < 12 || clocks > 18 : clocks < 8 || clocks > 14) return false;
    if (clocks % 2) return false;
    clocks_[type] = clocks;
    return true;
  }
  uint8_t getVcselPulsePeriod(vcselPeriodType type) { return clocks_[type]; }

  void startContinuous(uint32_t period = 0) { // milliseconds, 0 is as fast as it can
    if (period) writeReg16Bit(0x04, period);
    writeReg(0x00, period ? 0x04 : 0x02);
  }
  void stopContinuous() {
    writeReg(0x00, 0x00);
    writeReg(0x0B, 0x01);
  }
  uint16_t readRangeContinuousMillimeters() {
    uint32_t start = millis();
    while (!(readReg(0x13) & 7)) {
      if (timeout_ > 0 && millis() - start > timeout_) {
        late_ = true;
        return 65535;
      }
      delay(1);
    }
    uint16_t range = readReg16Bit(0x1E);
    status_ = readReg(0x14) >> 3 & 15;
    writeReg(0x0B, 0x01);
    return range;
  }
  uint16_t readRangeSingleMillimeters() {
    writeReg(0x0B, 0x01);
    writeReg(0x00, 0x01);
    return readRangeContinuousMillimeters();
  }

  void setTimeout(uint16_t timeout) { timeout_ = timeout; }
  uint16_t getTimeout() { return timeout_; }
  bool timeoutOccurred() {
    bool late = late_;
    late_ = false;
    return late;
  }
  bool __sees() { return status_ == 11; } // for the other library

private:
  __Chip chip_;
  TwoWire *wire_ = &Wire;
  uint8_t address_ = 0x29, status_ = 11, clocks_[2] = {14, 10};
  uint16_t timeout_ = 0;
  bool late_ = false;
};
