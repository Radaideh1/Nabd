// SPDX-License-Identifier: GPL-3.0-or-later
// The common form in which sensor libraries give their values.

#define SENSORS_GRAVITY_EARTH (9.80665F)
#define SENSORS_GRAVITY_MOON (1.6F)
#define SENSORS_GRAVITY_STANDARD (SENSORS_GRAVITY_EARTH)
#define SENSORS_MAGFIELD_EARTH_MAX (60.0F)
#define SENSORS_MAGFIELD_EARTH_MIN (30.0F)
#define SENSORS_PRESSURE_SEALEVELHPA (1013.25F)
#define SENSORS_DPS_TO_RADS (0.017453293F)
#define SENSORS_RADS_TO_DPS (57.29577793F)
#define SENSORS_GAUSS_TO_MICROTESLA (100)

#define SENSOR_TYPE_ACCELEROMETER 1
#define SENSOR_TYPE_MAGNETIC_FIELD 2
#define SENSOR_TYPE_ORIENTATION 3
#define SENSOR_TYPE_GYROSCOPE 4
#define SENSOR_TYPE_LINEAR_ACCELERATION 10

struct sensors_vec_t {
  float x, y, z;
  float roll, pitch, heading; // of an orientation: the same three numbers
};

struct sensors_event_t {
  int32_t version, sensor_id, type;
  int32_t timestamp;
  sensors_vec_t acceleration; // m/s^2
  sensors_vec_t gyro;         // rad/s
  sensors_vec_t magnetic;     // uT
  sensors_vec_t orientation;  // degrees
  float temperature;          // degrees Celsius
  float relative_humidity;    // percent
  float pressure;             // hPa
  float light;                // lux
  float distance;             // cm
  float voltage, current;     // V, mA
};

// What a sensor can do.
struct sensor_t {
  char name[12];
  int32_t version, sensor_id, type;
  float max_value, min_value, resolution;
  int32_t min_delay;
};
void __describe(sensor_t *sensor, const char *name, int32_t id, int32_t type, float most, float resolution) {
  strncpy(sensor->name, name, 11);
  sensor->name[11] = 0;
  sensor->version = 1;
  sensor->sensor_id = id;
  sensor->type = type;
  sensor->max_value = most;
  sensor->min_value = -most;
  sensor->resolution = resolution;
  sensor->min_delay = 0;
}
