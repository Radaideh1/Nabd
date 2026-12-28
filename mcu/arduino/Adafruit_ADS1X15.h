// SPDX-License-Identifier: GPL-3.0-or-later
// Voltages from an ADS1115 with 16 bits, over I2C.
#include <Wire.h>

#define ADS1X15_ADDRESS 0x48

enum adsGain_t { GAIN_TWOTHIRDS = 0x0000, GAIN_ONE = 0x0200, GAIN_TWO = 0x0400, GAIN_FOUR = 0x0600, GAIN_EIGHT = 0x0800, GAIN_SIXTEEN = 0x0A00 };
#define RATE_ADS1115_8SPS 0x0000
#define RATE_ADS1115_16SPS 0x0020
#define RATE_ADS1115_32SPS 0x0040
#define RATE_ADS1115_64SPS 0x0060
#define RATE_ADS1115_128SPS 0x0080
#define RATE_ADS1115_250SPS 0x00A0
#define RATE_ADS1115_475SPS 0x00C0
#define RATE_ADS1115_860SPS 0x00E0

class Adafruit_ADS1115 {
public:
  Adafruit_ADS1115() { }

  bool begin(uint8_t address = ADS1X15_ADDRESS, TwoWire *wire = &Wire) {
    wire_ = wire;
    address_ = address;
    wire_->begin();
    wire_->beginTransmission(address_);
    wire_->write(0x01);
    return wire_->endTransmission() == 0;
  }
  void setGain(int gain) { gain_ = gain; }
  int getGain() { return gain_; }
  void setDataRate(uint16_t rate) { rate_ = rate; }
  uint16_t getDataRate() { return rate_; }

  int16_t readADC_SingleEnded(uint8_t channel) { return channel > 3 ? 0 : measure(0x4000 + channel * 0x1000); }
  int16_t readADC_Differential_0_1() { return measure(0x0000); }
  int16_t readADC_Differential_0_3() { return measure(0x1000); }
  int16_t readADC_Differential_1_3() { return measure(0x2000); }
  int16_t readADC_Differential_2_3() { return measure(0x3000); }
  int16_t getLastConversionResults() { return read(0x00); }
  bool conversionComplete() { return read(0x01) & 0x8000; }

  float computeVolts(int16_t counts) {
    float range = gain_ == GAIN_TWOTHIRDS ? 6.144f : gain_ == GAIN_ONE ? 4.096f : gain_ == GAIN_TWO ? 2.048f : gain_ == GAIN_FOUR ? 1.024f : gain_ == GAIN_EIGHT ? 0.512f : 0.256f;
    return counts * range / 32768;
  }

private:
  int16_t measure(uint16_t input) {
    wire_->beginTransmission(address_);
    wire_->write(0x01);
    uint16_t settings = 0x8000 | input | gain_ | 0x0100 | rate_ | 0x0003;
    wire_->write(settings >> 8);
    wire_->write(settings & 0xFF);
    if (wire_->endTransmission() != 0) return 0;
    for (int i = 0; i < 200 && !conversionComplete(); i++) delay(1);
    return read(0x00);
  }
  uint16_t read(uint8_t place) {
    wire_->beginTransmission(address_);
    wire_->write(place);
    wire_->endTransmission();
    if (wire_->requestFrom(address_, 2) != 2) return 0;
    uint16_t high = wire_->read();
    return high << 8 | wire_->read();
  }
  TwoWire *wire_;
  uint8_t address_ = 0;
  uint16_t gain_ = GAIN_TWOTHIRDS, rate_ = RATE_ADS1115_128SPS;
};
