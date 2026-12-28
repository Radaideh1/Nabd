// SPDX-License-Identifier: GPL-3.0-or-later
// Temperature and humidity from an SHT31, over I2C.
#include <Wire.h>

#define SHT31_DEFAULT_ADDR 0x44

class Adafruit_SHT31 {
public:
  Adafruit_SHT31(TwoWire *wire = &Wire) : wire_(wire) { }

  bool begin(uint8_t address = SHT31_DEFAULT_ADDR) {
    address_ = address;
    wire_->begin();
    if (!command(0x30A2)) return false;
    delay(10);
    return true;
  }
  void reset() {
    command(0x30A2);
    delay(10);
  }
  uint16_t readStatus() {
    command(0xF32D);
    if (wire_->requestFrom(address_, 3) != 3) return 0xFFFF;
    uint16_t value = wire_->read() << 8;
    return value | wire_->read();
  }
  void heater(bool on) { command(on ? 0x306D : 0x3066); }
  bool isHeaterEnabled() { return readStatus() & 0x2000; }

  float readTemperature() { return measure() ? temperature_ : NAN; }
  float readHumidity() { return measure() ? humidity_ : NAN; }
  bool readBoth(float *temperature, float *humidity) {
    bool good = measure();
    *temperature = good ? temperature_ : NAN;
    *humidity = good ? humidity_ : NAN;
    return good;
  }

private:
  bool command(uint16_t value) {
    wire_->beginTransmission(address_);
    wire_->write(value >> 8);
    wire_->write(value & 0xFF);
    return wire_->endTransmission() == 0;
  }
  static uint8_t crc8(const uint8_t *values, int count) {
    uint8_t crc = 0xFF;
    for (int i = 0; i < count; i++) {
      crc ^= values[i];
      for (int k = 0; k < 8; k++) crc = crc & 0x80 ? crc << 1 ^ 0x31 : crc << 1;
    }
    return crc;
  }
  bool measure() {
    if (!command(0x2400)) return false;
    delay(20);
    uint8_t data[6];
    if (wire_->requestFrom(address_, 6) != 6) return false;
    wire_->readBytes(data, 6);
    if (crc8(data, 2) != data[2] || crc8(data + 3, 2) != data[5]) return false;
    temperature_ = -45 + 175 * (data[0] * 256 + data[1]) / 65535.0f;
    humidity_ = 100 * (data[3] * 256 + data[4]) / 65535.0f;
    return true;
  }
  TwoWire *wire_;
  uint8_t address_ = SHT31_DEFAULT_ADDR;
  float temperature_ = 0, humidity_ = 0;
};
