// SPDX-License-Identifier: GPL-3.0-or-later
// An OLED with an SH1106, over I2C. display() sends what was drawn.
#include <Wire.h>
#include <__mono.h>

#define SH110X_BLACK 0
#define SH110X_WHITE 1
#define SH110X_INVERSE 2

class Adafruit_SH1106G : public __Mono {
public:
  Adafruit_SH1106G(uint16_t w, uint16_t h, TwoWire *wire = &Wire, int8_t reset = -1, uint32_t clock = 400000, uint32_t clockAfter = 100000)
      : wire_(wire), clock_(clock), clockAfter_(clockAfter) {
    WIDTH = width_ = w;
    HEIGHT = height_ = h > 64 ? 64 : h;
  }
  // False if nobody answers.
  bool begin(uint8_t address = 0x3C, bool reset = true) {
    address_ = address;
    clearDisplay();
    wire_->begin();
    wire_->beginTransmission(address_);
    if (wire_->endTransmission() != 0) return false;
    uint8_t start[] = {0x00, 0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0xAD, 0x8B, 0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0x1F, 0xDB, 0x40, 0x33, 0xA6, 0xA4, 0xAF};
    send_(start, sizeof(start));
    return true;
  }
  void display() {
    wire_->setClock(clock_);
    for (int page = 0; page < (HEIGHT + 7) / 8; page++) {
      uint8_t place[] = {0x00, 0xB0 + page, 0x02, 0x10}; // the glass begins at column 2
      wire_->beginTransmission(address_);
      wire_->write(place, sizeof(place));
      wire_->endTransmission();
      for (int at = 0; at < WIDTH; at += 64) {
        wire_->beginTransmission(address_);
        wire_->write(0x40);
        wire_->write(buffer_ + page * WIDTH + at, min(64, WIDTH - at));
        wire_->endTransmission();
      }
    }
    wire_->setClock(clockAfter_);
  }
  void setContrast(uint8_t level) {
    uint8_t all[] = {0x00, 0x81, level};
    send_(all, sizeof(all));
  }
  void invertDisplay(bool on) { oled_command(on ? 0xA7 : 0xA6); }
  void oled_command(uint8_t command) {
    uint8_t one[] = {0x00, command};
    send_(one, sizeof(one));
  }

private:
  void send_(const uint8_t *values, size_t count) {
    wire_->setClock(clock_);
    wire_->beginTransmission(address_);
    wire_->write(values, count);
    wire_->endTransmission();
    wire_->setClock(clockAfter_);
  }
  TwoWire *wire_;
  uint32_t clock_, clockAfter_;
  int address_ = 0x3C;
};
