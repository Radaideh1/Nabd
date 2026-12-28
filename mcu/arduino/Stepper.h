// SPDX-License-Identifier: GPL-3.0-or-later
// Stepper motors at two or four pins. step() waits until the motor is there.

class Stepper {
public:
  Stepper(int steps, int pin1, int pin2) : steps_(steps), count_(2) { begin(pin1, pin2, -1, -1); }
  Stepper(int steps, int pin1, int pin2, int pin3, int pin4) : steps_(steps), count_(4) { begin(pin1, pin2, pin3, pin4); }

  // Turns in a minute
  void setSpeed(long speed) { wait_ = speed > 0 ? 60000000L / steps_ / speed : 0; }

  void step(int number) {
    int left = abs(number);
    while (left > 0) {
      unsigned long now = micros();
      if (now - last_ < wait_) {
        delayMicroseconds(wait_ - (now - last_));
        continue;
      }
      last_ = now;
      at_ = (at_ + (number > 0 ? 1 : steps_ - 1)) % steps_;
      show(at_ % 4);
      left--;
    }
  }
  int version() { return 5; }

private:
  void begin(int pin1, int pin2, int pin3, int pin4) {
    pins_[0] = pin1, pins_[1] = pin2, pins_[2] = pin3, pins_[3] = pin4;
    for (int i = 0; i < count_; i++) pinMode(pins_[i], OUTPUT);
  }
  void show(int phase) {
    if (count_ == 2) {
      digitalWrite(pins_[0], phase == 1 || phase == 2);
      digitalWrite(pins_[1], phase == 0 || phase == 1);
      return;
    }
    digitalWrite(pins_[0], phase == 0 || phase == 3);
    digitalWrite(pins_[1], phase == 1 || phase == 2);
    digitalWrite(pins_[2], phase == 0 || phase == 1);
    digitalWrite(pins_[3], phase == 2 || phase == 3);
  }

  int steps_, count_, at_ = 0;
  int pins_[4];
  unsigned long wait_ = 0, last_ = 0;
};
