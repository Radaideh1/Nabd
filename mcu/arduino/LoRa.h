// SPDX-License-Identifier: GPL-3.0-or-later
// LoRa with an SX1276 (also sold as Ra-02 and RFM95), over SPI.
#include <SPI.h>
#include <Print.h>

#define PA_OUTPUT_RFO_PIN 0
#define PA_OUTPUT_PA_BOOST_PIN 1

class LoRaClass : public Print {
public:
  LoRaClass() { }

  void setPins(int ss = 5, int reset = 14, int dio0 = 2) {
    ss_ = ss;
    reset_ = reset;
    dio0_ = dio0;
  }
  void setSPI(SPIClass &spi) { spi_ = &spi; }
  void setSPIFrequency(uint32_t frequency) { clock_ = frequency; }

  int begin(long frequency) {
    pinMode(ss_, OUTPUT);
    digitalWrite(ss_, HIGH);
    if (reset_ >= 0) {
      pinMode(reset_, OUTPUT);
      digitalWrite(reset_, LOW);
      delay(10);
      digitalWrite(reset_, HIGH);
      delay(10);
    }
    spi_->begin();
    if (readRegister(0x42) != 0x12) return 0;
    sleep();
    setFrequency(frequency);
    writeRegister(0x0E, 0);
    writeRegister(0x0F, 0);
    writeRegister(0x26, 0x04);
    setTxPower(17);
    idle();
    return 1;
  }
  void end() {
    sleep();
    spi_->end();
  }

  int beginPacket(int implicitHeader = false) {
    if (sending()) return 0;
    idle();
    implicit_ = implicitHeader;
    writeRegister(0x1D, implicit_ ? readRegister(0x1D) | 1 : readRegister(0x1D) & 0xFE);
    writeRegister(0x0D, 0);
    writeRegister(0x22, 0);
    return 1;
  }
  int endPacket(bool async = false) {
    if (async && onTxDone_) writeRegister(0x40, 0x40);
    writeRegister(0x01, 0x83);
    if (!async) {
      while ((readRegister(0x12) & 0x08) == 0) delay(1);
      writeRegister(0x12, 0x08);
    }
    return 1;
  }
  int parsePacket(int size = 0) {
    int length = 0;
    int flags = readRegister(0x12);
    implicit_ = size > 0;
    if (size > 0) writeRegister(0x22, size & 0xFF);
    writeRegister(0x12, flags);
    if ((flags & 0x40) && (flags & 0x20) == 0) {
      index_ = 0;
      length = readRegister(0x13);
      length_ = length;
      writeRegister(0x0D, readRegister(0x10));
      idle();
    } else if (readRegister(0x01) != 0x86) {
      writeRegister(0x0D, 0);
      writeRegister(0x01, 0x86);
    }
    return length;
  }

  int packetRssi() { return readRegister(0x1A) - (frequency_ < 779000000 ? 164 : 157); }
  float packetSnr() { return ((int8_t)readRegister(0x19)) * 0.25; }
  long packetFrequencyError() { return 0; }
  int rssi() { return packetRssi(); }

  size_t write(uint8_t value) override { return write(&value, 1); }
  size_t write(const uint8_t *buffer, size_t size) override {
    int length = readRegister(0x22);
    if (length + size > 255) size = 255 - length;
    for (size_t i = 0; i < size; i++) writeRegister(0x00, buffer[i]);
    writeRegister(0x22, length + size);
    return size;
  }
  int available() { return length_ - index_; }
  int read() {
    if (!available()) return -1;
    index_++;
    return readRegister(0x00);
  }
  int peek() {
    if (!available()) return -1;
    int at = readRegister(0x0D);
    int value = readRegister(0x00);
    writeRegister(0x0D, at);
    return value;
  }
  void flush() { }
  String readStringUntil(char end) {
    String text;
    while (available()) {
      char letter = read();
      if (letter == end) break;
      text += letter;
    }
    return text;
  }
  String readString() { return readStringUntil(0); }

