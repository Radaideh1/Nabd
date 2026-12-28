// SPDX-License-Identifier: GPL-3.0-or-later
// Lines, shapes and letters for displays with dots.
#include <Print.h>

// Five columns for each letter from the space on; the lowest bit is at the top.
// The last two are the degree sign and a box for those that are missing.
const uint8_t __gfxLetters[] = {
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x5F, 0x00, 0x00, 0x00, 0x07, 0x00, 0x07, 0x00, 0x14, 0x7F, 0x14, 0x7F, 0x14,
  0x24, 0x2A, 0x7F, 0x2A, 0x12, 0x23, 0x13, 0x08, 0x64, 0x62, 0x36, 0x49, 0x55, 0x22, 0x50, 0x00, 0x04, 0x03, 0x00, 0x00,
  0x00, 0x1C, 0x22, 0x41, 0x00, 0x00, 0x41, 0x22, 0x1C, 0x00, 0x14, 0x08, 0x3E, 0x08, 0x14, 0x08, 0x08, 0x3E, 0x08, 0x08,
  0x00, 0x50, 0x30, 0x00, 0x00, 0x08, 0x08, 0x08, 0x08, 0x08, 0x00, 0x60, 0x60, 0x00, 0x00, 0x20, 0x10, 0x08, 0x04, 0x02,
  0x3E, 0x51, 0x49, 0x45, 0x3E, 0x00, 0x42, 0x7F, 0x40, 0x00, 0x42, 0x61, 0x51, 0x49, 0x46, 0x21, 0x41, 0x45, 0x4B, 0x31,
  0x18, 0x14, 0x12, 0x7F, 0x10, 0x27, 0x45, 0x45, 0x45, 0x39, 0x3C, 0x4A, 0x49, 0x49, 0x30, 0x01, 0x71, 0x09, 0x05, 0x03,
  0x36, 0x49, 0x49, 0x49, 0x36, 0x06, 0x49, 0x49, 0x29, 0x1E, 0x00, 0x36, 0x36, 0x00, 0x00, 0x00, 0x56, 0x36, 0x00, 0x00,
  0x08, 0x14, 0x22, 0x41, 0x00, 0x14, 0x14, 0x14, 0x14, 0x14, 0x00, 0x41, 0x22, 0x14, 0x08, 0x02, 0x01, 0x51, 0x09, 0x06,
  0x32, 0x49, 0x79, 0x41, 0x3E, 0x7E, 0x11, 0x11, 0x11, 0x7E, 0x7F, 0x49, 0x49, 0x49, 0x36, 0x3E, 0x41, 0x41, 0x41, 0x22,
  0x7F, 0x41, 0x41, 0x22, 0x1C, 0x7F, 0x49, 0x49, 0x49, 0x41, 0x7F, 0x09, 0x09, 0x09, 0x01, 0x3E, 0x41, 0x49, 0x49, 0x7A,
  0x7F, 0x08, 0x08, 0x08, 0x7F, 0x00, 0x41, 0x7F, 0x41, 0x00, 0x20, 0x40, 0x41, 0x3F, 0x01, 0x7F, 0x08, 0x14, 0x22, 0x41,
  0x7F, 0x40, 0x40, 0x40, 0x40, 0x7F, 0x02, 0x0C, 0x02, 0x7F, 0x7F, 0x04, 0x08, 0x10, 0x7F, 0x3E, 0x41, 0x41, 0x41, 0x3E,
  0x7F, 0x09, 0x09, 0x09, 0x06, 0x3E, 0x41, 0x51, 0x21, 0x5E, 0x7F, 0x09, 0x19, 0x29, 0x46, 0x46, 0x49, 0x49, 0x49, 0x31,
  0x01, 0x01, 0x7F, 0x01, 0x01, 0x3F, 0x40, 0x40, 0x40, 0x3F, 0x1F, 0x20, 0x40, 0x20, 0x1F, 0x3F, 0x40, 0x38, 0x40, 0x3F,
  0x63, 0x14, 0x08, 0x14, 0x63, 0x07, 0x08, 0x70, 0x08, 0x07, 0x61, 0x51, 0x49, 0x45, 0x43, 0x00, 0x7F, 0x41, 0x41, 0x00,
  0x02, 0x04, 0x08, 0x10, 0x20, 0x00, 0x41, 0x41, 0x7F, 0x00, 0x04, 0x02, 0x01, 0x02, 0x04, 0x40, 0x40, 0x40, 0x40, 0x40,
  0x00, 0x01, 0x02, 0x04, 0x00, 0x20, 0x54, 0x54, 0x54, 0x78, 0x7F, 0x48, 0x44, 0x44, 0x38, 0x38, 0x44, 0x44, 0x44, 0x20,
  0x38, 0x44, 0x44, 0x48, 0x7F, 0x38, 0x54, 0x54, 0x54, 0x18, 0x08, 0x7E, 0x09, 0x01, 0x02, 0x0C, 0x52, 0x52, 0x52, 0x3E,
  0x7F, 0x08, 0x04, 0x04, 0x78, 0x00, 0x44, 0x7D, 0x40, 0x00, 0x20, 0x40, 0x44, 0x3D, 0x00, 0x7F, 0x10, 0x28, 0x44, 0x00,
  0x00, 0x41, 0x7F, 0x40, 0x00, 0x7C, 0x04, 0x18, 0x04, 0x78, 0x7C, 0x08, 0x04, 0x04, 0x78, 0x38, 0x44, 0x44, 0x44, 0x38,
  0x7C, 0x14, 0x14, 0x14, 0x08, 0x08, 0x14, 0x14, 0x18, 0x7C, 0x7C, 0x08, 0x04, 0x04, 0x08, 0x48, 0x54, 0x54, 0x54, 0x20,
  0x04, 0x3F, 0x44, 0x40, 0x20, 0x3C, 0x40, 0x40, 0x20, 0x7C, 0x1C, 0x20, 0x40, 0x20, 0x1C, 0x3C, 0x40, 0x30, 0x40, 0x3C,
  0x44, 0x28, 0x10, 0x28, 0x44, 0x0C, 0x50, 0x50, 0x50, 0x3C, 0x44, 0x64, 0x54, 0x4C, 0x44, 0x00, 0x08, 0x36, 0x41, 0x00,
  0x00, 0x00, 0x7F, 0x00, 0x00, 0x00, 0x41, 0x36, 0x08, 0x00, 0x08, 0x04, 0x08, 0x10, 0x08, 0x06, 0x09, 0x09, 0x06, 0x00,
  0x7F, 0x41, 0x41, 0x41, 0x7F,
};

