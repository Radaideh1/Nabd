// SPDX-License-Identifier: GPL-3.0-or-later
// The weight on a load cell, from an HX711 over two pins.

class HX711 {
public:
  HX711() { }
  void begin(byte data, byte clock, byte gain = 128) {
    data_ = data;
    clock_ = clock;
    pinMode(clock_, OUTPUT);
    pinMode(data_, INPUT_PULLUP);
    set_gain(gain);
  }
  bool is_ready() { return digitalRead(data_) == LOW; }
  void wait_ready(unsigned long pause = 0) {
    while (!is_ready()) delay(pause > 0 ? pause : 1);
  }
  bool wait_ready_retry(int retries = 3, unsigned long pause = 0) {
    for (int i = 0; i < retries; i++) {
      if (is_ready()) return true;
      delay(pause);
    }
    return false;
  }
  bool wait_ready_timeout(unsigned long timeout = 1000, unsigned long pause = 0) {
    unsigned long start = millis();
    while (millis() - start < timeout) {
      if (is_ready()) return true;
      delay(pause > 0 ? pause : 1);
    }
    return false;
  }
  void set_gain(byte gain = 128) { pulses_ = gain == 32 ? 2 : gain == 64 ? 3 : 1; } // from the next value on

  long read() {
    wait_ready();
    long value = 0;
    noInterrupts();
    for (int i = 0; i < 24; i++) {
      pulse();
      value = value << 1 | digitalRead(data_);
      delayMicroseconds(1);
    }
    for (int i = 0; i < pulses_; i++) pulse();
    interrupts();
    return value & 0x800000 ? value - 0x1000000 : value;
  }
  long read_average(byte times = 10) {
    long sum = 0;
    for (byte i = 0; i < times; i++) sum += read() / times;
    return sum;
  }
  double get_value(byte times = 1) { return read_average(times) - offset_; }
  float get_units(byte times = 1) { return get_value(times) / scale_; }

  void tare(byte times = 10) { set_offset(read_average(times)); }
  void set_scale(float scale = 1) { scale_ = scale; }
  float get_scale() { return scale_; }
  void set_offset(long offset = 0) { offset_ = offset; }
  long get_offset() { return offset_; }

  void power_down() {
    digitalWrite(clock_, LOW);
    digitalWrite(clock_, HIGH);
  }
  void power_up() { digitalWrite(clock_, LOW); }

private:
  void pulse() {
    digitalWrite(clock_, HIGH);
    delayMicroseconds(1);
    digitalWrite(clock_, LOW);
  }
  byte data_ = 0, clock_ = 0, pulses_ = 1;
  float scale_ = 1;
  long offset_ = 0;
};
