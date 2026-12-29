// SPDX-License-Identifier: GPL-3.0-or-later
// Carbon dioxide, temperature and humidity from an SCD40 or SCD41, over I2C.
#include <SensirionI2cScd4x.h>

class SCD4x {
public:
  SCD4x(int type = 0) { }
  bool begin(TwoWire &wire = Wire, bool measBegin = true, bool autoCalibrate = true, bool skipStopPeriodicMeasurements = false, bool pollAndSetDeviceType = true) {
    chip_.begin(wire, SCD41_I2C_ADDR_62);
    if (!skipStopPeriodicMeasurements && chip_.stopPeriodicMeasurement()) return false;
    uint64_t serial;
    if (chip_.getSerialNumber(serial)) return false;
    chip_.setAutomaticSelfCalibrationEnabled(autoCalibrate);
    return !measBegin || startPeriodicMeasurement();
  }
  bool startPeriodicMeasurement() { return chip_.startPeriodicMeasurement() == 0; }
  bool stopPeriodicMeasurement(uint16_t wait = 500) { return chip_.stopPeriodicMeasurement() == 0; }
  bool measureSingleShot() { return chip_.measureSingleShot() == 0; }
  bool getDataReadyStatus() {
    bool ready = false;
    return chip_.getDataReadyStatus(ready) == 0 && ready;
  }
  bool readMeasurement() { return getDataReadyStatus() && chip_.readMeasurement(co2_, celsius_, humidity_) == 0; }
  uint16_t getCO2() {
    look();
    fresh_[0] = false;
    return co2_;
  }
  float getTemperature() {
    look();
    fresh_[1] = false;
    return celsius_;
  }
  float getHumidity() {
    look();
    fresh_[2] = false;
    return humidity_;
  }
  bool setTemperatureOffset(float degrees) { return chip_.setTemperatureOffset(degrees) == 0; }
  bool setSensorAltitude(uint16_t metres) { return chip_.setSensorAltitude(metres) == 0; }

private:
  void look() {
    if (fresh_[0] && fresh_[1] && fresh_[2]) return;
    if (readMeasurement()) fresh_[0] = fresh_[1] = fresh_[2] = true;
  }
  SensirionI2cScd4x chip_;
  uint16_t co2_ = 0;
  float celsius_ = 0, humidity_ = 0;
  bool fresh_[3] = {false, false, false};
};
