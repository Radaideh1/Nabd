// SPDX-License-Identifier: GPL-3.0-or-later
// Voltage, current and power from an INA219 with 0.1 ohms, over I2C.
#include <Wire.h>

#define INA219_ADDRESS 0x40

class Adafruit_INA219 {
public:
  Adafruit_INA219(uint8_t address = INA219_ADDRESS) : address_(address) { }

  bool begin(TwoWire *wire = &Wire) {
    wire_ = wire;
    wire_->begin();
    setCalibration_32V_2A();
    return good_;
  }
  bool success() { return good_; }
  void setCalibration_32V_2A() { set(4096, 0x399F, 10, 2); }
  void setCalibration_32V_1A() { set(10240, 0x399F, 25, 0.8f); }
  void setCalibration_16V_400mA() { set(8192, 0x019F, 20, 1); }

  float getBusVoltage_V() { return (int16_t)(read(0x02) >> 3) * 4 * 0.001f; }
  float getShuntVoltage_mV() { return (int16_t)read(0x01) * 0.01f; }
  float getCurrent_mA() {
    write(0x05, calibration_);
    return (int16_t)read(0x04) / perMilliampere_;
  }
  float getPower_mW() {
    write(0x05, calibration_);
    return read(0x03) * milliwatts_;
  }
  void powerSave(bool on) { write(0x00, on ? settings_ & 0xFFF8 : settings_); }

private:
  void set(uint16_t calibration, uint16_t settings, float perMilliampere, float milliwatts) {
    calibration_ = calibration;
    settings_ = settings;
    perMilliampere_ = perMilliampere;
    milliwatts_ = milliwatts;
    write(0x05, calibration);
    write(0x00, settings);
  }
  void write(uint8_t place, uint16_t value) {
    wire_->beginTransmission(address_);
    wire_->write(place);
    wire_->write(value >> 8);
    wire_->write(value & 0xFF);
    good_ = wire_->endTransmission() == 0;
  }
  uint16_t read(uint8_t place) {
    wire_->beginTransmission(address_);
    wire_->write(place);
    good_ = wire_->endTransmission() == 0;
    if (!good_ || wire_->requestFrom(address_, 2) != 2) return 0;
    uint16_t high = wire_->read();
    return high << 8 | wire_->read();
  }
  TwoWire *wire_;
  uint8_t address_;
  uint16_t calibration_ = 0, settings_ = 0;
  float perMilliampere_ = 10, milliwatts_ = 2;
  bool good_ = false;
};
