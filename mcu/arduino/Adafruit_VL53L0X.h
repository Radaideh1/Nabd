// SPDX-License-Identifier: GPL-3.0-or-later
// The distance from a VL53L0X, with a number that tells if it is to be trusted.
#include <VL53L0X.h>

#define VL53L0X_I2C_ADDR 0x29

typedef int8_t VL53L0X_Error;
#define VL53L0X_ERROR_NONE 0
#define VL53L0X_ERROR_TIME_OUT -7
#define VL53L0X_ERROR_CONTROL_INTERFACE -20

struct VL53L0X_RangingMeasurementData_t {
  uint32_t TimeStamp;
  uint16_t RangeMilliMeter;
  uint8_t RangeStatus; // 0 is good, 4 is out of range
};

class Adafruit_VL53L0X {
public:
  enum VL53L0X_Sense_config_t { VL53L0X_SENSE_DEFAULT, VL53L0X_SENSE_LONG_RANGE, VL53L0X_SENSE_HIGH_SPEED, VL53L0X_SENSE_HIGH_ACCURACY };
  VL53L0X_Error Status = VL53L0X_ERROR_NONE;

  Adafruit_VL53L0X() { }
  bool begin(uint8_t address = VL53L0X_I2C_ADDR, bool debug = false, TwoWire *wire = &Wire, VL53L0X_Sense_config_t config = VL53L0X_SENSE_DEFAULT) {
    chip_ = VL53L0X();
    chip_.setBus(wire);
    chip_.setTimeout(1000);
    Status = VL53L0X_ERROR_CONTROL_INTERFACE;
    if (!chip_.init()) return false;
    if (address != VL53L0X_I2C_ADDR) chip_.setAddress(address);
    Status = VL53L0X_ERROR_NONE;
    return configSensor(config);
  }
  bool setAddress(uint8_t address) {
    chip_.setAddress(address);
    return true;
  }
  bool configSensor(VL53L0X_Sense_config_t config) {
    chip_.setSignalRateLimit(config == VL53L0X_SENSE_LONG_RANGE ? 0.1 : 0.25);
    chip_.setMeasurementTimingBudget(config == VL53L0X_SENSE_HIGH_ACCURACY ? 200000 : config == VL53L0X_SENSE_HIGH_SPEED ? 20000 : 33000);
    return true;
  }
  bool setMeasurementTimingBudgetMicroSeconds(uint32_t microseconds) { return chip_.setMeasurementTimingBudget(microseconds); }
  uint32_t getMeasurementTimingBudgetMicroSeconds() { return chip_.getMeasurementTimingBudget(); }

  VL53L0X_Error rangingTest(VL53L0X_RangingMeasurementData_t *data, bool debug = false) { return getSingleRangingMeasurement(data, debug); }
  VL53L0X_Error getSingleRangingMeasurement(VL53L0X_RangingMeasurementData_t *data, bool debug = false) {
    data->RangeMilliMeter = readRange();
    data->RangeStatus = status_;
    data->TimeStamp = millis();
    return Status;
  }
  uint16_t readRange() { return keep(chip_.readRangeSingleMillimeters()); }
  uint8_t readRangeStatus() { return status_; }

  bool startRange() {
    chip_.writeReg(0x0B, 0x01);
    chip_.writeReg(0x00, 0x01);
    return chip_.last_status == 0;
  }
  bool isRangeComplete() { return (chip_.readReg(0x13) & 7) != 0; }
  bool waitRangeComplete() {
    while (!isRangeComplete()) delay(1);
    return true;
  }
  uint16_t readRangeResult() { return keep(chip_.readRangeContinuousMillimeters()); }
  bool startRangeContinuous(uint16_t period = 50) {
    chip_.startContinuous(period);
    return chip_.last_status == 0;
  }
  void stopRangeContinuous() { chip_.stopContinuous(); }
  bool timeoutOccurred() { return false; }

private:
  uint16_t keep(uint16_t range) {
    bool late = chip_.timeoutOccurred();
    Status = late ? VL53L0X_ERROR_TIME_OUT : VL53L0X_ERROR_NONE;
    status_ = late ? 255 : chip_.__sees() ? 0 : 4;
    return range;
  }
  VL53L0X chip_;
  uint8_t status_ = 255;
};
