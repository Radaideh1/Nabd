// SPDX-License-Identifier: GPL-3.0-or-later
// Matrices with 8 x 8 dots and a MAX7219 for each, in a row. Column 0 is on the
// right, row 0 is at the top.
#include <SPI.h>
#include <__dots.h>

#define ROW_SIZE 8
#define COL_SIZE 8

class MD_MAX72XX {
public:
  // On real modules this says how their dots are wired. A wrong one mirrors or turns
  // the picture there; the ones in the simulator fit all of them.
  enum moduleType_t { GENERIC_HW, FC16_HW, PAROLA_HW, ICSTATION_HW, DR0CR0RR0_HW, DR0CR0RR1_HW, DR0CR1RR0_HW, DR0CR1RR1_HW, DR1CR0RR0_HW, DR1CR0RR1_HW, DR1CR1RR0_HW, DR1CR1RR1_HW };
  enum controlRequest_t { SHUTDOWN, SCANLIMIT, INTENSITY, TEST, DECODE, UPDATE, WRAPAROUND };
  enum controlValue_t { OFF, ON };
  enum transformType_t { TSL, TSR, TSU, TSD, TINV };

  MD_MAX72XX(moduleType_t type, uint8_t select, uint8_t count = 1) { use_(-1, -1, select, count); }
  MD_MAX72XX(moduleType_t type, uint8_t data, uint8_t clock, uint8_t select, uint8_t count) { use_(data, clock, select, count); }

  bool begin() {
    if (data_ >= 0) SPI.begin(clock_, -1, data_);
    else SPI.begin();
    pinMode(select_, OUTPUT);
    digitalWrite(select_, HIGH);
    all_(15, 0);
    all_(11, 7);
    all_(10, 7);
    all_(9, 0);
    changed_ = 0xFF;
    flush_();
    all_(12, 1);
    return true;
  }
  bool control(controlRequest_t what, int value) {
    switch (what) {
    case SHUTDOWN: all_(12, value == ON ? 0 : 1); break;
    case SCANLIMIT: all_(11, value & 7); break;
    case INTENSITY: all_(10, value & 15); break;
    case TEST: all_(15, value == ON ? 1 : 0); break;
    case UPDATE:
      auto_ = value == ON;
      if (auto_) flush_();
      break;
    default: break;
    }
    return true;
  }
  uint8_t getDeviceCount() { return count_; }
  uint16_t getColumnCount() { return count_ * 8; }

  void clear() {
    for (int i = 0; i < count_ * 8; i++) put_(i, 0);
    show_();
  }
  bool setPoint(uint8_t row, uint16_t column, bool on) {
    if (row > 7 || column >= count_ * 8) return false;
    put_(column, on ? columns_[column] | 1 << row : columns_[column] & ~(1 << row));
    show_();
    return true;
  }
  bool getPoint(uint8_t row, uint16_t column) { return row < 8 && column < count_ * 8 && (columns_[column] >> row & 1); }
  bool setColumn(uint16_t column, uint8_t value) {
    if (column >= count_ * 8) return false;
    put_(column, value);
    show_();
    return true;
  }
  uint8_t getColumn(uint16_t column) { return column < count_ * 8 ? columns_[column] : 0; }
  bool setRow(uint8_t row, uint8_t value) {
    if (row > 7) return false;
    for (int i = 0; i < count_ * 8; i++) put_(i, value >> (i % 8) & 1 ? columns_[i] | 1 << row : columns_[i] & ~(1 << row));
    show_();
    return true;
  }
  // Its left side is at this column. Returns how many columns it needs.
  uint8_t setChar(uint16_t column, uint16_t letter) {
    uint8_t dots[8];
    int width = getChar(letter, 8, dots);
    for (int i = 0; i < width; i++)
      if (column - i >= 0 && column - i < count_ * 8) put_(column - i, dots[i]);
    show_();
    return width;
  }
  // The columns of a letter from left to right, without empty ones at its sides.
  uint8_t getChar(uint16_t letter, uint8_t size, uint8_t *dots) {
    if (letter == ' ') {
      dots[0] = dots[1] = 0;
      return 2;
    }
    int at = (letter > 32 && letter < 127 ? letter - 32 : letter == 176 || letter == 248 ? 95 : 96) * 5, from = 0, to = 4;
    while (from < to && __gfxLetters[at + from] == 0) from++;
    while (to > from && __gfxLetters[at + to] == 0) to--;
    for (int i = from; i <= to; i++) dots[i - from] = __gfxLetters[at + i];
    return to - from + 1;
  }
  bool transform(transformType_t how) {
    int last = count_ * 8 - 1;
    if (how == TSL) for (int i = last; i >= 0; i--) put_(i, i > 0 ? columns_[i - 1] : 0);
    else if (how == TSR) for (int i = 0; i <= last; i++) put_(i, i < last ? columns_[i + 1] : 0);
    else for (int i = 0; i <= last; i++) put_(i, how == TSU ? columns_[i] >> 1 : how == TSD ? columns_[i] << 1 : ~columns_[i]);
    show_();
    return true;
  }
  void update() { flush_(); }
  void update(controlValue_t on) { control(UPDATE, on); }

private:
  void use_(int data, int clock, uint8_t select, uint8_t count) {
    data_ = data;
    clock_ = clock;
    select_ = select;
    count_ = count < 1 ? 1 : count > 16 ? 16 : count;
  }
  void put_(int column, uint8_t value) {
    changed_ |= columns_[column] ^ value;
    columns_[column] = value;
  }
  void show_() {
    if (auto_) flush_();
  }
  // Only the rows that changed.
  void flush_() {
    for (int row = 0; row < 8; row++) {
      if (!(changed_ >> row & 1)) continue;
      for (int chip = 0; chip < count_; chip++) {
        int value = 0, at = chip * 8;
        for (int i = 0; i < 8; i++) value |= (columns_[at + i] >> row & 1) << i;
        out_[2 * (count_ - 1 - chip)] = row + 1;
        out_[2 * (count_ - 1 - chip) + 1] = value;
      }
      send_();
    }
    changed_ = 0;
  }
  void all_(uint8_t place, uint8_t value) {
    for (int i = 0; i < count_; i++) {
      out_[2 * i] = place;
      out_[2 * i + 1] = value;
    }
    send_();
  }
  void send_() {
    SPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));
    digitalWrite(select_, LOW);
    SPI.writeBytes(out_, 2 * count_);
    digitalWrite(select_, HIGH);
    SPI.endTransaction();
  }
  int data_, clock_;
  uint8_t select_, count_, changed_ = 0;
  bool auto_ = true;
  uint8_t columns_[128];
  uint8_t out_[32];
};
