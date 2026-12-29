// SPDX-License-Identifier: GPL-3.0-or-later
// A colour display with 128 x 160 dots.
#include <Adafruit_ST77xx.h>

// The colour of the tab on its foil says how the glass is mounted. The display in the
// simulator has a black one.
#define INITR_GREENTAB 0x00
#define INITR_REDTAB 0x01
#define INITR_BLACKTAB 0x02
#define INITR_18GREENTAB INITR_GREENTAB
#define INITR_18REDTAB INITR_REDTAB
#define INITR_18BLACKTAB INITR_BLACKTAB
#define INITR_144GREENTAB 0x01
#define INITR_MINI160x80 0x04
#define ST7735_TFTWIDTH_128 128
#define ST7735_TFTHEIGHT_160 160

#define ST7735_BLACK 0x0000
#define ST7735_WHITE 0xFFFF
#define ST7735_RED 0xF800
#define ST7735_GREEN 0x07E0
#define ST7735_BLUE 0x001F
#define ST7735_CYAN 0x07FF
#define ST7735_MAGENTA 0xF81F
#define ST7735_YELLOW 0xFFE0
#define ST7735_ORANGE 0xFC00

class Adafruit_ST7735 : public Adafruit_ST77xx {
public:
  Adafruit_ST7735(int8_t cs, int8_t dc, int8_t reset) { use_(128, 160, &SPI, cs, dc, reset, -1, -1); }
  Adafruit_ST7735(int8_t cs, int8_t dc, int8_t mosi, int8_t sck, int8_t reset) { use_(128, 160, &SPI, cs, dc, reset, mosi, sck); }
  Adafruit_ST7735(SPIClass *spi, int8_t cs, int8_t dc, int8_t reset) { use_(128, 160, spi, cs, dc, reset, -1, -1); }

  void initR(uint8_t kind = INITR_GREENTAB) {
    initSPI(clock_, SPI_MODE0);
    start_();
    if (kind == INITR_GREENTAB) columnStart_ = 2, rowStart_ = 1;
    order_ = kind == INITR_BLACKTAB ? 0x00 : 0x08;
    end_(false);
  }
};
