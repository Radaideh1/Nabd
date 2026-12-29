// SPDX-License-Identifier: GPL-3.0-or-later
// A colour display with 240 x 320 dots.
#include <Adafruit_SPITFT.h>

#define ILI9341_TFTWIDTH 240
#define ILI9341_TFTHEIGHT 320
#define ILI9341_BLACK 0x0000
#define ILI9341_NAVY 0x000F
#define ILI9341_DARKGREEN 0x03E0
#define ILI9341_DARKCYAN 0x03EF
#define ILI9341_MAROON 0x7800
#define ILI9341_PURPLE 0x780F
#define ILI9341_OLIVE 0x7BE0
#define ILI9341_LIGHTGREY 0xC618
#define ILI9341_DARKGREY 0x7BEF
#define ILI9341_BLUE 0x001F
#define ILI9341_GREEN 0x07E0
#define ILI9341_CYAN 0x07FF
#define ILI9341_RED 0xF800
#define ILI9341_MAGENTA 0xF81F
#define ILI9341_YELLOW 0xFFE0
#define ILI9341_WHITE 0xFFFF
#define ILI9341_ORANGE 0xFD20
#define ILI9341_GREENYELLOW 0xAFE5
#define ILI9341_PINK 0xFC18

class Adafruit_ILI9341 : public Adafruit_SPITFT {
public:
  Adafruit_ILI9341(int8_t cs, int8_t dc, int8_t reset = -1) { use_(240, 320, &SPI, cs, dc, reset, -1, -1); }
  Adafruit_ILI9341(int8_t cs, int8_t dc, int8_t mosi, int8_t sck, int8_t reset = -1, int8_t miso = -1) { use_(240, 320, &SPI, cs, dc, reset, mosi, sck); }
  Adafruit_ILI9341(SPIClass *spi, int8_t dc, int8_t cs = -1, int8_t reset = -1) { use_(240, 320, spi, cs, dc, reset, -1, -1); }

  void begin(uint32_t clock = 0) {
    initSPI(clock ? clock : 24000000, SPI_MODE0);
    if (reset_ < 0) {
      sendCommand(0x01);
      delay(150);
    }
    one_(0x3A, 0x55);
    sendCommand(0x11);
    delay(150);
    sendCommand(0x29);
    delay(150);
    setRotation(0);
  }
  void setRotation(uint8_t rotation) {
    static const uint8_t kWays[4] = {0x48, 0x28, 0x88, 0xE8};
    Adafruit_GFX::setRotation(rotation);
    one_(0x36, kWays[rotation_]);
  }
  // Rows at both ends that stay when scrollTo() moves the others.
  void setScrollMargins(uint16_t top, uint16_t bottom) {
    if (top + bottom > 320) return;
    uint16_t middle = 320 - top - bottom;
    uint8_t all[6] = {top >> 8, top, middle >> 8, middle, bottom >> 8, bottom};
    sendCommand(0x33, all, 6);
  }
};
