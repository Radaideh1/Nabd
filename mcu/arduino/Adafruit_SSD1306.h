// SPDX-License-Identifier: GPL-3.0-or-later
// An OLED with an SSD1306, over I2C. Everything is drawn into a memory of the
// program first; display() sends it.
#include <Wire.h>
#include <__mono.h>

#define SSD1306_BLACK 0
#define SSD1306_WHITE 1
#define SSD1306_INVERSE 2
#define BLACK SSD1306_BLACK
#define WHITE SSD1306_WHITE
#define INVERSE SSD1306_INVERSE

#define SSD1306_EXTERNALVCC 0x01
#define SSD1306_SWITCHCAPVCC 0x02

#define SSD1306_MEMORYMODE 0x20
#define SSD1306_COLUMNADDR 0x21
#define SSD1306_PAGEADDR 0x22
#define SSD1306_SETCONTRAST 0x81
#define SSD1306_CHARGEPUMP 0x8D
#define SSD1306_SEGREMAP 0xA0
#define SSD1306_DISPLAYALLON_RESUME 0xA4
#define SSD1306_DISPLAYALLON 0xA5
#define SSD1306_NORMALDISPLAY 0xA6
#define SSD1306_INVERTDISPLAY 0xA7
#define SSD1306_SETMULTIPLEX 0xA8
#define SSD1306_DISPLAYOFF 0xAE
#define SSD1306_DISPLAYON 0xAF
#define SSD1306_COMSCANINC 0xC0
#define SSD1306_COMSCANDEC 0xC8
#define SSD1306_SETDISPLAYOFFSET 0xD3
#define SSD1306_SETDISPLAYCLOCKDIV 0xD5
#define SSD1306_SETPRECHARGE 0xD9
#define SSD1306_SETCOMPINS 0xDA
#define SSD1306_SETVCOMDETECT 0xDB
#define SSD1306_SETSTARTLINE 0x40
#define SSD1306_ACTIVATE_SCROLL 0x2F
#define SSD1306_DEACTIVATE_SCROLL 0x2E

class Adafruit_SSD1306 : public __Mono {
public:
  Adafruit_SSD1306(uint8_t w, uint8_t h, TwoWire *wire = &Wire, int8_t reset = -1, uint32_t clock = 400000, uint32_t clockAfter = 100000)
      : wire_(wire), clock_(clock), clockAfter_(clockAfter) {
    WIDTH = width_ = w;
    HEIGHT = height_ = h > 64 ? 64 : h;
  }

  // As in the original it only tells whether there was enough memory, and not
  // whether a display answers.
  bool begin(uint8_t supply = SSD1306_SWITCHCAPVCC, uint8_t address = 0, bool reset = true, bool startWire = true) {
    address_ = address ? address : HEIGHT == 32 ? 0x3C : 0x3D;
    clearDisplay();
    if (startWire) wire_->begin();
    bool external = supply == SSD1306_EXTERNALVCC;
    contrast_ = HEIGHT == 32 ? 0x8F : external ? 0x9F : 0xCF;
    uint8_t start[] = {0x00, 0xAE, 0xD5, 0x80, 0xA8, HEIGHT - 1, 0xD3, 0x00, 0x40, 0x8D, external ? 0x10 : 0x14, 0x20, 0x00, 0xA1, 0xC8,
                       0xDA, HEIGHT == 32 ? 0x02 : 0x12, 0x81, contrast_, 0xD9, external ? 0x22 : 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0x2E, 0xAF};
    send_(start, sizeof(start));
    return true;
  }
  void display() {
    uint8_t whole[] = {0x00, 0x22, 0x00, 0xFF, 0x21, 0x00, WIDTH - 1};
    send_(whole, sizeof(whole));
    int count = WIDTH * ((HEIGHT + 7) / 8);
    wire_->setClock(clock_);
    for (int at = 0; at < count; at += 127) {
      wire_->beginTransmission(address_);
      wire_->write(0x40);
      wire_->write(buffer_ + at, min(127, count - at));
      wire_->endTransmission();
    }
    wire_->setClock(clockAfter_);
  }
  void invertDisplay(bool on) { ssd1306_command(on ? 0xA7 : 0xA6); }
  void dim(bool on) {
    uint8_t less[] = {0x00, 0x81, on ? 0 : contrast_};
    send_(less, sizeof(less));
  }
  void ssd1306_command(uint8_t command) {
    uint8_t one[] = {0x00, command};
    send_(one, sizeof(one));
  }
  void startscrollright(uint8_t first, uint8_t last) { scroll_(0x26, first, last); }
  void startscrollleft(uint8_t first, uint8_t last) { scroll_(0x27, first, last); }
  void startscrolldiagright(uint8_t first, uint8_t last) { slant_(0x29, first, last); }
  void startscrolldiagleft(uint8_t first, uint8_t last) { slant_(0x2A, first, last); }
  void stopscroll() { ssd1306_command(0x2E); }


private:
  void send_(const uint8_t *values, size_t count) {
    wire_->setClock(clock_);
    wire_->beginTransmission(address_);
    wire_->write(values, count);
    wire_->endTransmission();
    wire_->setClock(clockAfter_);
  }
  void scroll_(uint8_t way, uint8_t first, uint8_t last) {
    uint8_t all[] = {0x00, way, 0x00, first, 0x00, last, 0x00, 0xFF, 0x2F};
    send_(all, sizeof(all));
  }
  void slant_(uint8_t way, uint8_t first, uint8_t last) {
    uint8_t all[] = {0x00, 0xA3, 0x00, HEIGHT, way, 0x00, first, 0x00, last, 0x01, 0x2F};
    send_(all, sizeof(all));
  }
  TwoWire *wire_;
  uint32_t clock_, clockAfter_;
  int address_ = 0x3C;
  uint8_t contrast_ = 0xCF;
};
