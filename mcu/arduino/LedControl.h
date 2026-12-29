// SPDX-License-Identifier: GPL-3.0-or-later
// LEDs with a MAX7219: 8 x 8 dots or eight digits for each, up to eight in a row.

#include <__shift.h>

// The segments of 0 to F, then of the other letters that can be shown.
const uint8_t __maxDigits[] = {0x7E, 0x30, 0x6D, 0x79, 0x33, 0x5B, 0x5F, 0x70, 0x7F, 0x7B, 0x77, 0x1F, 0x0D, 0x3D, 0x4F, 0x47};

class LedControl {
public:
  LedControl(int data, int clock, int select, int count = 1) : data_(data), clock_(clock), select_(select), count_(count < 1 || count > 8 ? 8 : count) {
    pinMode(data_, OUTPUT);
    pinMode(clock_, OUTPUT);
    pinMode(select_, OUTPUT);
    digitalWrite(select_, HIGH);
    for (int i = 0; i < count_; i++) {
      send_(i, 15, 0);
      setScanLimit(i, 7);
      send_(i, 9, 0);
      clearDisplay(i);
      shutdown(i, true); // until the program wakes it up
    }
  }
  int getDeviceCount() { return count_; }
  void shutdown(int chip, bool off) { send_(chip, 12, off ? 0 : 1); }
  void setScanLimit(int chip, int limit) {
    if (limit >= 0 && limit < 8) send_(chip, 11, limit);
  }
  void setIntensity(int chip, int intensity) {
    if (intensity >= 0 && intensity < 16) send_(chip, 10, intensity);
  }
  void clearDisplay(int chip) {
    for (int row = 0; row < 8; row++) setRow(chip, row, 0);
  }
  void setLed(int chip, int row, int column, boolean on) {
    if (!is_(chip) || row < 0 || row > 7 || column < 0 || column > 7) return;
    uint8_t now = rows_[chip * 8 + row], bit = 0x80 >> column;
    setRow(chip, row, on ? now | bit : now & ~bit);
  }
  void setRow(int chip, int row, byte value) {
    if (!is_(chip) || row < 0 || row > 7) return;
    rows_[chip * 8 + row] = value;
    send_(chip, row + 1, value);
  }
  void setColumn(int chip, int column, byte value) {
    for (int row = 0; row < 8; row++) setLed(chip, row, column, value >> (7 - row) & 1);
  }
  void setDigit(int chip, int digit, byte value, boolean point) {
    if (value < 16) setRow(chip, digit, __maxDigits[value] | (point ? 0x80 : 0));
  }
  void setChar(int chip, int digit, char value, boolean point) { setRow(chip, digit, shape_(value) | (point ? 0x80 : 0)); }

private:
  bool is_(int chip) { return chip >= 0 && chip < count_; }
  uint8_t shape_(char c) {
    if (c >= 0 && c < 16) return __maxDigits[c];
    if (c >= '0' && c <= '9') return __maxDigits[c - '0'];
    if (c >= 'a' && c <= 'f') return __maxDigits[c - 'a' + 10];
    if (c >= 'A' && c <= 'F') return __maxDigits[c - 'A' + 10];
    switch (c) {
    case '-': return 0x01;
    case '_': return 0x08;
    case '.': case ',': return 0x80;
    case 'H': case 'h': return 0x37;
    case 'L': case 'l': return 0x0E;
    case 'P': case 'p': return 0x67;
    default: return 0;
    }
  }
  // Two bytes for each chip in the row; those that are not meant get nothing to do.
  void send_(int chip, uint8_t place, uint8_t value) {
    if (!is_(chip)) return;
    digitalWrite(select_, LOW);
    for (int i = count_ - 1; i >= 0; i--) {
      shiftOut(data_, clock_, MSBFIRST, i == chip ? place : 0);
      shiftOut(data_, clock_, MSBFIRST, i == chip ? value : 0);
    }
    digitalWrite(select_, HIGH);
  }
  int data_, clock_, select_, count_;
  uint8_t rows_[64];
};
