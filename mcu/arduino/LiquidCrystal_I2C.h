// SPDX-License-Identifier: GPL-3.0-or-later
// An LCD with letters behind a PCF8574: two bytes with four bits each, over I2C.
#include <Wire.h>
#include <__lcd.h>

#define LCD_BACKLIGHT 0x08
#define LCD_NOBACKLIGHT 0x00

class LiquidCrystal_I2C : public __Letters {
public:
  LiquidCrystal_I2C(uint8_t address, uint8_t columns, uint8_t rows) : address_(address) {
    columns_ = columns;
    rows_ = rows;
  }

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
    begin_(0x20 | (rows > 1 ? 0x08 : size));
  }

  void backlight() { setBacklight(1); }
  void noBacklight() { setBacklight(0); }
  void setBacklight(uint8_t on) {
    light_ = on ? LCD_BACKLIGHT : LCD_NOBACKLIGHT;
    wires_(0);
  }

protected:
  void send_(uint8_t value, int isLetter) {
    half_((value & 0xF0) | isLetter);
    half_((value << 4 & 0xF0) | isLetter);
  }

private:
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
  uint8_t address_;
  int light_ = 0;
};
