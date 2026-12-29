// SPDX-License-Identifier: GPL-3.0-or-later
// The light from a VEML7700 in lux, over I2C.
#include <__chip.h>

#define VEML7700_I2CADDR_DEFAULT 0x10
#define VEML7700_GAIN_1 0x00
#define VEML7700_GAIN_2 0x01
#define VEML7700_GAIN_1_8 0x02
#define VEML7700_GAIN_1_4 0x03
#define VEML7700_IT_100MS 0x00
#define VEML7700_IT_200MS 0x01
#define VEML7700_IT_400MS 0x02
#define VEML7700_IT_800MS 0x03
#define VEML7700_IT_50MS 0x08
#define VEML7700_IT_25MS 0x0C

enum luxMethod { VEML_LUX_NORMAL, VEML_LUX_CORRECTED, VEML_LUX_AUTO, VEML_LUX_NORMAL_NOWAIT, VEML_LUX_CORRECTED_NOWAIT };

class Adafruit_VEML7700 {
public:
  Adafruit_VEML7700() { }
  bool begin(TwoWire *wire = &Wire) {
    if (!chip_.begin(VEML7700_I2CADDR_DEFAULT, wire)) return false;
    settings_ = 1;
    setGain(VEML7700_GAIN_1_8);
    setIntegrationTime(VEML7700_IT_100MS);
    chip_.write16low(0x03, 0);
    enable(true);
    return true;
  }
  void enable(bool on) {
    settings_ = on ? settings_ & ~1 : settings_ | 1;
    store();
    if (on) delay(5);
  }
  bool enabled() { return !(settings_ & 1); }
  void setGain(uint8_t gain) {
    settings_ = (settings_ & ~0x1800) | gain << 11;
    store();
  }
  uint8_t getGain() { return settings_ >> 11 & 3; }
  float getGainValue() {
    uint8_t gain = getGain();
    return gain == VEML7700_GAIN_1 ? 1 : gain == VEML7700_GAIN_2 ? 2 : gain == VEML7700_GAIN_1_4 ? 0.25 : 0.125;
  }
  void setIntegrationTime(uint8_t time, bool wait = true) {
    settings_ = (settings_ & ~0x03C0) | time << 6;
    store();
  }
  uint8_t getIntegrationTime() { return settings_ >> 6 & 0xF; }
  int getIntegrationTimeValue() {
    uint8_t time = getIntegrationTime();
    return time == VEML7700_IT_25MS ? 25 : time == VEML7700_IT_50MS ? 50 : 100 << time;
  }

  uint16_t readALS(bool wait = false) {
    if (wait) pause();
    return chip_.read16low(0x04);
  }
  uint16_t readWhite(bool wait = false) {
    if (wait) pause();
    return chip_.read16low(0x05);
  }
  float getResolution() { return 0.0036 * (800.0 / getIntegrationTimeValue()) * (2.0 / getGainValue()); }
  float computeLux(uint16_t raw, bool corrected = false) {
    double lux = getResolution() * raw;
    if (corrected) lux = (((6.0135e-13 * lux - 9.3924e-9) * lux + 8.1488e-5) * lux + 1.0023) * lux;
    return lux;
  }
  // In strong light the sensor counts too little. The corrected ways repair that.
  float readLux(int method = VEML_LUX_NORMAL) {
    if (method == VEML_LUX_AUTO) return automatic();
    bool wait = method == VEML_LUX_NORMAL || method == VEML_LUX_CORRECTED;
    return computeLux(readALS(wait), method == VEML_LUX_CORRECTED || method == VEML_LUX_CORRECTED_NOWAIT);
  }

private:
  void store() {
    chip_.write16low(0x00, settings_);
    changed_ = millis();
  }
  void pause() { // until a value with these settings is there
    long left = 2 * getIntegrationTimeValue() - (long)(millis() - changed_);
    if (left > 0) delay(left);
  }
  float automatic() {
    const uint8_t gains[4] = {VEML7700_GAIN_1_8, VEML7700_GAIN_1_4, VEML7700_GAIN_1, VEML7700_GAIN_2};
    const uint8_t times[6] = {VEML7700_IT_25MS, VEML7700_IT_50MS, VEML7700_IT_100MS, VEML7700_IT_200MS, VEML7700_IT_400MS, VEML7700_IT_800MS};
    int gain = 0, time = 2;
    bool corrected = false;
    setGain(gains[gain]);
    setIntegrationTime(times[time]);
    uint16_t raw = readALS(true);
    if (raw <= 100) {
      while (raw <= 100 && !(gain == 3 && time == 5)) {
        if (gain < 3) setGain(gains[++gain]);
        else setIntegrationTime(times[++time]);
        raw = readALS(true);
      }
    } else {
      corrected = true;
      while (raw > 10000 && time > 0) {
        setIntegrationTime(times[--time]);
        raw = readALS(true);
      }
    }
    return computeLux(raw, corrected);
  }
  __Chip chip_;
  uint16_t settings_ = 1;
  unsigned long changed_ = 0;
};
