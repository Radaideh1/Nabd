// SPDX-License-Identifier: GPL-3.0-or-later
// Sixteen outputs for servos and lamps from a PCA9685, over I2C.
#include <__chip.h>

#define PCA9685_I2C_ADDRESS 0x40
#define PCA9685_MODE1 0x00
#define PCA9685_MODE2 0x01
#define PCA9685_PRESCALE 0xFE
#define FREQUENCY_OSCILLATOR 25000000

class Adafruit_PWMServoDriver {
public:
  Adafruit_PWMServoDriver(uint8_t address = PCA9685_I2C_ADDRESS) { address_ = address; }
  Adafruit_PWMServoDriver(uint8_t address, TwoWire &wire) {
    address_ = address;
    wire_ = &wire;
  }
  bool begin(uint8_t prescale = 0) {
    if (!chip_.begin(address_, wire_)) return false;
    reset();
    setOscillatorFrequency(FREQUENCY_OSCILLATOR);
    if (prescale) divide(prescale);
    else setPWMFreq(1000);
    return true;
  }
  void reset() {
    chip_.write(PCA9685_MODE1, 0x80);
    delay(10);
  }
  void sleep() {
    chip_.write(PCA9685_MODE1, chip_.read(PCA9685_MODE1) | 0x10);
    delay(5);
  }
  void wakeup() { chip_.write(PCA9685_MODE1, chip_.read(PCA9685_MODE1) & ~0x10); }

  void setPWMFreq(float hertz) {
    hertz = constrain(hertz, 1, 3500);
    divide(constrain((int)(clock_ / (hertz * 4096.0) + 0.5) - 1, 3, 255));
  }
  void setOutputMode(bool drives) {
    uint8_t mode = chip_.read(PCA9685_MODE2);
    chip_.write(PCA9685_MODE2, drives ? mode | 0x04 : mode & ~0x04);
  }
  uint8_t readPrescale() { return chip_.read(PCA9685_PRESCALE); }
  void setOscillatorFrequency(uint32_t hertz) { clock_ = hertz; }
  uint32_t getOscillatorFrequency() { return clock_; }

  uint16_t getPWM(uint8_t number, bool off = false) { return chip_.read16low(6 + 4 * number + (off ? 2 : 0)); }
  uint8_t setPWM(uint8_t number, uint16_t on, uint16_t off) { // 0 to 4095 each
    wire_->beginTransmission(address_);
    wire_->write(6 + 4 * number);
    wire_->write(on & 0xFF);
    wire_->write(on >> 8);
    wire_->write(off & 0xFF);
    wire_->write(off >> 8);
    return wire_->endTransmission();
  }
  // How long it is on, of 4095.
  void setPin(uint8_t number, uint16_t value, bool invert = false) {
    value = min(value, 4095);
    if (invert) value = 4095 - value;
    if (value == 4095) setPWM(number, 4096, 0);
    else if (value == 0) setPWM(number, 0, 4096);
    else setPWM(number, 0, value);
  }
  void writeMicroseconds(uint8_t number, uint16_t microseconds) {
    double tick = 1000000.0 * (readPrescale() + 1) / clock_;
    setPWM(number, 0, microseconds / tick);
  }

private:
  void divide(uint8_t prescale) {
    uint8_t mode = chip_.read(PCA9685_MODE1);
    chip_.write(PCA9685_MODE1, (mode & 0x7F) | 0x10); // it has to sleep for that
    chip_.write(PCA9685_PRESCALE, prescale);
    chip_.write(PCA9685_MODE1, mode & ~0x10);
    delay(5);
    chip_.write(PCA9685_MODE1, (mode & ~0x10) | 0xA0);
  }
  __Chip chip_;
  TwoWire *wire_ = &Wire;
  uint8_t address_ = PCA9685_I2C_ADDRESS;
  uint32_t clock_ = FREQUENCY_OSCILLATOR;
};
