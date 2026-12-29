// SPDX-License-Identifier: GPL-3.0-or-later
// A controller: it changes `output` until `input` is what `setpoint` says. Written
// anew after the documentation of the library with this name.

#define AUTOMATIC 1
#define MANUAL 0
#define DIRECT 0
#define REVERSE 1
#define P_ON_M 0
#define P_ON_E 1

class PID {
public:
  PID(double *input, double *output, double *setpoint, double kp, double ki, double kd, int proportionalOn, int direction) : input_(input), output_(output), setpoint_(setpoint), direction_(direction) {
    SetTunings(kp, ki, kd, proportionalOn);
    last_ = millis() - period_;
  }
  PID(double *input, double *output, double *setpoint, double kp, double ki, double kd, int direction) : input_(input), output_(output), setpoint_(setpoint), direction_(direction) {
    SetTunings(kp, ki, kd, P_ON_E);
    last_ = millis() - period_;
  }

  // Call it in each loop(). True if a period was over, so that it calculated.
  bool Compute() {
    unsigned long now = millis();
    if (!automatic_ || now - last_ < period_) return false;
    last_ = now;
    double sign = direction_ == REVERSE ? -1 : 1, seconds = period_ / 1000.0;
    double error = *setpoint_ - *input_, change = *input_ - lastInput_;
    sum_ += sign * ki_ * seconds * error;
    if (onMeasurement_) sum_ -= sign * kp_ * change;
    sum_ = limited(sum_); // so that it does not grow while the output is at its limit
    double result = sum_ - sign * kd_ * change / seconds;
    if (!onMeasurement_) result += sign * kp_ * error;
    *output_ = limited(result);
    lastInput_ = *input_;
    return true;
  }

  void SetMode(int mode) {
    if (mode == AUTOMATIC && !automatic_) { // goes on from the output as it is
      sum_ = limited(*output_);
      lastInput_ = *input_;
    }
    automatic_ = mode == AUTOMATIC;
  }
  void SetOutputLimits(double low, double high) {
    if (low >= high) return;
    low_ = low;
    high_ = high;
    if (!automatic_) return;
    *output_ = limited(*output_);
    sum_ = limited(sum_);
  }
  void SetTunings(double kp, double ki, double kd, int proportionalOn) {
    if (kp < 0 || ki < 0 || kd < 0) return;
    kp_ = kp;
    ki_ = ki;
    kd_ = kd;
    onMeasurement_ = proportionalOn == P_ON_M;
  }
  void SetTunings(double kp, double ki, double kd) { SetTunings(kp, ki, kd, onMeasurement_ ? P_ON_M : P_ON_E); }
  void SetSampleTime(int milliseconds) {
    if (milliseconds > 0) period_ = milliseconds;
  }
  void SetControllerDirection(int direction) { direction_ = direction; }

  double GetKp() { return kp_; }
  double GetKi() { return ki_; }
  double GetKd() { return kd_; }
  int GetMode() { return automatic_ ? AUTOMATIC : MANUAL; }
  int GetDirection() { return direction_; }

private:
  double limited(double value) { return value > high_ ? high_ : value < low_ ? low_ : value; }

  double *input_, *output_, *setpoint_;
  double kp_ = 0, ki_ = 0, kd_ = 0, sum_ = 0, lastInput_ = 0, low_ = 0, high_ = 255;
  int direction_;
  bool onMeasurement_ = false, automatic_ = false;
  unsigned long last_, period_ = 100;
};
