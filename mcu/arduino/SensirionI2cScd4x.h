// SPDX-License-Identifier: GPL-3.0-or-later
// Carbon dioxide, temperature and humidity from an SCD40 or SCD41, over I2C. All
// functions return 0 if all is well.
#include <__commands.h>

#define SCD40_I2C_ADDR_62 0x62
#define SCD41_I2C_ADDR_62 0x62

class SensirionI2cScd4x {
public:
  SensirionI2cScd4x() { }
  void begin(TwoWire &wire, uint8_t address) { chip_.begin(address, &wire); }

  int16_t startPeriodicMeasurement() { return done(chip_.send(0x21B1), 0); }
  int16_t startLowPowerPeriodicMeasurement() { return done(chip_.send(0x21AC), 0); }
  int16_t stopPeriodicMeasurement() { return done(chip_.send(0x3F86), 500); }
  int16_t readMeasurement(uint16_t &co2, float &celsius, float &humidity) {
    uint16_t values[3];
    if (!chip_.ask(0xEC05, 1, values, 3)) return 1;
    co2 = values[0];
    celsius = -45 + 175 * (values[1] / 65535.0);
    humidity = 100 * (values[2] / 65535.0);
    return 0;
  }
  int16_t getDataReadyStatus(bool &isReady) {
    uint16_t value[1];
    if (!chip_.ask(0xE4B8, 1, value, 1)) return 1;
    isReady = (value[0] & 0x7FF) != 0;
    return 0;
  }
  int16_t getSerialNumber(uint64_t &serial) {
    uint16_t words[3];
    if (!chip_.ask(0x3682, 1, words, 3)) return 1;
    serial = (uint64_t)words[0] << 32 | (uint64_t)words[1] << 16 | words[2];
    return 0;
  }
  int16_t measureSingleShot() { return done(chip_.send(0x219D), 5000); }
  int16_t measureSingleShotRhtOnly() { return done(chip_.send(0x2196), 50); }
  int16_t measureAndReadSingleShot(uint16_t &co2, float &celsius, float &humidity) { return measureSingleShot() ? 1 : readMeasurement(co2, celsius, humidity); }
  int16_t wakeUp() {
    chip_.send(0x36F6); // there is no answer to this one
    delay(30);
    return 0;
  }
  int16_t powerDown() { return done(chip_.send(0x36E0), 1); }
  int16_t reinit() { return done(chip_.send(0x3646), 30); }
  int16_t setTemperatureOffset(float degrees) { return done(chip_.send(0x241D, (uint16_t)(degrees * 65535.0 / 175.0 + 0.5)), 1); }
  int16_t getTemperatureOffset(float &degrees) {
    uint16_t value[1];
    if (!chip_.ask(0x2318, 1, value, 1)) return 1;
    degrees = value[0] * 175.0 / 65535.0;
    return 0;
  }
  int16_t setSensorAltitude(uint16_t metres) { return done(chip_.send(0x2427, metres), 1); }
  int16_t setAmbientPressure(uint32_t pascal) { return done(chip_.send(0xE000, (uint16_t)(pascal / 100)), 1); }
  int16_t setAutomaticSelfCalibrationEnabled(uint16_t on) { return done(chip_.send(0x2416, on), 1); }
  int16_t persistSettings() { return done(chip_.send(0x3615), 800); }

private:
  int16_t done(bool good, int milliseconds) {
    delay(milliseconds);
    return good ? 0 : 1;
  }
  __Commands chip_;
};
