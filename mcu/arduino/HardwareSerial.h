// SPDX-License-Identifier: GPL-3.0-or-later
// Serial data on two wires: Serial1 and Serial2 at any two pins. RX of the board
// belongs to TX of the other side, and TX to RX.
#include <Print.h>

int __ports = 2; // the numbers of the hardware; those of SoftwareSerial come after them

class HardwareSerial : public Print {
public:
  HardwareSerial(int number) : number_(number) { }
  HardwareSerial(int rx, int tx, bool inverted = false) : rx_(rx), tx_(tx) { number_ = ++__ports; } // SoftwareSerial

  void begin(unsigned long baud, uint32_t config = SERIAL_8N1, int rx = -1, int tx = -1, bool inverted = false, unsigned long timeout = 20000) {
    if (rx >= 0) rx_ = rx;
    if (tx >= 0) tx_ = tx;
    baud_ = baud;
    config_ = config;
    __uartBegin(number_, baud_, config_, rx_, tx_);
  }
  void end() { __uartEnd(number_); }
  bool setPins(int rx, int tx, int cts = -1, int rts = -1) {
    if (rx >= 0) rx_ = rx;
    if (tx >= 0) tx_ = tx;
    return baud_ == 0 || __uartBegin(number_, baud_, config_, rx_, tx_);
  }
  void updateBaudRate(unsigned long baud) { begin(baud, config_); }
  uint32_t baudRate() { return baud_; }
  size_t setRxBufferSize(size_t size) {
    __uartSize(number_, size);
    return size;
  }
  size_t setTxBufferSize(size_t size) { return size; }
  bool listen() { return true; } // of SoftwareSerial: all of them listen all the time

  int available() { return __uartCount(number_); }
  int availableForWrite() { return 128; }
  int read() { return __uartRead(number_, false); }
  int peek() { return __uartRead(number_, true); }
  size_t read(uint8_t *to, size_t count) {
    size_t done = 0;
    while (done < count && available()) to[done++] = read();
    return done;
  }
  void flush() { __uartFlush(number_); }
  using Print::write;
  size_t write(uint8_t value) {
    __uartWrite(number_, value);
    return 1;
  }

  // These wait for more, but not longer than the timeout.
  void setTimeout(unsigned long milliseconds) { timeout_ = milliseconds; }
  unsigned long getTimeout() { return timeout_; }
  size_t readBytes(uint8_t *to, size_t count) {
    size_t done = 0;
    while (done < count && __uartWait(number_, timeout_)) to[done++] = read();
    return done;
  }
  size_t readBytesUntil(char end, uint8_t *to, size_t count) {
    size_t done = 0;
    while (done < count && __uartWait(number_, timeout_)) {
      int next = read();
      if (next == end) break;
      to[done++] = next;
    }
    return done;
  }
  String readString() {
    String text;
    while (__uartWait(number_, timeout_)) text += (char)read();
    return text;
  }
  String readStringUntil(char end) {
    String text;
    while (__uartWait(number_, timeout_)) {
      char next = read();
      if (next == end) break;
      text += next;
    }
    return text;
  }
  long parseInt() { return parseFloat__(false); }
  float parseFloat() { return parseFloat__(true); }
  bool find(const char *text) {
    size_t length = strlen(text), done = 0;
    while (done < length && __uartWait(number_, timeout_)) {
      char next = read();
      if (next == text[done]) done++;
      else done = next == text[0] ? 1 : 0;
    }
    return done == length;
  }

private:
  double parseFloat__(bool point) {
    String text;
    while (__uartWait(number_, timeout_)) {
      char next = peek();
      if (!isDigit(next) && !(next == '-' && text.length() == 0) && !(next == '.' && point && text.length() > 0)) {
        if (text.length() > 0 && text != "-") break;
        text = "";
      } else {
        text += next;
      }
      read();
    }
    return text.toDouble();
  }
  int number_ = 0;
  int rx_ = -1, tx_ = -1;
  unsigned long baud_ = 0, timeout_ = 1000;
  uint32_t config_ = 0;
};

typedef HardwareSerial Stream;

HardwareSerial __serial0(0);
HardwareSerial Serial1(1);
#if defined(CONFIG_IDF_TARGET_ESP32) || defined(CONFIG_IDF_TARGET_ESP32S3)
HardwareSerial Serial2(2);
#endif
