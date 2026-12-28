// SPDX-License-Identifier: GPL-3.0-or-later
// Stepper motors that start and stop softly, while the program does other things.
// The time between two steps follows from the way that is left: v * v = 2 * a * s.

class AccelStepper {
public:
  enum MotorInterfaceType { FUNCTION = 0, DRIVER = 1, FULL2WIRE = 2, FULL3WIRE = 3, FULL4WIRE = 4, HALF3WIRE = 6, HALF4WIRE = 8 };

  AccelStepper(uint8_t interface = 4, uint8_t pin1 = 2, uint8_t pin2 = 3, uint8_t pin3 = 4, uint8_t pin4 = 5, bool enable = true) : interface_(interface) {
    pins_[0] = pin1, pins_[1] = pin2, pins_[2] = pin3, pins_[3] = pin4;
    for (int i = 0; i < 4; i++) inverted_[i] = false;
    if (enable) enableOutputs();
  }

  void moveTo(long absolute) {
    if (target_ == absolute) return;
    target_ = absolute;
    if (speed_ == 0) starts_ = true;
    begin();
  }
  void move(long relative) { moveTo(position_ + relative); }
  long distanceToGo() { return target_ - position_; }
  long targetPosition() { return target_; }
  long currentPosition() { return position_; }
  void setCurrentPosition(long position) {
    target_ = position_ = position;
    speed_ = 0;
    wait_ = 0;
  }

  void setMaxSpeed(float speed) {
    most_ = fabs(speed);
    begin();
  }
  float maxSpeed() { return most_; }
  void setAcceleration(float acceleration) {
    if (acceleration == 0) return;
    acceleration_ = fabs(acceleration);
    begin();
  }
  float acceleration() { return acceleration_; }
  void setSpeed(float speed) {
    speed_ = constrain(speed, -most_, most_);
    wait_ = speed_ == 0 ? 0 : (unsigned long)(1000000.0 / fabs(speed_));
  }
  float speed() { return speed_; }

  // To be called as often as possible: does one step if it is time for it.
  bool run() {
    if (runSpeed()) plan();
    return speed_ != 0 || target_ != position_;
  }
  bool runSpeed() {
    if (wait_ == 0) return false;
    unsigned long now = micros();
    if (now - last_ < wait_) return false;
    last_ = now;
    starts_ = false;
    position_ += speed_ > 0 ? 1 : -1;
    step(position_);
    return true;
  }
  bool runSpeedToPosition() {
    if (target_ == position_) return false;
    speed_ = target_ > position_ ? fabs(speed_) : -fabs(speed_);
    return runSpeed();
  }
  void runToPosition() {
    while (run()) delayMicroseconds(1);
  }
  void runToNewPosition(long position) {
    moveTo(position);
    runToPosition();
  }
  void stop() {
    if (speed_ == 0) return;
    long way = (long)(speed_ * speed_ / (2 * acceleration_)) + 1;
    move(speed_ > 0 ? way : -way);
  }
  bool isRunning() { return speed_ != 0 || target_ != position_; }

  void disableOutputs() {
    if (interface_ != DRIVER)
      for (int i = 0; i < count(); i++) digitalWrite(pins_[i], LOW);
    if (enable_ >= 0) digitalWrite(enable_, enableInverted_ ? HIGH : LOW);
  }
  void enableOutputs() {
    for (int i = 0; i < count(); i++) pinMode(pins_[i], OUTPUT);
    if (enable_ < 0) return;
    pinMode(enable_, OUTPUT);
    digitalWrite(enable_, enableInverted_ ? LOW : HIGH);
  }
  void setEnablePin(uint8_t pin = 0xFF) {
    enable_ = pin == 0xFF ? -1 : pin;
    enableOutputs();
  }
  void setMinPulseWidth(unsigned int microseconds) { width_ = microseconds; }
  void setPinsInverted(bool direction = false, bool step = false, bool enable = false) {
    inverted_[0] = step, inverted_[1] = direction, enableInverted_ = enable;
  }
  void setPinsInverted(bool pin1, bool pin2, bool pin3, bool pin4, bool enable) {
    inverted_[0] = pin1, inverted_[1] = pin2, inverted_[2] = pin3, inverted_[3] = pin4, enableInverted_ = enable;
  }

private:
  int count() { return interface_ == DRIVER || interface_ == FULL2WIRE ? 2 : 4; }

  // Before the first step everything can still change. Later the next step sees it.
  void begin() {
    if (!starts_) return;
    speed_ = 0;
    plan();
  }
  // The speed of the next step, so that it can still stop at the target.
  void plan() {
    long way = target_ - position_;
    float reach = speed_ * speed_ / (2 * acceleration_); // that it needs to stop
    if (way == 0 && reach <= 1) {
      speed_ = 0;
      wait_ = 0;
      return;
    }
    bool ahead = way > 0;
    float v = fabs(speed_);
    if (speed_ != 0 && (speed_ > 0) != ahead) { // first it has to turn back
      v = v * v - 2 * acceleration_;
      if (v > 0) go(speed_ > 0, sqrt(v));
      else go(ahead, first());
      return;
    }
    if (reach >= abs(way)) {
      v = v * v - 2 * acceleration_;
      v = v > 0 ? sqrt(v) : first();
    } else {
      v = v == 0 ? first() : sqrt(v * v + 2 * acceleration_);
    }
    go(ahead, v);
  }
  float first() { return sqrt(2 * acceleration_) * 0.7; }
  void go(bool forward, float v) {
    if (v > most_) v = most_;
    speed_ = forward ? v : -v;
    wait_ = v > 0 ? (unsigned long)(1000000.0 / v) : 0;
  }

  void write(int first, int second, int third, int fourth) {
    int levels[4] = {first, second, third, fourth};
    for (int i = 0; i < count(); i++) digitalWrite(pins_[i], levels[i] != inverted_[i]);
  }
  void step(long at) {
    int phase = at & (interface_ == HALF4WIRE ? 7 : 3);
    switch (interface_) {
    case DRIVER:
      digitalWrite(pins_[1], (speed_ > 0) != inverted_[1]);
      digitalWrite(pins_[0], !inverted_[0]);
      delayMicroseconds(width_ < 2 ? 2 : width_);
      digitalWrite(pins_[0], inverted_[0]);
      break;
    case FULL2WIRE: write(phase == 1 || phase == 2, phase == 0 || phase == 1, 0, 0); break;
    case HALF4WIRE: write(phase == 0 || phase == 1 || phase == 7, phase >= 3 && phase <= 5, phase >= 1 && phase <= 3, phase >= 5); break;
    default: write(phase == 0 || phase == 3, phase == 1 || phase == 2, phase == 0 || phase == 1, phase >= 2);
    }
  }

  uint8_t interface_;
  int pins_[4];
  bool inverted_[4];
  int enable_ = -1;
  bool enableInverted_ = false, starts_ = false;
  long position_ = 0, target_ = 0;
  float speed_ = 0, most_ = 1, acceleration_ = 1;
  unsigned long wait_ = 0, last_ = 0;
  unsigned int width_ = 1;
};
