// SPDX-License-Identifier: GPL-3.0-or-later
// What evaporates in the air, from a CCS811 over I2C. Its pin WAK belongs to GND.
#include <__chip.h>

#define CCS811_ADDRESS 0x5A
#define CCS811_DRIVE_MODE_IDLE 0
#define CCS811_DRIVE_MODE_1SEC 1
#define CCS811_DRIVE_MODE_10SEC 2
#define CCS811_DRIVE_MODE_60SEC 3
#define CCS811_DRIVE_MODE_250MS 4

class Adafruit_CCS811 {
public:
  Adafruit_CCS811() { }
  bool begin(uint8_t address = CCS811_ADDRESS, TwoWire *wire = &Wire) {
    wire_ = wire;
    if (!chip_.begin(address, wire)) return false;
    SWReset();
    delay(100);
    if (chip_.read(0x20) != 0x81) return false;
    chip_.write(0xF4); // its program begins
    delay(100);
    uint8_t status = chip_.read(0x00);
    if ((status & 1) || !(status & 0x80)) return false;
    disableInterrupt();
    setDriveMode(CCS811_DRIVE_MODE_1SEC);
    return true;
  }
  void setDriveMode(uint8_t mode) { chip_.write(0x01, mode << 4); }
  void enableInterrupt() { }
  void disableInterrupt() { }
  bool available() { return chip_.read(0x00) & 8; }
  uint8_t readData() { // 0: all is well
    if (!available()) return 1;
    uint8_t data[8];
    if (!chip_.read(0x02, data, 8)) return 1;
    eCO2_ = data[0] << 8 | data[1];
    TVOC_ = data[2] << 8 | data[3];
    current_ = data[6] >> 2;
    raw_ = (data[6] & 3) << 8 | data[7];
    return data[4] & 1 ? data[5] : 0;
  }
  uint16_t geteCO2() { return eCO2_; }
  uint16_t getTVOC() { return TVOC_; }
  uint16_t getCurrentSelected() { return current_; }
  uint16_t getRawADCreading() { return raw_; }
  uint16_t getBaseline() { return chip_.read16(0x11); }
  void setBaseline(uint16_t baseline) { chip_.write16(0x11, baseline); }
  void setEnvironmentalData(float humidity, float temperature) {
    uint16_t h = humidity * 512, t = (temperature + 25) * 512;
    wire_->beginTransmission(chip_.address());
    wire_->write(0x05);
    wire_->write(h >> 8);
    wire_->write(h & 0xFF);
    wire_->write(t >> 8);
    wire_->write(t & 0xFF);
    wire_->endTransmission();
  }
  void SWReset() {
    const uint8_t secret[5] = {0xFF, 0x11, 0xE5, 0x72, 0x8A};
    wire_->beginTransmission(chip_.address());
    wire_->write(secret, 5);
    wire_->endTransmission();
  }
  bool checkError() { return chip_.read(0x00) & 1; }

private:
  __Chip chip_;
  TwoWire *wire_ = &Wire;
  uint16_t eCO2_ = 0, TVOC_ = 0, raw_ = 0;
  uint8_t current_ = 0;
};