  void onReceive(void (*callback)(int)) {
    onReceive_ = callback;
    listen();
  }
  void onTxDone(void (*callback)()) {
    onTxDone_ = callback;
    listen();
  }
  void receive(int size = 0) {
    writeRegister(0x40, 0x00);
    implicit_ = size > 0;
    if (size > 0) writeRegister(0x22, size & 0xFF);
    writeRegister(0x01, 0x85);
  }
  void idle() { writeRegister(0x01, 0x81); }
  void sleep() { writeRegister(0x01, 0x80); }

  void setTxPower(int level, int outputPin = PA_OUTPUT_PA_BOOST_PIN) {
    if (outputPin == PA_OUTPUT_RFO_PIN) writeRegister(0x09, 0x70 | constrain(level + 1, 0, 15));
    else writeRegister(0x09, 0x80 | (constrain(level, 2, 17) - 2));
  }
  void setFrequency(long frequency) {
    frequency_ = frequency;
    uint32_t steps = ((uint64_t)frequency << 19) / 32000000;
    writeRegister(0x06, steps >> 16);
    writeRegister(0x07, steps >> 8);
    writeRegister(0x08, steps);
  }
  void setSpreadingFactor(int factor) {
    factor = constrain(factor, 6, 12);
    writeRegister(0x1E, (readRegister(0x1E) & 0x0F) | (factor << 4));
  }
  void setSignalBandwidth(long hertz) {
    const long widths[9] = {7800, 10400, 15600, 20800, 31250, 41700, 62500, 125000, 250000};
    int code = 0;
    while (code < 9 && hertz > widths[code]) code++;
    writeRegister(0x1D, (readRegister(0x1D) & 0x0F) | (code << 4));
  }
  void setCodingRate4(int denominator) {
    writeRegister(0x1D, (readRegister(0x1D) & 0xF1) | ((constrain(denominator, 5, 8) - 4) << 1));
  }
  void setPreambleLength(long length) {
    writeRegister(0x20, length >> 8);
    writeRegister(0x21, length);
  }
  void setSyncWord(int value) { writeRegister(0x39, value); }
  void enableCrc() { writeRegister(0x1E, readRegister(0x1E) | 0x04); }
  void disableCrc() { writeRegister(0x1E, readRegister(0x1E) & 0xFB); }
  void enableInvertIQ() { }
  void disableInvertIQ() { }

  void __interrupt() {
    int flags = readRegister(0x12);
    writeRegister(0x12, flags);
    if (flags & 0x40) {
      index_ = 0;
      length_ = readRegister(0x13);
      writeRegister(0x0D, readRegister(0x10));
      if (onReceive_) onReceive_(length_);
    } else if ((flags & 0x08) && onTxDone_) {
      onTxDone_();
    }
  }

private:
  void listen();
  bool sending() {
    if ((readRegister(0x01) & 7) == 3) return true;
    if (readRegister(0x12) & 0x08) writeRegister(0x12, 0x08);
    return false;
  }
  int readRegister(int address) { return transferRegister(address & 0x7F, 0); }
  void writeRegister(int address, int value) { transferRegister(address | 0x80, value); }
  int transferRegister(int address, int value) {
    spi_->beginTransaction(SPISettings(clock_, MSBFIRST, SPI_MODE0));
    digitalWrite(ss_, LOW);
    spi_->transfer(address);
    int got = spi_->transfer(value);
    digitalWrite(ss_, HIGH);
    spi_->endTransaction();
    return got;
  }

  SPIClass *spi_ = &SPI;
  int ss_ = 5, reset_ = 14, dio0_ = 2;
  uint32_t clock_ = 8000000;
  long frequency_ = 0;
  int index_ = 0, length_ = 0;
  bool implicit_ = false;
  void (*onReceive_)(int) = nullptr;
  void (*onTxDone_)() = nullptr;
};

LoRaClass LoRa;

void __loraRose() { LoRa.__interrupt(); }
void LoRaClass::listen() {
  pinMode(dio0_, INPUT);
  attachInterrupt(digitalPinToInterrupt(dio0_), __loraRose, RISING);
}
