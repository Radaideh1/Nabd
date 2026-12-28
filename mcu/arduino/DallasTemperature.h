// SPDX-License-Identifier: GPL-3.0-or-later
// Thermometers DS18B20 on a 1-Wire bus.
#include <OneWire.h>

typedef uint8_t DeviceAddress[8];

#define DEVICE_DISCONNECTED_C -127
#define DEVICE_DISCONNECTED_F -196.6

class DallasTemperature {
public:
  DallasTemperature(OneWire *wire) : wire_(wire) { }

  void begin() {
    count_ = 0;
    uint8_t address[8];
    wire_->reset_search();
    while (count_ < 100 && wire_->search(address))
      if (validAddress(address)) count_++;
  }
  uint8_t getDeviceCount() { return count_; }
  uint8_t getDS18Count() { return count_; }
  bool validAddress(const uint8_t *address) { return OneWire::crc8(address, 7) == address[7]; }
  bool isConnected(const uint8_t *address) {
    uint8_t pad[9];
    return readScratchPad(address, pad);
  }
  bool getAddress(uint8_t *address, uint8_t index) {
    wire_->reset_search();
    for (int i = 0; i <= index; i++)
      if (!wire_->search(address)) return false;
    return validAddress(address);
  }

  void requestTemperatures() {
    wire_->reset();
    wire_->skip();
    wire_->write(0x44);
    if (waits_) delay(millisToWaitForConversion(bits_));
  }
  bool requestTemperaturesByAddress(const uint8_t *address) {
    if (!wire_->reset()) return false;
    wire_->select(address);
    wire_->write(0x44);
    if (waits_) delay(millisToWaitForConversion(bits_));
    return true;
  }
  bool requestTemperaturesByIndex(uint8_t index) {
    uint8_t address[8];
    return getAddress(address, index) && requestTemperaturesByAddress(address);
  }
  bool isConversionComplete() { return wire_->read_bit() == 1; }
  int millisToWaitForConversion(uint8_t bits) { return bits == 9 ? 94 : bits == 10 ? 188 : bits == 11 ? 375 : 750; }
  void setWaitForConversion(bool waits) { waits_ = waits; }
  bool getWaitForConversion() { return waits_; }

  float getTempC(const uint8_t *address) {
    uint8_t pad[9];
    if (!readScratchPad(address, pad)) return DEVICE_DISCONNECTED_C;
    int16_t raw = pad[1] << 8 | pad[0];
    return raw / 16.0f;
  }
  float getTempF(const uint8_t *address) { return toFahrenheit(getTempC(address)); }
  float getTempCByIndex(uint8_t index) {
    uint8_t address[8];
    return getAddress(address, index) ? getTempC(address) : DEVICE_DISCONNECTED_C;
  }
  float getTempFByIndex(uint8_t index) { return toFahrenheit(getTempCByIndex(index)); }
  static float toFahrenheit(float c) { return c * 1.8f + 32; }
  static float toCelsius(float f) { return (f - 32) / 1.8f; }

  // 9 to 12 bits: fewer are faster.
  void setResolution(uint8_t bits) {
    bits_ = constrain(bits, 9, 12);
    wire_->reset();
    wire_->skip();
    writeSettings();
  }
  bool setResolution(const uint8_t *address, uint8_t bits) {
    bits_ = constrain(bits, 9, 12);
    if (!wire_->reset()) return false;
    wire_->select(address);
    writeSettings();
    return true;
  }
  uint8_t getResolution() { return bits_; }
  uint8_t getResolution(const uint8_t *address) {
    uint8_t pad[9];
    return readScratchPad(address, pad) ? 9 + (pad[4] >> 5 & 3) : 0;
  }

  bool readScratchPad(const uint8_t *address, uint8_t *pad) {
    if (!wire_->reset()) return false;
    wire_->select(address);
    wire_->write(0xBE);
    for (int i = 0; i < 9; i++) pad[i] = wire_->read();
    return OneWire::crc8(pad, 8) == pad[8];
  }

private:
  void writeSettings() {
    wire_->write(0x4E);
    wire_->write(0x4B);
    wire_->write(0x46);
    wire_->write((bits_ - 9) << 5 | 0x1F);
  }
  OneWire *wire_;
  uint8_t count_ = 0, bits_ = 12;
  bool waits_ = true;
};
