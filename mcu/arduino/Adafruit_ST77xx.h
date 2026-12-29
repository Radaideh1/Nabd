// SPDX-License-Identifier: GPL-3.0-or-later
// What ST7735 and ST7789 have in common.
#include <Adafruit_SPITFT.h>

#define ST77XX_BLACK 0x0000
#define ST77XX_WHITE 0xFFFF
#define ST77XX_RED 0xF800
#define ST77XX_GREEN 0x07E0
#define ST77XX_BLUE 0x001F
#define ST77XX_CYAN 0x07FF
#define ST77XX_MAGENTA 0xF81F
#define ST77XX_YELLOW 0xFFE0
#define ST77XX_ORANGE 0xFC00

#define ST77XX_NOP 0x00
#define ST77XX_SWRESET 0x01
#define ST77XX_SLPIN 0x10
#define ST77XX_SLPOUT 0x11
#define ST77XX_NORON 0x13
#define ST77XX_INVOFF 0x20
#define ST77XX_INVON 0x21
#define ST77XX_DISPOFF 0x28
#define ST77XX_DISPON 0x29
#define ST77XX_CASET 0x2A
#define ST77XX_RASET 0x2B
#define ST77XX_RAMWR 0x2C
#define ST77XX_COLMOD 0x3A
#define ST77XX_MADCTL 0x36

class Adafruit_ST77xx : public Adafruit_SPITFT {
public:
  void setRotation(uint8_t rotation) {
    static const uint8_t kWays[4] = {0xC0, 0xA0, 0x00, 0x60};
    Adafruit_GFX::setRotation(rotation);
    // Of a memory with more rows than the glass those at its end are first in two ways.
    int column = columnStart_, row = rotation_ < 2 ? rowStart_ + spare_ : rowStart_;
    startX_ = rotation_ % 2 ? row : column;
    startY_ = rotation_ % 2 ? column : row;
    one_(0x36, kWays[rotation_] | order_);
  }

protected:
  void start_() {
    sendCommand(0x01);
    delay(150);
    sendCommand(0x11);
    delay(150);
    one_(0x3A, 0x55);
  }
  void end_(bool inverted) {
    sendCommand(inverted ? 0x21 : 0x20);
    sendCommand(0x13);
    delay(10);
    sendCommand(0x29);
    delay(10);
    setRotation(0);
  }
  int columnStart_ = 0, rowStart_ = 0, spare_ = 0, order_ = 0;
};
