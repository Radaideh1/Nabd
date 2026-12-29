// SPDX-License-Identifier: GPL-3.0-or-later
// The position in space from a BNO055, over I2C.
#include <__chip.h>
#include <Adafruit_Sensor.h>
#include <utility/imumaths.h>

#define BNO055_ADDRESS_A 0x28
#define BNO055_ADDRESS_B 0x29
#define BNO055_ID 0xA0

enum adafruit_bno055_opmode_t {
  OPERATION_MODE_CONFIG, OPERATION_MODE_ACCONLY, OPERATION_MODE_MAGONLY, OPERATION_MODE_GYRONLY, OPERATION_MODE_ACCMAG,
  OPERATION_MODE_ACCGYRO, OPERATION_MODE_MAGGYRO, OPERATION_MODE_AMG, OPERATION_MODE_IMUPLUS, OPERATION_MODE_COMPASS,
  OPERATION_MODE_M4G, OPERATION_MODE_NDOF_FMC_OFF, OPERATION_MODE_NDOF
};

class Adafruit_BNO055 {
public:
  enum adafruit_vector_type_t {
    VECTOR_ACCELEROMETER = 0x08, VECTOR_MAGNETOMETER = 0x0E, VECTOR_GYROSCOPE = 0x14, VECTOR_EULER = 0x1A,
    VECTOR_LINEARACCEL = 0x28, VECTOR_GRAVITY = 0x2E
  };

  Adafruit_BNO055(int32_t id = -1, uint8_t address = BNO055_ADDRESS_A, TwoWire *wire = &Wire) {
    id_ = id;
    address_ = address;
    wire_ = wire;
  }
  bool begin(adafruit_bno055_opmode_t mode = OPERATION_MODE_NDOF) {
    chip_.begin(address_, wire_);
    if (!wait()) return false; // it needs 0.4 s after its supply comes
    chip_.write(0x3D, OPERATION_MODE_CONFIG);
    delay(20);
    chip_.write(0x3F, 0x20); // from the start again
    delay(30);
    if (!wait()) return false;
    delay(50);
    chip_.write(0x3E, 0);
    delay(10);
    chip_.write(0x3F, 0);
    delay(10);
    setMode(mode);
    return true;
  }
  void setMode(adafruit_bno055_opmode_t mode) {
    mode_ = mode;
    chip_.write(0x3D, mode);
    delay(30);
  }
  adafruit_bno055_opmode_t getMode() { return (adafruit_bno055_opmode_t)(chip_.read(0x3D) & 0x0F); }
  void setExtCrystalUse(bool on) {
    adafruit_bno055_opmode_t before = mode_;
    setMode(OPERATION_MODE_CONFIG);
    chip_.write(0x3F, on ? 0x80 : 0);
    delay(10);
    setMode(before);
  }

  void getCalibration(uint8_t *system, uint8_t *gyro, uint8_t *accel, uint8_t *mag) {
    uint8_t all = chip_.read(0x35);
    if (system) *system = all >> 6;
    if (gyro) *gyro = all >> 4 & 3;
    if (accel) *accel = all >> 2 & 3;
    if (mag) *mag = all & 3;
  }
  bool isFullyCalibrated() { return chip_.read(0x35) == 0xFF; }
  void getSystemStatus(uint8_t *status, uint8_t *test, uint8_t *error) {
    if (status) *status = chip_.read(0x39);
    if (test) *test = chip_.read(0x36);
    if (error) *error = chip_.read(0x3A);
  }

  imu::Vector getVector(adafruit_vector_type_t type) {
    uint8_t raw[6];
    chip_.read(type, raw, 6);
    double unit = type == VECTOR_ACCELEROMETER || type == VECTOR_LINEARACCEL || type == VECTOR_GRAVITY ? 100 : 16;
    return imu::Vector(both(raw, 0) / unit, both(raw, 2) / unit, both(raw, 4) / unit);
  }
  imu::Quaternion getQuat() {
    uint8_t raw[8];
    chip_.read(0x20, raw, 8);
    return imu::Quaternion(both(raw, 0) / 16384.0, both(raw, 2) / 16384.0, both(raw, 4) / 16384.0, both(raw, 6) / 16384.0);
  }
  int8_t getTemp() { return chip_.read(0x34); }

  bool getEvent(sensors_event_t *event) { return getEvent(event, VECTOR_EULER); }
  bool getEvent(sensors_event_t *event, adafruit_vector_type_t type) {
    event->version = 1;
    event->sensor_id = id_;
    event->timestamp = millis();
    imu::Vector v = getVector(type);
    if (type == VECTOR_EULER) {
      event->type = SENSOR_TYPE_ORIENTATION;
      put(&event->orientation, v, 1);
      event->orientation.roll = v.x(); // the names of the first two are like this in the real library
      event->orientation.pitch = v.y();
      event->orientation.heading = v.z();
    } else if (type == VECTOR_MAGNETOMETER) {
      event->type = SENSOR_TYPE_MAGNETIC_FIELD;
      put(&event->magnetic, v, 1);
    } else if (type == VECTOR_GYROSCOPE) {
      event->type = SENSOR_TYPE_GYROSCOPE;
      put(&event->gyro, v, SENSORS_DPS_TO_RADS);
    } else {
      event->type = type == VECTOR_LINEARACCEL ? SENSOR_TYPE_LINEAR_ACCELERATION : SENSOR_TYPE_ACCELEROMETER;
      put(&event->acceleration, v, 1);
    }
    return chip_.good();
  }
  void getSensor(sensor_t *sensor) { __describe(sensor, "BNO055", id_, SENSOR_TYPE_ORIENTATION, 0, 0.01); }
  void enterSuspendMode() { power(2); }
  void enterNormalMode() { power(0); }

private:
  bool wait() {
    for (int tries = 0; tries < 100; tries++) {
      if (chip_.isThere() && chip_.read(0x00) == BNO055_ID) return true;
      delay(10);
    }
    return false;
  }
  void power(int mode) {
    adafruit_bno055_opmode_t before = mode_;
    setMode(OPERATION_MODE_CONFIG);
    chip_.write(0x3E, mode);
    setMode(before);
  }
  void put(sensors_vec_t *to, imu::Vector v, float unit) {
    to->x = v.x() * unit;
    to->y = v.y() * unit;
    to->z = v.z() * unit;
  }
  int16_t both(uint8_t *raw, int at) { return raw[at + 1] << 8 | raw[at]; }
  __Chip chip_;
  TwoWire *wire_ = &Wire;
  uint8_t address_ = BNO055_ADDRESS_A;
  int32_t id_ = -1;
  adafruit_bno055_opmode_t mode_ = OPERATION_MODE_CONFIG;
};
