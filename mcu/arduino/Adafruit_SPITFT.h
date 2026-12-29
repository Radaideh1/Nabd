// SPDX-License-Identifier: GPL-3.0-or-later
// What all colour displays on SPI have in common. A colour has 16 bits: five for red,
// six for green, five for blue. Areas and letters go as one piece.
#include <SPI.h>
#include <Adafruit_GFX.h>

class Adafruit_SPITFT : public Adafruit_GFX {
public:
  static uint16_t color565(uint8_t red, uint8_t green, uint8_t blue) { return (red & 0xF8) << 8 | (green & 0xFC) << 3 | blue >> 3; }

  void startWrite() {
    spi_->beginTransaction(SPISettings(clock_, MSBFIRST, mode_));
    if (cs_ >= 0) digitalWrite(cs_, LOW);
  }
  void endWrite() {
    if (cs_ >= 0) digitalWrite(cs_, HIGH);
    spi_->endTransaction();
  }
  void setSPISpeed(uint32_t clock) { clock_ = clock; }
  void writeCommand(uint8_t command) {
    digitalWrite(dc_, LOW);
    spi_->write(command);
    digitalWrite(dc_, HIGH);
  }
  void sendCommand(uint8_t command, const uint8_t *data = nullptr, uint8_t count = 0) {
    startWrite();
    writeCommand(command);
    if (count > 0) spi_->writeBytes(data, count);
    endWrite();
  }
  void spiWrite(uint8_t value) { spi_->write(value); }
  void SPI_WRITE16(uint16_t value) { spi_->write16(value); }

  // The next colours fill this area, line by line.
  void setAddrWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    int x0 = x + startX_, y0 = y + startY_, x1 = x0 + w - 1, y1 = y0 + h - 1;
    uint8_t across[4] = {x0 >> 8, x0, x1 >> 8, x1}, down[4] = {y0 >> 8, y0, y1 >> 8, y1};
    writeCommand(0x2A);
    spi_->writeBytes(across, 4);
    writeCommand(0x2B);
    spi_->writeBytes(down, 4);
    writeCommand(0x2C);
  }
  void writeColor(uint16_t color, uint32_t count) {
    uint8_t one[2] = {color >> 8, color};
    if (count > 0) spi_->writePattern(one, 2, count);
  }
  void writePixels(const uint16_t *colors, uint32_t count) { spi_->writePixels(colors, count * 2); }
  void pushColor(uint16_t color) {
    startWrite();
    spi_->write16(color);
    endWrite();
  }
  void writePixel(int16_t x, int16_t y, uint16_t color) { area_(x, y, 1, 1, color); }
  void writeFillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) { area_(x, y, w, h, color); }

  void drawPixel(int16_t x, int16_t y, uint16_t color) { fillRect(x, y, 1, 1, color); }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) { fillRect(x, y, w, 1, color); }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) { fillRect(x, y, 1, h, color); }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    if (x >= width_ || y >= height_ || x + w <= 0 || y + h <= 0) return;
    startWrite();
    area_(x, y, w, h, color);
    endWrite();
  }
  void drawChar(int16_t x, int16_t y, unsigned char c, uint16_t color, uint16_t background, uint8_t sizeX, uint8_t sizeY) {
    if (x >= width_ || y >= height_ || x + 6 * sizeX <= 0 || y + 8 * sizeY <= 0) return;
    const uint8_t *dots = letter_(c);
    startWrite();
    if (color != background && x >= 0 && y >= 0 && x + 6 * sizeX <= width_ && y + 8 * sizeY <= height_ && sizeX <= 20) {
      uint8_t line[240];
      setAddrWindow(x, y, 6 * sizeX, 8 * sizeY);
      for (int j = 0; j < 8; j++) {
        int at = 0;
        for (int i = 0; i < 6; i++) {
          uint16_t now = i < 5 && (dots[i] >> j & 1) ? color : background;
          for (int k = 0; k < sizeX; k++) {
            line[at++] = now >> 8;
            line[at++] = now;
          }
        }
        for (int k = 0; k < sizeY; k++) spi_->writeBytes(line, at);
      }
    } else {
      for (int i = 0; i < 6; i++) {
        int column = i < 5 ? dots[i] : 0;
        for (int j = 0; j < 8;) {
          int on = column >> j & 1, count = 1;
          while (j + count < 8 && (column >> (j + count) & 1) == on) count++;
          if (on || color != background) area_(x + i * sizeX, y + j * sizeY, sizeX, count * sizeY, on ? color : background);
          j += count;
        }
      }
    }
    endWrite();
  }
  void drawRGBBitmap(int16_t x, int16_t y, const uint16_t *bitmap, int16_t w, int16_t h) {
    int left = max(0, -x), right = min((int)w, width_ - x), top = max(0, -y), bottom = min((int)h, height_ - y);
    if (left >= right || top >= bottom) return;
    startWrite();
    setAddrWindow(x + left, y + top, right - left, bottom - top);
    for (int j = top; j < bottom; j++) writePixels(bitmap + j * w + left, right - left);
    endWrite();
  }
  void invertDisplay(bool on) { sendCommand(on ? 0x21 : 0x20); }
  void enableDisplay(bool on) { sendCommand(on ? 0x29 : 0x28); }
  void enableSleep(bool on) { sendCommand(on ? 0x10 : 0x11); }
  // The first line of the area that setScrollMargins() chose.
  void scrollTo(uint16_t line) {
    uint8_t all[2] = {line >> 8, line};
    sendCommand(0x37, all, 2);
  }

protected:
  void use_(int w, int h, SPIClass *spi, int cs, int dc, int reset, int mosi, int sck) {
    WIDTH = width_ = w;
    HEIGHT = height_ = h;
    spi_ = spi;
    cs_ = cs;
    dc_ = dc;
    reset_ = reset;
    mosi_ = mosi;
    sck_ = sck;
  }
  void initSPI(uint32_t clock, uint8_t mode) {
    clock_ = clock;
    mode_ = mode;
    if (cs_ >= 0) {
      pinMode(cs_, OUTPUT);
      digitalWrite(cs_, HIGH);
    }
    pinMode(dc_, OUTPUT);
    digitalWrite(dc_, HIGH);
    if (sck_ >= 0) spi_->begin(sck_, -1, mosi_);
    else spi_->begin();
    if (reset_ < 0) return;
    pinMode(reset_, OUTPUT);
    digitalWrite(reset_, HIGH);
    delay(100);
    digitalWrite(reset_, LOW);
    delay(100);
    digitalWrite(reset_, HIGH);
    delay(200);
  }
  void one_(uint8_t command, uint8_t value) { sendCommand(command, &value, 1); }
  // Cut to what can be seen.
  void area_(int x, int y, int w, int h, uint16_t color) {
    int x1 = min(x + w, width_), y1 = min(y + h, height_);
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= x1 || y >= y1) return;
    setAddrWindow(x, y, x1 - x, y1 - y);
    writeColor(color, (uint32_t)(x1 - x) * (y1 - y));
  }
  SPIClass *spi_;
  int cs_, dc_, reset_, mosi_, sck_, startX_ = 0, startY_ = 0;
  uint32_t clock_ = 32000000;
  uint8_t mode_ = 0;
};
