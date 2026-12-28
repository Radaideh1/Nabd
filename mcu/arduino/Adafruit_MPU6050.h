// SPDX-License-Identifier: GPL-3.0-or-later
// Acceleration and rotation from an MPU6050, over I2C.
#include <Wire.h>
#include <Adafruit_Sensor.h>

#define MPU6050_I2CADDR_DEFAULT 0x68

enum mpu6050_accel_range_t { MPU6050_RANGE_2_G, MPU6050_RANGE_4_G, MPU6050_RANGE_8_G, MPU6050_RANGE_16_G };
enum mpu6050_gyro_range_t { MPU6050_RANGE_250_DEG, MPU6050_RANGE_500_DEG, MPU6050_RANGE_1000_DEG, MPU6050_RANGE_2000_DEG };
enum mpu6050_bandwidth_t { MPU6050_BAND_260_HZ, MPU6050_BAND_184_HZ, MPU6050_BAND_94_HZ, MPU6050_BAND_44_HZ, MPU6050_BAND_21_HZ, MPU6050_BAND_10_HZ, MPU6050_BAND_5_HZ };

class Adafruit_MPU6050 {
public:
  Adafruit_MPU6050() { }

  bool begin(uint8_t address = MPU6050_I2CADDR_DEFAULT, TwoWire *wire = &Wire, int32_t sensor = 0) {
    wire_ = wire;
    address_ = address;
    wire_->begin();
    if (read(0x75) != 0x68) return false;
    write(0x6B, 0x80);
    delay(100);
    setGyroRange(MPU6050_RANGE_500_DEG);
    setAccelerometerRange(MPU6050_RANGE_2_G);
    setFilterBandwidth(MPU6050_BAND_260_HZ);
    write(0x6B, 0x01);
    delay(100);
    return true;
  }
  void setAccelerometerRange(int range) {
    accelerationRange_ = range;
    write(0x1C, range << 3);
  }
  int getAccelerometerRange() { return accelerationRange_; }
  void setGyroRange(int range) {
    gyroRange_ = range;
    write(0x1B, range << 3);
  }
  int getGyroRange() { return gyroRange_; }
  void setFilterBandwidth(int bandwidth) { write(0x1A, bandwidth); }
  int getFilterBandwidth() { return read(0x1A) & 7; }
  bool enableSleep(bool on) {
    write(0x6B, on ? 0x41 : 0x01);
    return true;
  }

  bool getEvent(sensors_event_t *a, sensors_event_t *g, sensors_event_t *t) {
    wire_->beginTransmission(address_);
    wire_->write(0x3B);
    if (wire_->endTransmission(false) != 0) return false;
    if (wire_->requestFrom(address_, 14) != 14) return false;
    float perG = 16384 >> accelerationRange_, perDegree = 131.0f / (1 << gyroRange_);
    a->acceleration.x = next() / perG * SENSORS_GRAVITY_EARTH;
    a->acceleration.y = next() / perG * SENSORS_GRAVITY_EARTH;
    a->acceleration.z = next() / perG * SENSORS_GRAVITY_EARTH;
    t->temperature = next() / 340.0f + 36.53f;
    g->gyro.x = next() / perDegree * SENSORS_DPS_TO_RADS;
    g->gyro.y = next() / perDegree * SENSORS_DPS_TO_RADS;
    g->gyro.z = next() / perDegree * SENSORS_DPS_TO_RADS;
    a->timestamp = g->timestamp = t->timestamp = millis();
    return true;
  }

private:
  int16_t next() {
    int16_t high = wire_->read();
    return high << 8 | wire_->read();
  }
  void write(uint8_t place, uint8_t value) {
    wire_->beginTransmission(address_);
    wire_->write(place);
    wire_->write(value);
    wire_->endTransmission();
  }
  int read(uint8_t place) {
    wire_->beginTransmission(address_);
    wire_->write(place);
    if (wire_->endTransmission(false) != 0) return -1;
    wire_->requestFrom(address_, 1);
    return wire_->read();
  }
  TwoWire *wire_;
  uint8_t address_ = 0;
  int accelerationRange_ = 0, gyroRange_ = 1;
};
