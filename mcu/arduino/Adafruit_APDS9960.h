// SPDX-License-Identifier: GPL-3.0-or-later
// Distance, colours and movements of a hand from an APDS-9960, over I2C.
#include <__chip.h>

#define APDS9960_ADDRESS 0x39
#define APDS9960_UP 0x01
#define APDS9960_DOWN 0x02
#define APDS9960_LEFT 0x03
#define APDS9960_RIGHT 0x04
#define APDS9960_AGAIN_1X 0
#define APDS9960_AGAIN_4X 1
#define APDS9960_AGAIN_16X 2
#define APDS9960_AGAIN_64X 3
#define APDS9960_PGAIN_1X 0
#define APDS9960_PGAIN_2X 1
#define APDS9960_PGAIN_4X 2
#define APDS9960_PGAIN_8X 3

typedef uint8_t apds9960AGain_t;
typedef uint8_t apds9960PGain_t;

class Adafruit_APDS9960 {
public:
  Adafruit_APDS9960() { }
  bool begin(uint16_t milliseconds = 10, uint8_t gain = APDS9960_AGAIN_4X, uint8_t address = APDS9960_ADDRESS, TwoWire *wire = &Wire) {
    if (!chip_.begin(address, wire) || chip_.read(0x92) != 0xAB) return false;
    setADCIntegrationTime(milliseconds);
    chip_.write(0x8F, gain | APDS9960_PGAIN_4X << 2);
    on_ = 0;
    enable();
    delay(10);
    chip_.write(0xA2, 0x40); // four sets of values before it tells
    chip_.write(0xA0, 50);
    chip_.write(0xA6, 0xC9);
    chip_.write(0xA3, 0x41);
    return true;
  }
  void enable(bool on = true) { change(1, on); }
  void enableColor(bool on = true) { change(2, on); }
  void enableProximity(bool on = true) { change(4, on); }
  void enableGesture(bool on = true) {
    if (!on) chip_.write(0xAB, 0);
    change(0x40, on);
  }
  void setADCIntegrationTime(uint16_t milliseconds) { chip_.write(0x81, 256 - constrain((int)(milliseconds / 2.4), 1, 256)); }
  void setADCGain(uint8_t gain) { chip_.write(0x8F, (chip_.read(0x8F) & ~3) | gain); }
  void setProxGain(uint8_t gain) { chip_.write(0x8F, (chip_.read(0x8F) & ~0xC) | gain << 2); }

  uint8_t readProximity() { return chip_.read(0x9C); } // 255 is near
  bool colorDataReady() { return chip_.read(0x93) & 1; }
  void getColorData(uint16_t *r, uint16_t *g, uint16_t *b, uint16_t *c) {
    *c = chip_.read16low(0x94);
    *r = chip_.read16low(0x96);
    *g = chip_.read16low(0x98);
    *b = chip_.read16low(0x9A);
  }
  uint16_t calculateLux(uint16_t r, uint16_t g, uint16_t b) {
    double lux = -0.32466 * r + 1.57837 * g - 0.73191 * b;
    return lux > 0 ? (uint16_t)lux : 0;
  }

  bool gestureValid() { return chip_.read(0xAF) & 1; }
  uint8_t readGesture() { // waits as long as a hand is there and has not moved
    uint8_t up = 0, down = 0, left = 0, right = 0;
    unsigned long last = millis();
    while (true) {
      uint8_t gesture = 0;
      if (!gestureValid()) return 0;
      delay(30);
      uint8_t count = chip_.read(0xAE), sets[128];
      if (count > 32) count = 32;
      chip_.read(0xFC, sets, max(count, 4)); // leaves some, so that more of a movement is seen
      int vertical = sets[0] - sets[1], sideways = sets[2] - sets[3];
      if (abs(vertical) > 13) {
        if (vertical < 0) {
          if (down > 0) gesture = APDS9960_UP;
          else up++;
        } else {
          if (up > 0) gesture = APDS9960_DOWN;
          else down++;
        }
      }
      if (abs(sideways) > 13) {
        if (sideways < 0) {
          if (right > 0) gesture = APDS9960_LEFT;
          else left++;
        } else {
          if (left > 0) gesture = APDS9960_RIGHT;
          else right++;
        }
      }
      if (abs(vertical) > 13 || abs(sideways) > 13) last = millis();
      if (gesture || millis() - last > 300) return gesture;
    }
  }

private:
  void change(uint8_t what, bool on) {
    on_ = on ? on_ | what : on_ & ~what;
    chip_.write(0x80, on_);
  }
  __Chip chip_;
  uint8_t on_ = 0;
};
