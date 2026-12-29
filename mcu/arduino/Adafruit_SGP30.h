// SPDX-License-Identifier: GPL-3.0-or-later
// What evaporates in the air, from an SGP30 over I2C. Ask it once in a second.
#include <__commands.h>

#define SGP30_I2CADDR_DEFAULT 0x58

class Adafruit_SGP30 {
public:
  uint16_t TVOC = 0, eCO2 = 0, rawH2 = 0, rawEthanol = 0; // ppb, ppm
  uint16_t serialnumber[3];

  Adafruit_SGP30() { }
  bool begin(TwoWire *wire = &Wire, bool initSensor = true) {
    chip_.begin(SGP30_I2CADDR_DEFAULT, wire);
    uint16_t version[1];
    if (!chip_.ask(0x3682, 10, serialnumber, 3)) return false;
    if (!chip_.ask(0x202F, 10, version, 1) || (version[0] & 0xF0) != 0x20) return false;
    return !initSensor || IAQinit();
  }
  bool softReset() { return IAQinit(); }
  bool IAQinit() {
    bool good = chip_.send(0x2003);
    delay(10);
    return good;
  }
  bool IAQmeasure() {
    uint16_t values[2];
    if (!chip_.ask(0x2008, 12, values, 2)) return false;
    eCO2 = values[0];
    TVOC = values[1];
    return true;
  }
  bool IAQmeasureRaw() {
    uint16_t values[2];
    if (!chip_.ask(0x2050, 25, values, 2)) return false;
    rawH2 = values[0];
    rawEthanol = values[1];
    return true;
  }
  bool getIAQBaseline(uint16_t *eco2, uint16_t *tvoc) {
    uint16_t values[2];
    if (!chip_.ask(0x2015, 10, values, 2)) return false;
    *eco2 = values[0];
    *tvoc = values[1];
    return true;
  }
  bool setIAQBaseline(uint16_t eco2, uint16_t tvoc) {
    bool good = chip_.send(0x201E, tvoc, eco2);
    delay(10);
    return good;
  }
  bool setHumidity(uint32_t milligrams) { // in a cubic metre
    if (milligrams > 256000) return false;
    bool good = chip_.send(0x2061, (uint16_t)(milligrams * 256 / 1000));
    delay(10);
    return good;
  }

private:
  __Commands chip_;
};
