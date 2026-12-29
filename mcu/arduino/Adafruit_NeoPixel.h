// SPDX-License-Identifier: GPL-3.0-or-later
// LEDs with a chip inside (WS2812B): strips, rings, and the RGB LED on a board.

// Which colour goes first. Two bits for the place of each: white, red, green, blue.
// Without white its place is that of red.
#define NEO_RGB 0x06
#define NEO_RBG 0x09
#define NEO_GRB 0x52
#define NEO_GBR 0xA1
#define NEO_BRG 0x58
#define NEO_BGR 0xA4
#define NEO_RGBW 0xC6
#define NEO_GRBW 0xD2
#define NEO_KHZ800 0x0000
#define NEO_KHZ400 0x0100

typedef uint16_t neoPixelType;

class Adafruit_NeoPixel {
public:
  Adafruit_NeoPixel(uint16_t count = 0, int16_t pin = 6, uint16_t type = NEO_GRB + NEO_KHZ800) : pin_(pin) {
    updateType(type);
    updateLength(count);
  }

  void begin() {
    if (pin_ >= 0) {
      pinMode(pin_, OUTPUT);
      digitalWrite(pin_, LOW);
    }
  }
  void setPin(int16_t pin) {
    pin_ = pin;
    begin();
  }
  int16_t getPin() { return pin_; }
  void updateType(uint16_t type) {
    white_ = type >> 6 & 3;
    red_ = type >> 4 & 3;
    green_ = type >> 2 & 3;
    blue_ = type & 3;
  }
  // All of them are dark after that.
  void updateLength(uint16_t count) {
    delete[] colors_;
    delete[] bytes_;
    count_ = count;
    colors_ = new uint32_t[count + 1];
    bytes_ = new uint8_t[4 * count + 1];
    clear();
  }

  // Sends the colours. Until then nothing can be seen.
  void show() {
    int each = white_ == red_ ? 3 : 4;
    uint8_t *to = bytes_;
    for (int i = 0; i < count_; i++) {
      uint32_t c = colors_[i];
      if (brightness_ != 255) c = dim(c);
      if (each == 4) to[white_] = c >> 24;
      to[red_] = c >> 16;
      to[green_] = c >> 8;
      to[blue_] = c;
      to += each;
    }
    if (pin_ >= 0) __lights(pin_, bytes_, count_ * each);
  }
  bool canShow() { return true; }
  void clear() { memset(colors_, 0, 4 * count_); }
  void fill(uint32_t color = 0, uint16_t first = 0, uint16_t count = 0) {
    int end = count == 0 ? count_ : min(first + count, (int)count_);
    for (int i = first; i < end; i++) colors_[i] = color;
  }
  void setPixelColor(uint16_t number, uint32_t color) {
    if (number < count_) colors_[number] = color;
  }
  void setPixelColor(uint16_t number, uint8_t red, uint8_t green, uint8_t blue) { setPixelColor(number, Color(red, green, blue)); }
  void setPixelColor(uint16_t number, uint8_t red, uint8_t green, uint8_t blue, uint8_t white) { setPixelColor(number, Color(red, green, blue, white)); }
  uint32_t getPixelColor(uint16_t number) { return number < count_ ? colors_[number] : 0; }
  void setBrightness(uint8_t brightness) { brightness_ = brightness; }
  uint8_t getBrightness() { return brightness_; }
  uint16_t numPixels() { return count_; }
  // The whole circle of colours along the strip.
  void rainbow(uint16_t first = 0, int8_t turns = 1, uint8_t saturation = 255, uint8_t value = 255, bool gammify = true) {
    for (int i = 0; i < count_; i++) {
      uint32_t c = ColorHSV(first + (i * turns * 65536) / count_, saturation, value);
      colors_[i] = gammify ? gamma32(c) : c;
    }
  }

  static uint32_t Color(uint8_t red, uint8_t green, uint8_t blue) { return (uint32_t)red << 16 | (uint32_t)green << 8 | blue; }
  static uint32_t Color(uint8_t red, uint8_t green, uint8_t blue, uint8_t white) { return (uint32_t)white << 24 | (uint32_t)red << 16 | (uint32_t)green << 8 | blue; }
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
  // Steps that look even to the eye.
  static uint8_t gamma8(uint8_t value) { return pow(value / 255.0, 2.6) * 255 + 0.5; }
  static uint32_t gamma32(uint32_t color) { return Color(gamma8(color >> 16), gamma8(color >> 8), gamma8(color), gamma8(color >> 24)); }
  static uint8_t sine8(uint8_t angle) { return sin(angle * TWO_PI / 256) * 127.5 + 128; }

private:
  uint32_t dim(uint32_t c) { return Color((c >> 16 & 0xFF) * brightness_ / 255, (c >> 8 & 0xFF) * brightness_ / 255, (c & 0xFF) * brightness_ / 255, (c >> 24) * brightness_ / 255); }
  uint16_t count_ = 0;
  int16_t pin_;
  uint8_t white_, red_, green_, blue_, brightness_ = 255;
  uint32_t *colors_ = nullptr;
  uint8_t *bytes_ = nullptr;
};
