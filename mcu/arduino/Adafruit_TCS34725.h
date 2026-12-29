// SPDX-License-Identifier: GPL-3.0-or-later
// The colour of what is in front of a TCS34725, over I2C.
#include <__chip.h>

#define TCS34725_ADDRESS 0x29
#define TCS34725_INTEGRATIONTIME_2_4MS 0xFF
#define TCS34725_INTEGRATIONTIME_24MS 0xF6
#define TCS34725_INTEGRATIONTIME_50MS 0xEB
#define TCS34725_INTEGRATIONTIME_60MS 0xE7
#define TCS34725_INTEGRATIONTIME_101MS 0xD6
#define TCS34725_INTEGRATIONTIME_120MS 0xCE
#define TCS34725_INTEGRATIONTIME_154MS 0xC0
#define TCS34725_INTEGRATIONTIME_180MS 0xB5
#define TCS34725_INTEGRATIONTIME_199MS 0xAD
#define TCS34725_INTEGRATIONTIME_240MS 0x9C
#define TCS34725_INTEGRATIONTIME_300MS 0x83
#define TCS34725_INTEGRATIONTIME_360MS 0x6A
#define TCS34725_INTEGRATIONTIME_401MS 0x59
#define TCS34725_INTEGRATIONTIME_420MS 0x51
#define TCS34725_INTEGRATIONTIME_480MS 0x38
#define TCS34725_INTEGRATIONTIME_499MS 0x30
#define TCS34725_INTEGRATIONTIME_540MS 0x1F
#define TCS34725_INTEGRATIONTIME_600MS 0x06
#define TCS34725_INTEGRATIONTIME_614MS 0x00
#define TCS34725_GAIN_1X 0
#define TCS34725_GAIN_4X 1
#define TCS34725_GAIN_16X 2
#define TCS34725_GAIN_60X 3

typedef uint8_t tcs34725Gain_t;

class Adafruit_TCS34725 {
public:
  Adafruit_TCS34725(uint8_t time = TCS34725_INTEGRATIONTIME_2_4MS, uint8_t gain = TCS34725_GAIN_1X) : time_(time), gain_(gain) { }
  bool begin(uint8_t address = TCS34725_ADDRESS, TwoWire *wire = &Wire) {
    if (!chip_.begin(address, wire)) return false;
    uint8_t id = chip_.read(0x92);
    if (id != 0x44 && id != 0x4D && id != 0x10) return false;
    begun_ = true;
    setIntegrationTime(time_);
    setGain(gain_);
    enable();
    return true;
  }
  void setIntegrationTime(uint8_t time) {
    time_ = time;
    if (begun_) chip_.write(0x81, time);
  }
  void setGain(uint8_t gain) {
    gain_ = gain;
    if (begun_) chip_.write(0x8F, gain);
  }
  void enable() {
    chip_.write(0x80, 0x01);
    delay(3);
    chip_.write(0x80, 0x03);
    delay(wait());
  }
  void disable() { chip_.write(0x80, 0x00); }

  void getRawData(uint16_t *r, uint16_t *g, uint16_t *b, uint16_t *c) {
    *c = chip_.read16low(0x94);
    *r = chip_.read16low(0x96);
    *g = chip_.read16low(0x98);
    *b = chip_.read16low(0x9A);
    delay(wait());
  }
  void getRawDataOneShot(uint16_t *r, uint16_t *g, uint16_t *b, uint16_t *c) {
    enable();
    getRawData(r, g, b, c);
    disable();
  }
  void getRGB(float *r, float *g, float *b) { // parts of all light, 0 to 255
    uint16_t red, green, blue, clear;
    getRawData(&red, &green, &blue, &clear);
    *r = clear ? (float)red / clear * 255.0 : 0;
    *g = clear ? (float)green / clear * 255.0 : 0;
    *b = clear ? (float)blue / clear * 255.0 : 0;
  }
  uint16_t calculateColorTemperature(uint16_t r, uint16_t g, uint16_t b) {
    if (r == 0 && g == 0 && b == 0) return 0;
    double x = -0.14282 * r + 1.54924 * g - 0.95641 * b, y = -0.32466 * r + 1.57837 * g - 0.73191 * b, z = -0.68202 * r + 0.77073 * g + 0.56332 * b;
    double xc = x / (x + y + z), yc = y / (x + y + z), n = (xc - 0.3320) / (0.1858 - yc);
    return (uint16_t)(449.0 * n * n * n + 3525.0 * n * n + 6823.3 * n + 5520.33);
  }
  uint16_t calculateColorTemperature_dn40(uint16_t r, uint16_t g, uint16_t b, uint16_t c) {
    if (c == 0) return 0;
    double infrared = r + g + b > c ? (r + g + b - c) / 2.0 : 0;
    double red = r - infrared, blue = b - infrared;
    return red == 0 ? 0 : (uint16_t)(3810 * blue / red + 1391);
  }
  uint16_t calculateLux(uint16_t r, uint16_t g, uint16_t b) {
    double lux = -0.32466 * r + 1.57837 * g - 0.73191 * b;
    return lux > 0 ? (uint16_t)lux : 0;
  }
  void setInterrupt(bool on) { chip_.write(0x80, on ? 0x13 : 0x03); }
  void clearInterrupt() { }

private:
  int wait() { return (256 - time_) * 12 / 5 + 1; }
  __Chip chip_;
  uint8_t time_, gain_;
  bool begun_ = false;
};
