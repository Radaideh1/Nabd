// SPDX-License-Identifier: GPL-3.0-or-later
// Dust from a PMS5003, over a serial port with 9600 baud.
#include <HardwareSerial.h>

struct PM25_AQI_Data {
  uint16_t framelen;
  uint16_t pm10_standard, pm25_standard, pm100_standard;
  uint16_t pm10_env, pm25_env, pm100_env;
  uint16_t particles_03um, particles_05um, particles_10um, particles_25um, particles_50um, particles_100um;
  uint16_t unused, checksum;
};

class Adafruit_PM25AQI {
public:
  Adafruit_PM25AQI() { }
  bool begin_UART(Stream *port) {
    port_ = port;
    return true;
  }
  bool read(PM25_AQI_Data *data) {
    if (!port_->available()) return false;
    if (port_->peek() != 0x42) {
      port_->read();
      return false;
    }
    if (port_->available() < 32) return false;
    uint8_t frame[32];
    port_->readBytes(frame, 32);
    uint16_t sum = 0, all[15];
    for (int i = 0; i < 30; i++) sum += frame[i];
    for (int i = 0; i < 15; i++) all[i] = frame[2 + 2 * i] << 8 | frame[3 + 2 * i];
    if (sum != all[14]) return false;
    data->framelen = all[0];
    data->pm10_standard = all[1];
    data->pm25_standard = all[2];
    data->pm100_standard = all[3];
    data->pm10_env = all[4];
    data->pm25_env = all[5];
    data->pm100_env = all[6];
    data->particles_03um = all[7];
    data->particles_05um = all[8];
    data->particles_10um = all[9];
    data->particles_25um = all[10];
    data->particles_50um = all[11];
    data->particles_100um = all[12];
    data->unused = all[13];
    data->checksum = all[14];
    return true;
  }

private:
  Stream *port_;
};
