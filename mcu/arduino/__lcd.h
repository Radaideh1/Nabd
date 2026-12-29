// SPDX-License-Identifier: GPL-3.0-or-later
// What all LCDs with letters have in common. How a byte gets there is theirs.
#include <Print.h>

#define LCD_5x8DOTS 0x00
#define LCD_5x10DOTS 0x04

class __Letters : public Print {
public:
  void clear() {
    command(0x01);
    delayMicroseconds(2000);
  }
  void home() {
    command(0x02);
    delayMicroseconds(2000);
  }
  void setCursor(uint8_t column, uint8_t row) {
    if (row >= rows_) row = rows_ - 1;
    command(0x80 | (column + (row % 2 ? 0x40 : 0) + (row > 1 ? columns_ : 0)));
  }
  size_t write(uint8_t value) {
    send_(value, 1);
    return 1;
  }
  // One of eight letters of your own: eight rows with five dots.
  void createChar(uint8_t number, const uint8_t *rows) {
    command(0x40 | (number & 7) << 3);
    for (int i = 0; i < 8; i++) write(rows[i]);
  }

  void display() { change_(0x04, true); }
  void noDisplay() { change_(0x04, false); }
  void cursor() { change_(0x02, true); }
  void noCursor() { change_(0x02, false); }
  void blink() { change_(0x01, true); }
  void noBlink() { change_(0x01, false); }
  void scrollDisplayLeft() { command(0x18); }
  void scrollDisplayRight() { command(0x1C); }
  void leftToRight() { command(0x04 | (mode_ |= 0x02)); }
  void rightToLeft() { command(0x04 | (mode_ &= ~0x02)); }
  void autoscroll() { command(0x04 | (mode_ |= 0x01)); }
  void noAutoscroll() { command(0x04 | (mode_ &= ~0x01)); }
  void command(uint8_t value) { send_(value, 0); }

protected:
  // After the first bytes, which say how many wires there are.
  void begin_(uint8_t function) {
    command(function);
    control_ = 0x04;
    command(0x08 | control_);
    clear();
    mode_ = 0x02;
    command(0x04 | mode_);
    home();
  }
  virtual void send_(uint8_t value, int isLetter) { }
  uint8_t columns_ = 16, rows_ = 1;

private:
  void change_(int bit, bool on) {
    control_ = on ? control_ | bit : control_ & ~bit;
    command(0x08 | control_);
  }
  int control_ = 0, mode_ = 0x02;
};
