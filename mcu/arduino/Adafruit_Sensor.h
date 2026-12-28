// SPDX-License-Identifier: GPL-3.0-or-later
// The common form in which sensor libraries give their values.

#define SENSORS_GRAVITY_EARTH (9.80665F)
#define SENSORS_GRAVITY_STANDARD (SENSORS_GRAVITY_EARTH)
#define SENSORS_PRESSURE_SEALEVELHPA (1013.25F)
#define SENSORS_DPS_TO_RADS (0.017453293F)
#define SENSORS_RADS_TO_DPS (57.29577793F)

struct sensors_vec_t {
  float x, y, z;
};

struct sensors_event_t {
  int32_t version, sensor_id, type;
  int32_t timestamp;
  sensors_vec_t acceleration; // m/s^2
  sensors_vec_t gyro;         // rad/s
  sensors_vec_t magnetic;     // uT
  float temperature;          // degrees Celsius
  float relative_humidity;    // percent
  float pressure;             // hPa
  float light;                // lux
  float distance;             // cm
  float voltage, current;     // V, mA
};
