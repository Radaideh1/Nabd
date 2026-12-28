// SPDX-License-Identifier: GPL-3.0-or-later
// Temperature, humidity and air pressure from a BME280, over I2C.
#include <Wire.h>
#include <Adafruit_Sensor.h>

#define BME280_ADDRESS 0x77
#define BME280_ADDRESS_ALTERNATE 0x76

class Adafruit_BME280 {
public:
  enum sensor_sampling { SAMPLING_NONE, SAMPLING_X1, SAMPLING_X2, SAMPLING_X4, SAMPLING_X8, SAMPLING_X16 };
  enum sensor_mode { MODE_SLEEP = 0, MODE_FORCED = 1, MODE_NORMAL = 3 };
  enum sensor_filter { FILTER_OFF, FILTER_X2, FILTER_X4, FILTER_X8, FILTER_X16 };
  enum standby_duration { STANDBY_MS_0_5, STANDBY_MS_62_5, STANDBY_MS_125, STANDBY_MS_250, STANDBY_MS_500, STANDBY_MS_1000, STANDBY_MS_10, STANDBY_MS_20 };

  Adafruit_BME280() { }

  bool begin(uint8_t address = BME280_ADDRESS, TwoWire *wire = &Wire) {
    wire_ = wire;
    address_ = address;
    wire_->begin();
    id_ = read(0xD0, 1);
    if (id_ != 0x60) return false;
    write(0xE0, 0xB6);
    delay(10);
    t1_ = low(0x88), t2_ = signedLow(0x8A), t3_ = signedLow(0x8C);
    p1_ = low(0x8E);
    for (int i = 0; i < 8; i++) p_[i] = signedLow(0x90 + 2 * i);
    h1_ = read(0xA1, 1), h2_ = signedLow(0xE1), h3_ = read(0xE3, 1);
    int e4 = read(0xE4, 1), e5 = read(0xE5, 1), e6 = read(0xE6, 1);
    h4_ = (int8_t)e4 * 16 + (e5 & 0x0F);
    h5_ = (int8_t)e6 * 16 + (e5 >> 4);
    h6_ = (int8_t)read(0xE7, 1);
    setSampling();
    delay(100);
    return true;
  }
  void setSampling(int mode = MODE_NORMAL, int temperature = SAMPLING_X16, int pressure = SAMPLING_X16, int humidity = SAMPLING_X16, int filter = FILTER_OFF, int standby = STANDBY_MS_0_5) {
    settings_ = temperature << 5 | pressure << 2 | mode;
    write(0xF4, 0);
    write(0xF2, humidity);
    write(0xF5, standby << 5 | filter << 2);
    write(0xF4, settings_);
  }
  bool takeForcedMeasurement() {
    write(0xF4, settings_);
    for (int i = 0; i < 500 && (read(0xF3, 1) & 8); i++) delay(1);
    return true;
  }
  uint32_t sensorID() { return id_; }

  float readTemperature() {
    long raw = read(0xFA, 3) >> 4;
    if (raw == 0x80000 || id_ == 0) return NAN;
    double a = (raw / 16384.0 - t1_ / 1024.0) * t2_, b = raw / 131072.0 - t1_ / 8192.0;
    fine_ = a + b * b * t3_;
    return fine_ / 5120 + offset_;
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
  float readHumidity() {
    if (isnan(readTemperature())) return NAN;
    long raw = read(0xFD, 2);
    if (raw == 0x8000) return NAN;
    double t = fine_ - 76800;
    double h = (raw - (h4_ * 64.0 + h5_ / 16384.0 * t)) * (h2_ / 65536.0 * (1 + h6_ / 67108864.0 * t * (1 + h3_ / 67108864.0 * t)));
    return constrain(h * (1 - h1_ * h / 524288), 0.0, 100.0);
  }
  float readAltitude(float seaLevel) { return 44330 * (1 - pow(readPressure() / 100 / seaLevel, 0.1903)); }
  float seaLevelForAltitude(float altitude, float pressure) { return pressure / pow(1 - altitude / 44330, 5.255); }
  float getTemperatureCompensation() { return offset_; }
  void setTemperatureCompensation(float offset) { offset_ = offset; }

private:
  void write(uint8_t place, uint8_t value) {
    wire_->beginTransmission(address_);
    wire_->write(place);
    wire_->write(value);
    wire_->endTransmission();
  }
  // Up to three bytes, the highest first; 0 if nobody answers.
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
  uint8_t address_ = 0;
  uint32_t id_ = 0;
  uint8_t settings_ = 0;
  double fine_ = 0;
  float offset_ = 0;
  uint16_t t1_ = 0, p1_ = 0;
  int t2_ = 0, t3_ = 0, p_[8], h1_ = 0, h2_ = 0, h3_ = 0, h4_ = 0, h5_ = 0, h6_ = 0;
};
