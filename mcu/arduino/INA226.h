// SPDX-License-Identifier: GPL-3.0-or-later
// Voltage, current and power from an INA226, over I2C. Call setMaxCurrentShunt()
// first: the usual module has 0.1 ohms and can measure 0.8 A.
#include <__chip.h>

#define INA226_ERR_NONE 0x0000
#define INA226_ERR_SHUNTVOLTAGE_HIGH 0x8000
#define INA226_ERR_MAXCURRENT_LOW 0x8001
#define INA226_ERR_SHUNT_LOW 0x8002
#define INA226_ERR_NORMALIZE_FAILED 0x8003
#define INA226_1_SAMPLE 0
#define INA226_4_SAMPLES 1
#define INA226_16_SAMPLES 2
#define INA226_64_SAMPLES 3
#define INA226_128_SAMPLES 4
#define INA226_256_SAMPLES 5
#define INA226_512_SAMPLES 6
#define INA226_1024_SAMPLES 7

class INA226 {
public:
  INA226(uint8_t address, TwoWire *wire = &Wire) : address_(address) { wire_ = wire; }
  bool begin() { return chip_.begin(address_, wire_); }
  bool isConnected() { return chip_.isThere(); }
  uint8_t getAddress() { return address_; }

  float getBusVoltage() { return chip_.read16(2) * 1.25e-3; }
  float getShuntVoltage() { return (int16_t)chip_.read16(1) * 2.5e-6; }
  float getCurrent() { return (int16_t)chip_.read16(4) * step_; }
  float getPower() { return chip_.read16(3) * (step_ * 25); }
  float getBusVoltage_mV() { return getBusVoltage() * 1e3; }
  float getShuntVoltage_mV() { return getShuntVoltage() * 1e3; }
  float getShuntVoltage_uV() { return getShuntVoltage() * 1e6; }
  float getCurrent_mA() { return getCurrent() * 1e3; }
  float getCurrent_uA() { return getCurrent() * 1e6; }
  float getPower_mW() { return getPower() * 1e3; }
  float getPower_uW() { return getPower() * 1e6; }
  bool isConversionReady() { return chip_.read16(6) & 8; }
  bool waitConversionReady(uint32_t timeout = 600) {
    unsigned long start = millis();
    while (millis() - start <= timeout) {
      if (isConversionReady()) return true;
      delay(1);
    }
    return false;
  }

  // The largest current in amperes, and the resistance in ohms. 0 if all is well.
  int setMaxCurrentShunt(float maxCurrent = 20.0, float shunt = 0.002, bool normalize = true) {
    if (maxCurrent * shunt > 0.08192) return INA226_ERR_SHUNTVOLTAGE_HIGH;
    if (maxCurrent < 0.001) return INA226_ERR_MAXCURRENT_LOW;
    if (shunt < 0.001) return INA226_ERR_SHUNT_LOW;
    double step = maxCurrent / 32768.0;
    if (normalize) { // to 1, 2 or 5 and zeros
      double unit = 1e-6;
      const int parts[3] = {1, 2, 5};
      bool found = false;
      for (int k = 0; k < 6 && !found; k++, unit *= 10)
        for (int i = 0; i < 3 && !found; i++)
          if (parts[i] * unit >= step) {
            step = parts[i] * unit;
            found = true;
          }
      if (!found) return INA226_ERR_NORMALIZE_FAILED;
    }
    unsigned long calibration = 0.00512 / (step * shunt) + 0.5;
    while (calibration > 65535) {
      step *= 2;
      calibration /= 2;
    }
    step_ = step;
    shunt_ = shunt;
    chip_.write16(5, calibration);
    return INA226_ERR_NONE;
  }
  bool isCalibrated() { return step_ != 0; }
  float getCurrentLSB() { return step_; }
  float getShunt() { return shunt_; }
  float getMaxCurrent() { return step_ * 32768; }
  bool setAverage(uint8_t average) { return average < 8 && change(0x0E00, average << 9); }
  bool setBusVoltageConversionTime(uint8_t time) { return time < 8 && change(0x01C0, time << 6); }
  bool setShuntVoltageConversionTime(uint8_t time) { return time < 8 && change(0x0038, time << 3); }
  bool setMode(uint8_t mode = 7) { return mode < 8 && change(7, mode); }
  bool reset() {
    step_ = 0;
    return chip_.write16(0, 0x8000);
  }
  uint16_t getManufacturerID() { return chip_.read16(0xFE); }
  uint16_t getDieID() { return chip_.read16(0xFF); }

private:
  bool change(uint16_t mask, uint16_t value) { return chip_.write16(0, (chip_.read16(0) & ~mask) | value); }
  __Chip chip_;
  TwoWire *wire_;
  uint8_t address_;
  float step_ = 0, shunt_ = 0;
};