class Adafruit_GFX : public Print {
public:
  virtual void drawPixel(int16_t x, int16_t y, uint16_t color) { }
  virtual void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) {
    for (int i = 0; i < w; i++) drawPixel(x + i, y, color);
  }
  virtual void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) {
    for (int i = 0; i < h; i++) drawPixel(x, y + i, color);
  }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    for (int i = 0; i < w; i++) drawFastVLine(x + i, y, h, color);
  }
  void fillScreen(uint16_t color) { fillRect(0, 0, width_, height_, color); }
  void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    drawFastHLine(x, y, w, color);
    drawFastHLine(x, y + h - 1, w, color);
    drawFastVLine(x, y, h, color);
    drawFastVLine(x + w - 1, y, h, color);
  }

  void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
    int dx = abs(x1 - x0), dy = abs(y1 - y0);
    int stepX = x0 < x1 ? 1 : -1, stepY = y0 < y1 ? 1 : -1;
    int x = x0, y = y0, error = dx - dy;
    while (true) {
      drawPixel(x, y, color);
      if (x == x1 && y == y1) return;
      int twice = 2 * error;
      if (twice > -dy) error -= dy, x += stepX;
      if (twice < dx) error += dx, y += stepY;
    }
  }

  void drawCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color) { round_(x0, y0, x0, y0, r, color); }
  void fillCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color) {
    drawFastVLine(x0, y0 - r, 2 * r + 1, color);
    sides_(x0, y0, x0, r, 0, color);
  }
  void drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color) {
    r = min((int)r, min(w, h) / 2);
    drawFastHLine(x + r, y, w - 2 * r, color);
    drawFastHLine(x + r, y + h - 1, w - 2 * r, color);
    drawFastVLine(x, y + r, h - 2 * r, color);
    drawFastVLine(x + w - 1, y + r, h - 2 * r, color);
    round_(x + r, y + r, x + w - 1 - r, y + h - 1 - r, r, color);
  }
  void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color) {
    r = min((int)r, min(w, h) / 2);
    fillRect(x + r, y, w - 2 * r, h, color);
    sides_(x + r, y + r, x + w - 1 - r, r, h - 2 * r - 1, color);
  }

  void drawTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t color) {
    drawLine(x0, y0, x1, y1, color);
    drawLine(x1, y1, x2, y2, color);
    drawLine(x2, y2, x0, y0, color);
  }
  void fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t color) {
    int top = min(y0, min(y1, y2)), bottom = max(y0, max(y1, y2));
    for (int y = top; y <= bottom; y++) {
      left_ = 32767;
      right_ = -32768;
      edge_(x0, y0, x1, y1, y);
      edge_(x1, y1, x2, y2, y);
      edge_(x2, y2, x0, y0, y);
      if (left_ <= right_) drawFastHLine(left_, y, right_ - left_ + 1, color);
    }
  }

  // Pictures: eight dots in a byte, the highest bit is on the left.
  void drawBitmap(int16_t x, int16_t y, const uint8_t *bitmap, int16_t w, int16_t h, uint16_t color) {
    int bytes = (w + 7) / 8;
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++)
        if (bitmap[j * bytes + i / 8] & (0x80 >> (i & 7))) drawPixel(x + i, y + j, color);
  }
  void drawBitmap(int16_t x, int16_t y, const uint8_t *bitmap, int16_t w, int16_t h, uint16_t color, uint16_t background) {
    int bytes = (w + 7) / 8;
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++) drawPixel(x + i, y + j, bitmap[j * bytes + i / 8] & (0x80 >> (i & 7)) ? color : background);
  }
  void drawXBitmap(int16_t x, int16_t y, const uint8_t *bitmap, int16_t w, int16_t h, uint16_t color) { // the lowest bit is on the left
    int bytes = (w + 7) / 8;
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++)
        if (bitmap[j * bytes + i / 8] & (1 << (i & 7))) drawPixel(x + i, y + j, color);
  }

  void drawChar(int16_t x, int16_t y, unsigned char c, uint16_t color, uint16_t background, uint8_t size) { drawChar(x, y, c, color, background, size, size); }
  void drawChar(int16_t x, int16_t y, unsigned char c, uint16_t color, uint16_t background, uint8_t sizeX, uint8_t sizeY) {
    if (x >= width_ || y >= height_ || x + 6 * sizeX <= 0 || y + 8 * sizeY <= 0) return;
    int code = c;
    if (!cp437_ && code >= 176) code++; // as in the first version of this library
    int letter = code >= 32 && code < 127 ? code - 32 : code == 248 ? 95 : 96;
    for (int i = 0; i < 6; i++) {
      uint8_t dots = i < 5 ? __gfxLetters[letter * 5 + i] : 0;
      if (dots == 0 && background == color) continue;
      for (int j = 0; j < 8; j++) {
        bool on = dots >> j & 1;
        if (!on && background == color) continue;
        uint16_t now = on ? color : background;
        if (sizeX == 1 && sizeY == 1) drawPixel(x + i, y + j, now);
        else fillRect(x + i * sizeX, y + j * sizeY, sizeX, sizeY, now);
      }
    }
  }
  size_t write(uint8_t c) {
    if (c == '\n') {
      cursorX_ = 0;
      cursorY_ += sizeY_ * 8;
    } else if (c != '\r') {
      if (wrap_ && cursorX_ + sizeX_ * 6 > width_) {
        cursorX_ = 0;
        cursorY_ += sizeY_ * 8;
      }
      drawChar(cursorX_, cursorY_, c, textColor_, textBackground_, sizeX_, sizeY_);
      cursorX_ += sizeX_ * 6;
    }
    return 1;
  }

  void setCursor(int16_t x, int16_t y) {
    cursorX_ = x;
    cursorY_ = y;
  }
  int16_t getCursorX() { return cursorX_; }
  int16_t getCursorY() { return cursorY_; }
  void setTextColor(uint16_t color) { textColor_ = textBackground_ = color; } // the same: what is behind stays
  void setTextColor(uint16_t color, uint16_t background) {
    textColor_ = color;
    textBackground_ = background;
  }
  void setTextSize(uint8_t size) { setTextSize(size, size); }
  void setTextSize(uint8_t x, uint8_t y) {
    sizeX_ = x > 0 ? x : 1;
    sizeY_ = y > 0 ? y : 1;
  }
  void setTextWrap(bool on) { wrap_ = on; }
  void cp437(bool on = true) { cp437_ = on; }
  // How much room a text needs from this place on.
  void getTextBounds(const char *text, int16_t x, int16_t y, int16_t *x1, int16_t *y1, uint16_t *w, uint16_t *h) {
    int atX = x, atY = y, left = 32767, right = -1, bottom = -1;
    for (int i = 0; text[i]; i++) {
      if (text[i] == '\r') continue;
      if (text[i] == '\n' || (wrap_ && atX + sizeX_ * 6 > width_)) {
        atX = 0;
        atY += sizeY_ * 8;
        if (text[i] == '\n') continue;
      }
      left = min(left, atX);
      atX += sizeX_ * 6;
      right = max(right, atX);
      bottom = atY + sizeY_ * 8;
    }
    *x1 = right < 0 ? x : left;
    *y1 = y;
    *w = right < 0 ? 0 : right - left;
    *h = right < 0 ? 0 : bottom - y;
  }
  void getTextBounds(const String &text, int16_t x, int16_t y, int16_t *x1, int16_t *y1, uint16_t *w, uint16_t *h) { getTextBounds(text.c_str(), x, y, x1, y1, w, h); }

  // Quarter turns.
  void setRotation(uint8_t rotation) {
    rotation_ = rotation & 3;
    width_ = rotation_ % 2 ? HEIGHT : WIDTH;
    height_ = rotation_ % 2 ? WIDTH : HEIGHT;
  }
  uint8_t getRotation() { return rotation_; }
  int16_t width() { return width_; }
  int16_t height() { return height_; }

