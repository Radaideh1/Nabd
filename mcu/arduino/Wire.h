// SPDX-License-Identifier: GPL-3.0-or-later
// I2C: many chips on two wires.

#define I2C_BUFFER_LENGTH 128
#define BUFFER_LENGTH 128

class TwoWire {
public:
  TwoWire(int bus) : bus_(bus) { }

  bool setPins(int sda, int scl) {
    sda_ = sda;
    scl_ = scl;
    return true;
  }
  bool begin() { return __wireBegin(bus_, sda_, scl_); }
  bool begin(int sda, int scl, uint32_t frequency = 0) {
    setPins(sda, scl);
    if (frequency > 0) clock_ = frequency;
    return begin();
  }
  void end() { }

  bool setClock(uint32_t frequency) {
    clock_ = frequency;
    return true;
  }
  uint32_t getClock() { return clock_; }
  void setTimeOut(uint16_t milliseconds) { timeout_ = milliseconds; }
  uint16_t getTimeOut() { return timeout_; }

  void beginTransmission(int address) {
    address_ = address;
    given_ = 0;
  }
  size_t write(uint8_t value) {
    if (given_ >= 128) return 0;
    out_[given_++] = value;
    return 1;
  }
  size_t write(const uint8_t *values, size_t count) {
    size_t done = 0;
    while (done < count && write(values[done])) done++;
    return done;
  }
  size_t write(const char *text) { return write((const uint8_t *)text, strlen(text)); }
  // 0: all is well, 2: nobody has this address, 3: a byte was refused, 5: the wires are not high
  uint8_t endTransmission(bool stop = true) {
    int result = __wireExchange(bus_, clock_, address_, out_, given_, in_, 0, stop);
    given_ = 0;
    return result < 0 ? -result : 0;
  }

  size_t requestFrom(int address, size_t count, bool stop = true) {
    next_ = 0;
    int result = __wireExchange(bus_, clock_, address, out_, 0, in_, count > 128 ? 128 : count, stop);
    count_ = result < 0 ? 0 : result;
    return count_;
  }
  int available() { return count_ - next_; }
  int read() { return next_ < count_ ? in_[next_++] : -1; }
  int peek() { return next_ < count_ ? in_[next_] : -1; }
  size_t readBytes(uint8_t *to, size_t count) {
    size_t done = 0;
    while (done < count && next_ < count_) to[done++] = in_[next_++];
    return done;
  }
  void flush() { }

private:
  int bus_;
  int sda_ = -1, scl_ = -1;
  uint32_t clock_ = 100000;
  uint16_t timeout_ = 50;
  int address_ = 0;
  int given_ = 0, count_ = 0, next_ = 0;
  uint8_t out_[128], in_[128];
};

TwoWire Wire(0);
TwoWire Wire1(1);
