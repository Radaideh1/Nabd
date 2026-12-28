// SPDX-License-Identifier: GPL-3.0-or-later
// The RGB LED on a board. Longer strips are not in the simulator yet.

#define NEO_RGB 0x06
#define NEO_GRB 0x52
#define NEO_KHZ800 0x0000
#define NEO_KHZ400 0x0100

class Adafruit_NeoPixel {
public:
  Adafruit_NeoPixel(uint16_t count, int16_t pin, uint16_t type = NEO_GRB + NEO_KHZ800) : count_(count), pin_(pin) { }

  void begin() { }
  void show() {
    uint32_t c = dim(color_);
    rgbLedWrite(pin_, c >> 16 & 0xFF, c >> 8 & 0xFF, c & 0xFF);
  }
  void clear() { color_ = 0; }
  void fill(uint32_t color = 0, uint16_t first = 0, uint16_t count = 0) {
    if (first == 0) color_ = color;
  }
  void setPixelColor(uint16_t number, uint32_t color) {
    if (number == 0) color_ = color;
  }
  void setPixelColor(uint16_t number, uint8_t red, uint8_t green, uint8_t blue) { setPixelColor(number, Color(red, green, blue)); }
  uint32_t getPixelColor(uint16_t number) { return number == 0 ? color_ : 0; }
  void setBrightness(uint8_t brightness) { brightness_ = brightness; }
  uint8_t getBrightness() { return brightness_; }
  uint16_t numPixels() { return count_; }

  static uint32_t Color(uint8_t red, uint8_t green, uint8_t blue) { return (uint32_t)red << 16 | (uint32_t)green << 8 | blue; }
  // The color circle in 65536 steps.
  static uint32_t ColorHSV(uint16_t hue, uint8_t saturation = 255, uint8_t value = 255) {
    int step = ((uint32_t)hue * 1530 + 32768) / 65536;
    int part = step % 255, r = 0, g = 0, b = 0;
    switch (step / 255) {
    case 0: case 6: r = 255; g = part; break;
    case 1: r = 255 - part; g = 255; break;
    case 2: g = 255; b = part; break;
    case 3: g = 255 - part; b = 255; break;
    case 4: r = part; b = 255; break;
    default: r = 255; b = 255 - part; break;
    }
    r = (255 - (255 - r) * saturation / 255) * value / 255;
    g = (255 - (255 - g) * saturation / 255) * value / 255;
    b = (255 - (255 - b) * saturation / 255) * value / 255;
    return Color(r, g, b);
  }

private:
  uint32_t dim(uint32_t color) { return Color((color >> 16 & 0xFF) * brightness_ / 255, (color >> 8 & 0xFF) * brightness_ / 255, (color & 0xFF) * brightness_ / 255); }
  uint16_t count_;
  int16_t pin_;
  uint32_t color_ = 0;
  uint8_t brightness_ = 255;
};
