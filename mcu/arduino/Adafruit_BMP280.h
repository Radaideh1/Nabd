// SPDX-License-Identifier: GPL-3.0-or-later
// Temperature and air pressure from a BMP280, over I2C.
#include <Wire.h>
#include <Adafruit_Sensor.h>

#define BMP280_ADDRESS 0x77
#define BMP280_ADDRESS_ALT 0x76
#define BMP280_CHIPID 0x58

class Adafruit_BMP280 {
public:
  enum sensor_sampling { SAMPLING_NONE, SAMPLING_X1, SAMPLING_X2, SAMPLING_X4, SAMPLING_X8, SAMPLING_X16 };
  enum sensor_mode { MODE_SLEEP = 0, MODE_FORCED = 1, MODE_NORMAL = 3, MODE_SOFT_RESET_CODE = 0xB6 };
  enum sensor_filter { FILTER_OFF, FILTER_X2, FILTER_X4, FILTER_X8, FILTER_X16 };
  enum standby_duration { STANDBY_MS_1, STANDBY_MS_63, STANDBY_MS_125, STANDBY_MS_250, STANDBY_MS_500, STANDBY_MS_1000, STANDBY_MS_2000, STANDBY_MS_4000 };

  Adafruit_BMP280(TwoWire *wire = &Wire) : wire_(wire) { }

  bool begin(uint8_t address = BMP280_ADDRESS, uint8_t chip = BMP280_CHIPID) {
    address_ = address;
    wire_->begin();
    id_ = read(0xD0, 1);
    if (id_ != chip) return false;
    t1_ = low(0x88), t2_ = signedLow(0x8A), t3_ = signedLow(0x8C);
    p1_ = low(0x8E);
    for (int i = 0; i < 8; i++) p_[i] = signedLow(0x90 + 2 * i);
    setSampling();
    delay(100);
    return true;
  }
  void setSampling(int mode = MODE_NORMAL, int temperature = SAMPLING_X16, int pressure = SAMPLING_X16, int filter = FILTER_OFF, int standby = STANDBY_MS_1) {
    settings_ = temperature << 5 | pressure << 2 | mode;
    write(0xF5, standby << 5 | filter << 2);
    write(0xF4, settings_);
  }
  bool takeForcedMeasurement() {
    write(0xF4, settings_);
    for (int i = 0; i < 500 && (read(0xF3, 1) & 8); i++) delay(1);
    return true;
  }
  uint8_t sensorID() { return id_; }

  float readTemperature() {
    long raw = read(0xFA, 3) >> 4;
    if (raw == 0x80000 || id_ == 0) return NAN;
    double a = (raw / 16384.0 - t1_ / 1024.0) * t2_, b = raw / 131072.0 - t1_ / 8192.0;
    fine_ = a + b * b * t3_;
    return fine_ / 5120;
  }
  float readPressure() { // in Pa
    if (isnan(readTemperature())) return NAN;
    long raw = read(0xF7, 3) >> 4;
    if (raw == 0x80000) return NAN;
    double t = fine_ / 2 - 64000;
    double offset = (t * t * p_[4] / 32768 + t * p_[3] * 2) / 4 + p_[2] * 65536.0;
    double scale = (1 + (p_[1] * t * t / 524288 + p_[0] * t) / 524288 / 32768) * p1_;
    if (scale == 0) return 0;
    double p = (1048576.0 - raw - offset / 4096) * 6250 / scale;
    return p + (p_[7] * p * p / 2147483648.0 + p * p_[6] / 32768 + p_[5]) / 16;
  }
  float readAltitude(float seaLevel = 1013.25) { return 44330 * (1 - pow(readPressure() / 100 / seaLevel, 0.1903)); }
  float seaLevelForAltitude(float altitude, float pressure) { return pressure / pow(1 - altitude / 44330, 5.255); }

private:
  void write(uint8_t place, uint8_t value) {
    wire_->beginTransmission(address_);
    wire_->write(place);
    wire_->write(value);
    wire_->endTransmission();
  }
  uint32_t read(uint8_t place, uint8_t count) {
    wire_->beginTransmission(address_);
    wire_->write(place);
    if (wire_->endTransmission() != 0) return 0;
    wire_->requestFrom(address_, count);
    uint32_t value = 0;
    while (wire_->available()) value = value << 8 | wire_->read();
    return value;
  }
  uint16_t low(uint8_t place) {
    uint16_t v = read(place, 2);
    return v >> 8 | v << 8;
  }
  int16_t signedLow(uint8_t place) { return low(place); }

  TwoWire *wire_;
  uint8_t address_ = 0, id_ = 0, settings_ = 0;
  double fine_ = 0;
  uint16_t t1_ = 0, p1_ = 0;
  int t2_ = 0, t3_ = 0, p_[8];
};