protected:
  // Four quarters of a circle around the corners of a rectangle.
  void round_(int x0, int y0, int x1, int y1, int r, uint16_t color) {
    int x = 0, y = r, error = 1 - r;
    while (x <= y) {
      drawPixel(x1 + x, y0 - y, color);
      drawPixel(x1 + y, y0 - x, color);
      drawPixel(x1 + y, y1 + x, color);
      drawPixel(x1 + x, y1 + y, color);
      drawPixel(x0 - x, y1 + y, color);
      drawPixel(x0 - y, y1 + x, color);
      drawPixel(x0 - y, y0 - x, color);
      drawPixel(x0 - x, y0 - y, color);
      x++;
      if (error < 0) error += 2 * x + 1;
      else error += 2 * (x - --y) + 1;
    }
  }
  // Both sides of a filled circle that is pulled apart: `more` rows higher.
  void sides_(int x0, int y0, int x1, int r, int more, uint16_t color) {
    int x = 0, y = r, error = 1 - r, drawn = r + 1;
    while (x <= y) {
      if (x > 0) {
        drawFastVLine(x1 + x, y0 - y, 2 * y + 1 + more, color);
        drawFastVLine(x0 - x, y0 - y, 2 * y + 1 + more, color);
      }
      int before = y;
      x++;
      if (error < 0) error += 2 * x + 1;
      else error += 2 * (x - --y) + 1;
      if (y != before && before > x - 1 && before < drawn) {
        drawFastVLine(x1 + before, y0 - x + 1, 2 * x - 1 + more, color);
        drawFastVLine(x0 - before, y0 - x + 1, 2 * x - 1 + more, color);
        drawn = before;
      }
    }
  }
  void edge_(int x0, int y0, int x1, int y1, int y) {
    if (y0 > y1) {
      int x = x0;
      x0 = x1;
      x1 = x;
      int other = y0;
      y0 = y1;
      y1 = other;
    }
    if (y < y0 || y > y1) return;
    int x = y0 == y1 ? x0 : x0 + (int)round((float)(x1 - x0) * (y - y0) / (y1 - y0));
    left_ = min(left_, x);
    right_ = max(right_, x);
    if (y0 == y1) {
      left_ = min(left_, x1);
      right_ = max(right_, x1);
    }
  }
  int WIDTH = 0, HEIGHT = 0; // without rotation
  int width_ = 0, height_ = 0, rotation_ = 0;
  int cursorX_ = 0, cursorY_ = 0, sizeX_ = 1, sizeY_ = 1;
  int left_ = 0, right_ = 0;
  uint16_t textColor_ = 0xFFFF, textBackground_ = 0xFFFF;
  bool wrap_ = true, cp437_ = false;
};
