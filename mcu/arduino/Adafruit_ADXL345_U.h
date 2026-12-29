// SPDX-License-Identifier: GPL-3.0-or-later
// Acceleration from an ADXL345, over I2C.
#include <__chip.h>
#include <Adafruit_Sensor.h>

#define ADXL345_DEFAULT_ADDRESS 0x53
#define ADXL345_REG_DEVID 0x00
#define ADXL345_REG_OFSX 0x1E
#define ADXL345_REG_OFSY 0x1F
#define ADXL345_REG_OFSZ 0x20
#define ADXL345_REG_BW_RATE 0x2C
#define ADXL345_REG_POWER_CTL 0x2D
#define ADXL345_REG_INT_ENABLE 0x2E
#define ADXL345_REG_DATA_FORMAT 0x31
#define ADXL345_REG_DATAX0 0x32
#define ADXL345_REG_DATAY0 0x34
#define ADXL345_REG_DATAZ0 0x36

enum range_t { ADXL345_RANGE_2_G, ADXL345_RANGE_4_G, ADXL345_RANGE_8_G, ADXL345_RANGE_16_G };
enum dataRate_t {
  ADXL345_DATARATE_0_10_HZ, ADXL345_DATARATE_0_20_HZ, ADXL345_DATARATE_0_39_HZ, ADXL345_DATARATE_0_78_HZ,
  ADXL345_DATARATE_1_56_HZ, ADXL345_DATARATE_3_13_HZ, ADXL345_DATARATE_6_25HZ, ADXL345_DATARATE_12_5_HZ,
  ADXL345_DATARATE_25_HZ, ADXL345_DATARATE_50_HZ, ADXL345_DATARATE_100_HZ, ADXL345_DATARATE_200_HZ,
  ADXL345_DATARATE_400_HZ, ADXL345_DATARATE_800_HZ, ADXL345_DATARATE_1600_HZ, ADXL345_DATARATE_3200_HZ
};

class Adafruit_ADXL345_Unified {
public:
  Adafruit_ADXL345_Unified(int32_t id = -1) { id_ = id; }
  bool begin(uint8_t address = ADXL345_DEFAULT_ADDRESS) {
    if (!chip_.begin(address, &Wire) || getDeviceID() != 0xE5) return false;
    writeRegister(ADXL345_REG_POWER_CTL, 0x08); // it measures
    setRange(ADXL345_RANGE_2_G);
    return true;
  }
  void setRange(range_t range) { writeRegister(ADXL345_REG_DATA_FORMAT, 0x08 | range); } // as fine in every range
  range_t getRange() { return (range_t)(readRegister(ADXL345_REG_DATA_FORMAT) & 3); }
  void setDataRate(dataRate_t rate) { writeRegister(ADXL345_REG_BW_RATE, rate); }
  dataRate_t getDataRate() { return (dataRate_t)(readRegister(ADXL345_REG_BW_RATE) & 0x0F); }

  bool getEvent(sensors_event_t *event) {
    uint8_t raw[6];
    event->version = 1;
    event->sensor_id = id_;
    event->type = SENSOR_TYPE_ACCELEROMETER;
    event->timestamp = millis();
    bool good = chip_.read(ADXL345_REG_DATAX0, raw, 6);
    event->acceleration.x = both(raw, 0) / 256.0f * SENSORS_GRAVITY_EARTH;
    event->acceleration.y = both(raw, 2) / 256.0f * SENSORS_GRAVITY_EARTH;
    event->acceleration.z = both(raw, 4) / 256.0f * SENSORS_GRAVITY_EARTH;
    return good;
  }
  void getSensor(sensor_t *sensor) { __describe(sensor, "ADXL345", id_, SENSOR_TYPE_ACCELEROMETER, 16 * SENSORS_GRAVITY_EARTH, SENSORS_GRAVITY_EARTH / 256); }

  uint8_t getDeviceID() { return readRegister(ADXL345_REG_DEVID); }
  void writeRegister(uint8_t place, uint8_t value) { chip_.write(place, value); }
  uint8_t readRegister(uint8_t place) { return chip_.read(place); }
  int16_t read16(uint8_t place) { return chip_.read16low(place); }
  int16_t getX() { return read16(ADXL345_REG_DATAX0); }
  int16_t getY() { return read16(ADXL345_REG_DATAY0); }
  int16_t getZ() { return read16(ADXL345_REG_DATAZ0); }

private:
  int16_t both(uint8_t *raw, int at) { return raw[at + 1] << 8 | raw[at]; }
  __Chip chip_;
  int32_t id_ = -1;
};
