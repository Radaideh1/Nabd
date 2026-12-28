// SPDX-License-Identifier: GPL-3.0-or-later
// Everything that can show texts. A class made from it only has to say what
// write() does with one character.

class Print {
public:
  virtual size_t write(uint8_t value) { return 0; }
  size_t write(const uint8_t *values, size_t count) {
    size_t done = 0;
    while (done < count && write(values[done])) done++;
    return done;
  }
  size_t write(const char *text) { return write((const uint8_t *)text, strlen(text)); }

  size_t print(const String &text) {
    unsigned int count = text.length();
    for (unsigned int i = 0; i < count; i++) write((uint8_t)text.charAt(i));
    return count;
  }
  size_t print(const char *text) {
    size_t count = strlen(text);
    for (size_t i = 0; i < count; i++) write((uint8_t)text[i]);
    return count;
  }
  size_t print(int value, int base = 10) { return __based(String(value, base)); } // also for bool and uint8_t
  size_t print(char letter) { return write((uint8_t)letter); }
  size_t print(unsigned int value, int base = 10) { return __based(String(value, base)); }
  size_t print(long long value, int base = 10) { return __based(String(value, base)); }
  size_t print(unsigned long long value, int base = 10) { return __based(String(value, base)); }
  size_t print(double value, int digits = 2) { return print(String(value, digits)); }

  size_t println() { return print("\r\n"); }
  size_t println(const String &text) { return print(text) + println(); }
  size_t println(const char *text) { return print(text) + println(); }
  size_t println(int value, int base = 10) { return print(value, base) + println(); }
  size_t println(char letter) { return print(letter) + println(); }
  size_t println(unsigned int value, int base = 10) { return print(value, base) + println(); }
  size_t println(long long value, int base = 10) { return print(value, base) + println(); }
  size_t println(unsigned long long value, int base = 10) { return print(value, base) + println(); }
  size_t println(double value, int digits = 2) { return print(value, digits) + println(); }
  void flush() { }

  size_t __text(String text) { return print(text); } // for printf()
  size_t __based(String digits) {
    digits.toUpperCase();
    return print(digits);
  }
};
