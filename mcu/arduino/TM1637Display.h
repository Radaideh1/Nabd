// SPDX-License-Identifier: GPL-3.0-or-later
// Four digits with a TM1637. It looks like I2C, but is not.
#define SEG_A 0b00000001
#define SEG_B 0b00000010
#define SEG_C 0b00000100
#define SEG_D 0b00001000
#define SEG_E 0b00010000
#define SEG_F 0b00100000
#define SEG_G 0b01000000
#define SEG_DP 0b10000000
#define DEFAULT_BIT_DELAY 100

const uint8_t __tmDigits[] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x77, 0x7C, 0x39, 0x5E, 0x79, 0x71};

class TM1637Display {
public:
  // As in the original the wires are only used from the first message on.
  TM1637Display(uint8_t clock, uint8_t data, unsigned int bitDelay = DEFAULT_BIT_DELAY) : clock_(clock), data_(data), wait_(bitDelay) { }

  // 0 to 7. It is shown with the next digits.
  void setBrightness(uint8_t brightness, bool on = true) { level_ = (brightness & 7) | (on ? 8 : 0); }
  void setSegments(const uint8_t *segments, uint8_t length = 4, uint8_t place = 0) {
    begin_();
    start_();
    put_(0x40);
    stop_();
    start_();
    put_(0xC0 | (place & 3));
    for (int i = 0; i < length; i++) put_(segments[i]);
    stop_();
    start_();
    put_(0x80 | level_);
    stop_();
  }
  void clear() {
    uint8_t none[4] = {0, 0, 0, 0};
    setSegments(none);
  }
  void showNumberDec(int number, bool leadingZeros = false, uint8_t length = 4, uint8_t place = 0) { showNumberDecEx(number, 0, leadingZeros, length, place); }
  // A bit of `dots` for each digit; 0b01000000 is the colon.
  void showNumberDecEx(int number, uint8_t dots = 0, bool leadingZeros = false, uint8_t length = 4, uint8_t place = 0) {
    show_(number < 0 ? -number : number, 10, number < 0, dots, leadingZeros, length, place);
  }
  void showNumberHexEx(uint16_t number, uint8_t dots = 0, bool leadingZeros = false, uint8_t length = 4, uint8_t place = 0) { show_(number, 16, false, dots, leadingZeros, length, place); }
  static uint8_t encodeDigit(uint8_t digit) { return __tmDigits[digit & 15]; }

private:
  void show_(unsigned int number, int base, bool isNegative, uint8_t dots, bool zeros, uint8_t length, uint8_t place) {
    uint8_t digits[4] = {0, 0, 0, 0};
    if (length > 4) length = 4;
    for (int i = length - 1; i >= 0; i--) {
      if (number > 0 || i == length - 1 || zeros) digits[i] = __tmDigits[number % base];
      else if (isNegative) {
        digits[i] = SEG_G;
        isNegative = false;
      }
      number /= base;
    }
    for (int i = 0; i < 4; i++)
      if (dots & (0x80 >> i)) digits[i] |= 0x80;
    setSegments(digits, length, place);
  }
  // Both wires are only pulled to LOW; the module has resistors that hold them HIGH.
  void begin_() {
    if (begun_) return;
    begun_ = true;
    pinMode(clock_, INPUT);
    pinMode(data_, INPUT);
  }
  void low_(uint8_t pin) { pinMode(pin, OUTPUT); }
  void high_(uint8_t pin) { pinMode(pin, INPUT); }
  void pause_() { delayMicroseconds(wait_); }
  void start_() {
    low_(data_);
    pause_();
  }
  void stop_() {
    low_(data_);
    pause_();
    high_(clock_);
    pause_();
    high_(data_);
    pause_();
  }
  void put_(uint8_t value) {
    for (int i = 0; i < 8; i++) {
      low_(clock_);
      pause_();
      if (value & 1) high_(data_);
      else low_(data_);
      pause_();
      high_(clock_);
      pause_();
      value >>= 1;
    }
    low_(clock_);
    high_(data_);
    pause_();
    high_(clock_);
    pause_();
    if (digitalRead(data_) != LOW) __remark("No TM1637 answers. Are CLK and DIO swapped, or is its supply missing?");
    else low_(data_);
    pause_();
    low_(clock_);
    pause_();
  }
  uint8_t clock_, data_, level_ = 15;
  unsigned int wait_;
  bool begun_ = false;
};
