// SPDX-License-Identifier: GPL-3.0-or-later
// The light from a TSL2561 in lux, over I2C.
#include <__chip.h>
#include <Adafruit_Sensor.h>

#define TSL2561_ADDR_LOW 0x29
#define TSL2561_ADDR_FLOAT 0x39
#define TSL2561_ADDR_HIGH 0x49
#define TSL2561_INTEGRATIONTIME_13MS 0
#define TSL2561_INTEGRATIONTIME_101MS 1
#define TSL2561_INTEGRATIONTIME_402MS 2
#define TSL2561_GAIN_1X 0x00
#define TSL2561_GAIN_16X 0x10

typedef uint8_t tsl2561IntegrationTime_t;
typedef uint8_t tsl2561Gain_t;

class Adafruit_TSL2561_Unified {
public:
  Adafruit_TSL2561_Unified(uint8_t address, int32_t id = -1) : address_(address), id_(id) { }
  bool begin(TwoWire *wire = &Wire) {
    if (!chip_.begin(address_, wire) || (chip_.read(0x8A) & 0x05)) return false;
    begun_ = true;
    set();
    return true;
  }
  void enableAutoRange(bool on) { automatic_ = on; }
  void setIntegrationTime(uint8_t time) {
    time_ = time;
    set();
  }
  void setGain(uint8_t gain) {
    gain_ = gain;
    set();
  }

  void getLuminosity(uint16_t *broadband, uint16_t *infrared) {
    measure(broadband, infrared);
    if (!automatic_) return;
    for (int tries = 0; tries < 2; tries++) {
      if (*broadband < low() && gain_ == TSL2561_GAIN_1X) setGain(TSL2561_GAIN_16X);
      else if (*broadband > high() && gain_ == TSL2561_GAIN_16X) setGain(TSL2561_GAIN_1X);
      else return;
      measure(broadband, infrared);
      if (tries == 0 && *broadband > high()) continue;
      return;
    }
  }
  uint32_t calculateLux(uint16_t broadband, uint16_t infrared) {
    uint16_t most = time_ == 0 ? 4900 : time_ == 1 ? 37000 : 65000;
    if (broadband > most || infrared > most) return 65536; // too bright for these settings
    double scale = (time_ == 0 ? 322.0 / 11 : time_ == 1 ? 322.0 / 81 : 1) * (gain_ ? 1 : 16);
    double all = broadband * scale, red = infrared * scale, ratio = broadband ? red / all : 0;
    const float limits[7] = {0.125, 0.25, 0.375, 0.5, 0.61, 0.8, 1.3};
    const float plus[8] = {0.0304, 0.0325, 0.0351, 0.0381, 0.0224, 0.0128, 0.00146, 0};
    const float minus[8] = {0.0272, 0.0440, 0.0544, 0.0624, 0.0310, 0.0153, 0.00112, 0};
    int at = 0;
    while (at < 7 && ratio > limits[at]) at++;
    double lux = plus[at] * all - minus[at] * red;
    return lux < 0 ? 0 : (uint32_t)(lux + 0.5);
  }
  bool getEvent(sensors_event_t *event) {
    uint16_t broadband, infrared;
    getLuminosity(&broadband, &infrared);
    event->light = calculateLux(broadband, infrared);
    event->sensor_id = id_;
    event->timestamp = millis();
    return event->light < 65536;
  }

private:
  uint16_t low() { return time_ == 0 ? 100 : time_ == 1 ? 200 : 500; }
  uint16_t high() { return time_ == 0 ? 4850 : time_ == 1 ? 36000 : 63000; }
  void set() {
    if (begun_) chip_.write(0x81, time_ | gain_);
  }
  void measure(uint16_t *broadband, uint16_t *infrared) {
    chip_.write(0x80, 0x03);
    delay(time_ == 0 ? 15 : time_ == 1 ? 120 : 450);
    *broadband = chip_.read16low(0xAC);
    *infrared = chip_.read16low(0xAE);
    chip_.write(0x80, 0x00);
  }
  __Chip chip_;
  uint8_t address_;
  int32_t id_;
  uint8_t time_ = TSL2561_INTEGRATIONTIME_13MS, gain_ = TSL2561_GAIN_1X;
  bool automatic_ = false, begun_ = false;
};
