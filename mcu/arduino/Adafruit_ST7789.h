// SPDX-License-Identifier: GPL-3.0-or-later
// A colour display with up to 240 x 320 dots; the one in the simulator has 240 x 240.
#include <Adafruit_ST77xx.h>

#define ST7789_BLACK 0x0000
#define ST7789_WHITE 0xFFFF
#define ST7789_RED 0xF800
#define ST7789_GREEN 0x07E0
#define ST7789_BLUE 0x001F
#define ST7789_CYAN 0x07FF
#define ST7789_MAGENTA 0xF81F
#define ST7789_YELLOW 0xFFE0
#define ST7789_ORANGE 0xFC00

class Adafruit_ST7789 : public Adafruit_ST77xx {
public:
  Adafruit_ST7789(int8_t cs, int8_t dc, int8_t reset) { use_(240, 320, &SPI, cs, dc, reset, -1, -1); }
  Adafruit_ST7789(int8_t cs, int8_t dc, int8_t mosi, int8_t sck, int8_t reset) { use_(240, 320, &SPI, cs, dc, reset, mosi, sck); }
  Adafruit_ST7789(SPIClass *spi, int8_t cs, int8_t dc, int8_t reset) { use_(240, 320, spi, cs, dc, reset, -1, -1); }

  void init(uint16_t w, uint16_t h, uint8_t mode = SPI_MODE0) {
    WIDTH = w;
    HEIGHT = h;
    if (w == 240 && h == 240) spare_ = 80;
    else if (w != 240) columnStart_ = (240 - w) / 2, rowStart_ = (320 - h) / 2; // in the middle of its memory
    initSPI(clock_, mode);
    start_();
    end_(true);
  }
};
