// SPDX-License-Identifier: GPL-3.0-or-later
// Eight voltages from an MCP3008, over SPI.
#include <SPI.h>

class Adafruit_MCP3008 {
public:
  Adafruit_MCP3008() { }
  bool begin(uint8_t cs = SS, SPIClass *spi = &SPI) {
    cs_ = cs;
    spi_ = spi;
    ready();
    return spi_->begin();
  }
  bool begin(uint8_t sck, uint8_t mosi, uint8_t miso, uint8_t cs) { // any four pins, bit by bit
    cs_ = cs;
    sck_ = sck;
    mosi_ = mosi;
    miso_ = miso;
    byHand_ = true;
    ready();
    pinMode(sck_, OUTPUT);
    pinMode(mosi_, OUTPUT);
    pinMode(miso_, INPUT);
    digitalWrite(sck_, LOW);
    return true;
  }
  int readADC(uint8_t channel) { return channel > 7 ? -1 : read(0x80 | channel << 4); }
  int readADCDifference(uint8_t differential) { return differential > 7 ? -1 : read(differential << 4); }

private:
  void ready() {
    pinMode(cs_, OUTPUT);
    digitalWrite(cs_, HIGH);
  }
  int read(uint8_t what) {
    uint8_t data[3] = {0x01, what, 0x00};
    if (!byHand_) spi_->beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_, LOW);
    if (byHand_) {
      for (int i = 0; i < 3; i++) data[i] = move(data[i]);
    } else {
      spi_->transfer(data, 3);
    }
    digitalWrite(cs_, HIGH);
    if (!byHand_) spi_->endTransaction();
    return (data[1] & 3) << 8 | data[2];
  }
  uint8_t move(uint8_t out) {
    uint8_t in = 0;
    for (int bit = 7; bit >= 0; bit--) {
      digitalWrite(mosi_, out >> bit & 1);
      delayMicroseconds(1);
      digitalWrite(sck_, HIGH);
      in = in << 1 | digitalRead(miso_);
      delayMicroseconds(1);
      digitalWrite(sck_, LOW);
    }
    return in;
  }
  SPIClass *spi_;
  uint8_t cs_ = 0, sck_ = 0, mosi_ = 0, miso_ = 0;
  bool byHand_ = false;
};
