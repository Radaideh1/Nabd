// SPDX-License-Identifier: GPL-3.0-or-later
// An LCD with letters behind a PCF8574: two bytes with four bits each, over I2C.
#include <Wire.h>
#include <Print.h>

#define LCD_5x8DOTS 0x00
#define LCD_5x10DOTS 0x04
#define LCD_BACKLIGHT 0x08
#define LCD_NOBACKLIGHT 0x00

class LiquidCrystal_I2C : public Print {
public:
  LiquidCrystal_I2C(uint8_t address, uint8_t columns, uint8_t rows) : address_(address), columns_(columns), rows_(rows) { }

  void init() {
    Wire.begin();
    begin(columns_, rows_);
  }
  void begin() { init(); }
  void begin(uint8_t columns, uint8_t rows, uint8_t size = LCD_5x8DOTS) {
    columns_ = columns;
    rows_ = rows;
    delay(50);  // it needs this time after its power came
    wires_(light_);
    // Three times 3 brings it to 8 wires from every state, the 2 to 4 wires.
    half_(0x30);
    delayMicroseconds(4500);
    half_(0x30);
    delayMicroseconds(4500);
    half_(0x30);
    delayMicroseconds(150);
    half_(0x20);
    command(0x20 | (rows > 1 ? 0x08 : size));
    control_ = 0x04;
    command(0x08 | control_);
    clear();
    mode_ = 0x02;
    command(0x04 | mode_);
    home();
  }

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

  void backlight() { setBacklight(1); }
  void noBacklight() { setBacklight(0); }
  void setBacklight(uint8_t on) {
    light_ = on ? LCD_BACKLIGHT : LCD_NOBACKLIGHT;
    wires_(0);
  }
  void command(uint8_t value) { send_(value, 0); }

private:
  void change_(int bit, bool on) {
    control_ = on ? control_ | bit : control_ & ~bit;
    command(0x08 | control_);
  }
  void send_(uint8_t value, int isLetter) {
    half_((value & 0xF0) | isLetter);
    half_((value << 4 & 0xF0) | isLetter);
  }
  // The display takes the four bits when the wire "enable" goes LOW.
  void half_(int value) {
    wires_(value);
    wires_(value | 0x04);
    delayMicroseconds(1);
    wires_(value);
    delayMicroseconds(50);
  }
  void wires_(int value) {
    Wire.beginTransmission(address_);
    Wire.write(value | light_);
    Wire.endTransmission();
  }
  uint8_t address_, columns_, rows_;
  int light_ = 0, control_ = 0, mode_ = 0x02;
};
