// SPDX-License-Identifier: GPL-3.0-or-later
// Temperature and humidity from an AHT10 or AHT20, over I2C.
#include <Wire.h>
#include <Adafruit_Sensor.h>

#define AHTX0_I2CADDR_DEFAULT 0x38

class Adafruit_AHTX0 {
public:
  Adafruit_AHTX0() { }

  bool begin(TwoWire *wire = &Wire, int32_t sensor = 0, uint8_t address = AHTX0_I2CADDR_DEFAULT) {
    wire_ = wire;
    address_ = address;
    wire_->begin();
    delay(20);
    if (!command(0xBE, 0x08, 0x00)) return false;
    while (getStatus() & 0x80) delay(10);
    return getStatus() & 0x08;
  }
  uint8_t getStatus() {
    if (wire_->requestFrom(address_, 1) != 1) return 0xFF;
    return wire_->read();
  }
  bool getEvent(sensors_event_t *humidity, sensors_event_t *temperature) {
    if (!command(0xAC, 0x33, 0x00)) return false;
    for (int i = 0; i < 50 && (getStatus() & 0x80); i++) delay(10);
    uint8_t data[6];
    if (wire_->requestFrom(address_, 6) != 6) return false;
    wire_->readBytes(data, 6);
    uint32_t h = (uint32_t)data[1] << 12 | (uint32_t)data[2] << 4 | data[3] >> 4;
    uint32_t t = (uint32_t)(data[3] & 0x0F) << 16 | (uint32_t)data[4] << 8 | data[5];
    if (humidity) {
      humidity->relative_humidity = h * 100.0f / 1048576;
      humidity->timestamp = millis();
    }
    if (temperature) {
      temperature->temperature = t * 200.0f / 1048576 - 50;
      temperature->timestamp = millis();
    }
    return true;
  }

private:
  bool command(uint8_t a, uint8_t b, uint8_t c) {
    wire_->beginTransmission(address_);
    wire_->write(a);
    wire_->write(b);
    wire_->write(c);
    return wire_->endTransmission() == 0;
  }
  TwoWire *wire_;
  uint8_t address_ = 0;
};
