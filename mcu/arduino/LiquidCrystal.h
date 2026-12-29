// SPDX-License-Identifier: GPL-3.0-or-later
// An LCD with letters that has a wire for each bit: four or eight of them, and RS,
// E and perhaps RW.
#include <__lcd.h>

class LiquidCrystal : public __Letters {
public:
  LiquidCrystal(uint8_t rs, uint8_t enable, uint8_t d4, uint8_t d5, uint8_t d6, uint8_t d7) { use_(rs, 255, enable, 4, d4, d5, d6, d7, 0, 0, 0, 0); }
  LiquidCrystal(uint8_t rs, uint8_t rw, uint8_t enable, uint8_t d4, uint8_t d5, uint8_t d6, uint8_t d7) { use_(rs, rw, enable, 4, d4, d5, d6, d7, 0, 0, 0, 0); }
  LiquidCrystal(uint8_t rs, uint8_t enable, uint8_t d0, uint8_t d1, uint8_t d2, uint8_t d3, uint8_t d4, uint8_t d5, uint8_t d6, uint8_t d7) { use_(rs, 255, enable, 8, d0, d1, d2, d3, d4, d5, d6, d7); }
  LiquidCrystal(uint8_t rs, uint8_t rw, uint8_t enable, uint8_t d0, uint8_t d1, uint8_t d2, uint8_t d3, uint8_t d4, uint8_t d5, uint8_t d6, uint8_t d7) { use_(rs, rw, enable, 8, d0, d1, d2, d3, d4, d5, d6, d7); }

  void begin(uint8_t columns, uint8_t rows, uint8_t size = LCD_5x8DOTS) {
    columns_ = columns;
    rows_ = rows;
    pinMode(rs_, OUTPUT);
    pinMode(enable_, OUTPUT);
    if (rw_ != 255) {
      pinMode(rw_, OUTPUT);
      digitalWrite(rw_, LOW);
    }
    for (int i = 0; i < count_; i++) pinMode(data_[i], OUTPUT);
    digitalWrite(rs_, LOW);
    digitalWrite(enable_, LOW);
    delay(50);  // it needs this time after its power came
    int function = rows > 1 ? 0x08 : size;
    if (count_ == 4) {
      // Three times 3 brings it to 8 wires from every state, the 2 to 4 wires.
      put_(3);
      delayMicroseconds(4500);
      put_(3);
      delayMicroseconds(4500);
      put_(3);
      delayMicroseconds(150);
      put_(2);
    } else {
      function |= 0x10;
      put_(0x20 | function);
      delayMicroseconds(4500);
      put_(0x20 | function);
      delayMicroseconds(150);
      put_(0x20 | function);
    }
    begin_(0x20 | function);
  }

protected:
  void send_(uint8_t value, int isLetter) {
    digitalWrite(rs_, isLetter);
    if (count_ == 4) put_(value >> 4);
    put_(value);
  }

private:
  void use_(uint8_t rs, uint8_t rw, uint8_t enable, uint8_t count, uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t e, uint8_t f, uint8_t g, uint8_t h) {
    rs_ = rs;
    rw_ = rw;
    enable_ = enable;
    count_ = count;
    data_[0] = a;
    data_[1] = b;
    data_[2] = c;
    data_[3] = d;
    data_[4] = e;
    data_[5] = f;
    data_[6] = g;
    data_[7] = h;
  }
  // The display takes the bits when E goes LOW.
  void put_(int value) {
    for (int i = 0; i < count_; i++) digitalWrite(data_[i], value >> i & 1);
    digitalWrite(enable_, HIGH);
    delayMicroseconds(1);
    digitalWrite(enable_, LOW);
    delayMicroseconds(50);
  }
  uint8_t rs_, rw_, enable_, count_;
  uint8_t data_[8];
};
