// SPDX-License-Identifier: GPL-3.0-or-later
// For displays with one colour: all is drawn into a memory of the program first,
// where a byte holds eight dots above each other. 0 is dark, 1 is lit, 2 turns it.
#include <Adafruit_GFX.h>

class __Mono : public Adafruit_GFX {
public:
  void clearDisplay() { memset(buffer_, 0, sizeof(buffer_)); }
  void drawPixel(int16_t x, int16_t y, uint16_t color) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
    if (rotation_ != 0) {
      int other = x;
      if (rotation_ == 1) x = WIDTH - 1 - y, y = other;
      else if (rotation_ == 2) x = WIDTH - 1 - x, y = HEIGHT - 1 - y;
      else x = y, y = HEIGHT - 1 - other;
    }
    change_(x + (y >> 3) * WIDTH, 1 << (y & 7), color);
  }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) {
    if (rotation_ % 2) {
      for (int i = 0; i < w; i++) drawPixel(x + i, y, color);
      return;
    }
    int from = max(0, (int)x), to = min(width_, x + w);
    if (y < 0 || y >= height_) return;
    if (rotation_ == 2) {
      int end = WIDTH - from;
      from = WIDTH - to;
      to = end;
      y = HEIGHT - 1 - y;
    }
    int row = (y >> 3) * WIDTH, mask = 1 << (y & 7);
    for (int i = from; i < to; i++) change_(row + i, mask, color);
  }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) {
    if (rotation_ % 2) {
      for (int i = 0; i < h; i++) drawPixel(x, y + i, color);
      return;
    }
    int from = max(0, (int)y), to = min(height_, y + h);
    if (x < 0 || x >= width_ || from >= to) return;
    if (rotation_ == 2) {
      int end = HEIGHT - from;
      from = HEIGHT - to;
      to = end;
      x = WIDTH - 1 - x;
    }
    for (int page = from >> 3; page <= (to - 1) >> 3; page++) {
      int mask = 0xFF;
      if (page * 8 < from) mask &= 0xFF << (from - page * 8);
      if (page * 8 + 8 > to) mask &= 0xFF >> (page * 8 + 8 - to);
      change_(page * WIDTH + x, mask, color);
    }
  }
  bool getPixel(int16_t x, int16_t y) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return false;
    if (rotation_ != 0) {
      int other = x;
      if (rotation_ == 1) x = WIDTH - 1 - y, y = other;
      else if (rotation_ == 2) x = WIDTH - 1 - x, y = HEIGHT - 1 - y;
      else x = y, y = HEIGHT - 1 - other;
    }
    return buffer_[x + (y >> 3) * WIDTH] >> (y & 7) & 1;
  }
  uint8_t *getBuffer() { return buffer_; }

protected:
  void change_(int at, int mask, int color) {
    if (color == 0) buffer_[at] &= ~mask;
    else if (color == 2) buffer_[at] ^= mask;
    else buffer_[at] |= mask;
  }
  uint8_t buffer_[1024];
};
