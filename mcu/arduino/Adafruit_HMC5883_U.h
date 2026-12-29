// SPDX-License-Identifier: GPL-3.0-or-later
// The magnetic field from an HMC5883L, over I2C.
#include <__chip.h>
#include <Adafruit_Sensor.h>

#define HMC5883_ADDRESS_MAG 0x1E

enum hmc5883MagGain {
  HMC5883_MAGGAIN_1_3 = 0x20, HMC5883_MAGGAIN_1_9 = 0x40, HMC5883_MAGGAIN_2_5 = 0x60, HMC5883_MAGGAIN_4_0 = 0x80,
  HMC5883_MAGGAIN_4_7 = 0xA0, HMC5883_MAGGAIN_5_6 = 0xC0, HMC5883_MAGGAIN_8_1 = 0xE0
};

class Adafruit_HMC5883_Unified {
public:
  Adafruit_HMC5883_Unified(int32_t id = -1) { id_ = id; }
  bool begin() {
    if (!chip_.begin(HMC5883_ADDRESS_MAG, &Wire) || chip_.read(0x0A) != 'H') return false;
    chip_.write(0x02, 0x00); // it measures again and again
    setMagGain(HMC5883_MAGGAIN_1_3);
    return true;
  }
  void setMagGain(hmc5883MagGain gain) {
    chip_.write(0x01, gain);
    switch (gain) {
      case HMC5883_MAGGAIN_1_3: perGauss_ = 1090; break;
      case HMC5883_MAGGAIN_1_9: perGauss_ = 820; break;
      case HMC5883_MAGGAIN_2_5: perGauss_ = 660; break;
      case HMC5883_MAGGAIN_4_0: perGauss_ = 440; break;
      case HMC5883_MAGGAIN_4_7: perGauss_ = 390; break;
      case HMC5883_MAGGAIN_5_6: perGauss_ = 330; break;
      case HMC5883_MAGGAIN_8_1: perGauss_ = 230; break;
    }
  }

  bool getEvent(sensors_event_t *event) {
    uint8_t raw[6];
    event->version = 1;
    event->sensor_id = id_;
    event->type = SENSOR_TYPE_MAGNETIC_FIELD;
    event->timestamp = millis();
    bool good = chip_.read(0x03, raw, 6); // x, z, y
    event->magnetic.x = both(raw, 0) / perGauss_ * SENSORS_GAUSS_TO_MICROTESLA;
    event->magnetic.y = both(raw, 4) / perGauss_ * SENSORS_GAUSS_TO_MICROTESLA;
    event->magnetic.z = both(raw, 2) / perGauss_ * SENSORS_GAUSS_TO_MICROTESLA;
    return good;
  }
  void getSensor(sensor_t *sensor) { __describe(sensor, "HMC5883", id_, SENSOR_TYPE_MAGNETIC_FIELD, 800, 0.2); }

private:
  int16_t both(uint8_t *raw, int at) { return raw[at] << 8 | raw[at + 1]; }
  __Chip chip_;
  int32_t id_ = -1;
  float perGauss_ = 1090;
};
