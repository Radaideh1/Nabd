// SPDX-License-Identifier: GPL-3.0-or-later
// Twelve keys that feel a finger, from an MPR121 over I2C.
#include <__chip.h>

#define MPR121_I2CADDR_DEFAULT 0x5A
#define MPR121_TOUCH_THRESHOLD_DEFAULT 12
#define MPR121_RELEASE_THRESHOLD_DEFAULT 6

class Adafruit_MPR121 {
public:
  Adafruit_MPR121() { }
  bool begin(uint8_t address = MPR121_I2CADDR_DEFAULT, TwoWire *wire = &Wire, uint8_t touch = MPR121_TOUCH_THRESHOLD_DEFAULT, uint8_t release = MPR121_RELEASE_THRESHOLD_DEFAULT, bool autoconfig = false) {
    if (!chip_.begin(address, wire)) return false;
    writeRegister(0x80, 0x63);
    delay(1);
    writeRegister(0x5E, 0);
    if (chip_.read(0x5D) != 0x24) return false;
    setThresholds(touch, release);
    writeRegister(0x5B, 0);
    writeRegister(0x5C, 0x10);
    writeRegister(0x5D, 0x20);
    writeRegister(0x5E, 0x8F); // all twelve
    return true;
  }
  uint16_t touched() { return chip_.read16low(0x00) & 0x0FFF; } // a bit for each key
  uint16_t filteredData(uint8_t key) { return key > 12 ? 0 : chip_.read16low(0x04 + 2 * key); }
  uint16_t baselineData(uint8_t key) { return key > 12 ? 0 : chip_.read(0x1E + key) << 2; }
  uint8_t readRegister8(uint8_t place) { return chip_.read(place); }
  uint16_t readRegister16(uint8_t place) { return chip_.read16low(place); }
  void writeRegister(uint8_t place, uint8_t value) { // most of them only change while it stands still
    bool stops = place != 0x5E && !(place >= 0x73 && place <= 0x7A) && place != 0x80;
    uint8_t before = stops ? chip_.read(0x5E) : 0;
    if (stops && before) chip_.write(0x5E, 0);
    chip_.write(place, value);
    if (stops && before) chip_.write(0x5E, before);
  }
  void setThresholds(uint8_t touch, uint8_t release) {
    for (int i = 0; i < 12; i++) {
      writeRegister(0x41 + 2 * i, touch);
      writeRegister(0x42 + 2 * i, release);
    }
  }

private:
  __Chip chip_;
};
