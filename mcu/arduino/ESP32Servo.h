// SPDX-License-Identifier: GPL-3.0-or-later
// Servos: the length of a pulse, sent 50 times in a second, is the angle.

#define DEFAULT_uS_LOW 544
#define DEFAULT_uS_HIGH 2400
#define MIN_PULSE_WIDTH 500
#define MAX_PULSE_WIDTH 2500
#define DEFAULT_PULSE_WIDTH 1500
#define REFRESH_USEC 20000

class ESP32PWM {
public:
  static void allocateTimer(int number) { } // nothing to do here
};

class Servo {
public:
  Servo() { }

  int attach(int pin) { return attach(pin, DEFAULT_uS_LOW, DEFAULT_uS_HIGH); }
  int attach(int pin, int low, int high) {
    low_ = low < MIN_PULSE_WIDTH ? MIN_PULSE_WIDTH : low;
    high_ = high > MAX_PULSE_WIDTH ? MAX_PULSE_WIDTH : high;
    if (!__servo(pin, width_, hertz_)) return 0;
    pin_ = pin;
    return 1;
  }
  void detach() {
    if (pin_ >= 0) __servo(pin_, -1, hertz_);
    pin_ = -1;
  }
  bool attached() { return pin_ >= 0; }

  // An angle, or microseconds from 500 on.
  void write(int value) {
    if (value < MIN_PULSE_WIDTH) value = low_ + (constrain(value, 0, 180) * (high_ - low_) + 90) / 180;
    writeMicroseconds(value);
  }
  void writeMicroseconds(int value) {
    width_ = constrain(value, low_, high_);
    if (pin_ >= 0) __servo(pin_, width_, hertz_);
  }
  int read() { return ((width_ - low_) * 180 + (high_ - low_) / 2) / (high_ - low_); }
  int readMicroseconds() { return width_; }

  void setPeriodHertz(int hertz) {
    hertz_ = hertz;
    if (pin_ >= 0) __servo(pin_, width_, hertz_);
  }
  void setTimerWidth(int bits) { bits_ = bits; }
  int readTimerWidth() { return bits_; }

private:
  int pin_ = -1, width_ = DEFAULT_PULSE_WIDTH, hertz_ = 50, bits_ = 10;
  int low_ = DEFAULT_uS_LOW, high_ = DEFAULT_uS_HIGH;
};
