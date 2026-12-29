// SPDX-License-Identifier: GPL-3.0-or-later
// Everything that can show texts. A class made from it only has to say what
// write() does with one character.

class Printable { // something with a text of its own, such as an IPAddress
public:
  virtual String toString() const { return String(); }
};

class Print {
public:
  virtual size_t write(uint8_t value) { return 0; }
  virtual size_t write(const uint8_t *values, size_t count) {
    size_t done = 0;
    while (done < count && write(values[done])) done++;
    return done;
  }
  // For what can be read too: files, connections and serial ports have their own.
  virtual String readString() {
    __fail("This has no text to read.");
    return String();
  }
  size_t write(const char *text) { return write((const uint8_t *)text, strlen(text)); }

  size_t print(const String &text) {
    return write((const uint8_t *)text.c_str(), text.length());
  }
  size_t print(const char *text) {
    return write((const uint8_t *)text, strlen(text));
  }
  size_t print(int value, int base = 10) { return __based(String(value, base)); } // also for bool and uint8_t
  size_t print(char letter) { return write((uint8_t)letter); }
  size_t print(unsigned int value, int base = 10) { return __based(String(value, base)); }
  size_t print(long long value, int base = 10) { return __based(String(value, base)); }
  size_t print(unsigned long long value, int base = 10) { return __based(String(value, base)); }
  size_t print(double value, int digits = 2) { return print(String(value, digits)); }

  size_t print(const Printable &thing) { return print(thing.toString()); }

  size_t println() { return print("\r\n"); }
  size_t println(const String &text) { return print(text) + println(); }
  size_t println(const char *text) { return print(text) + println(); }
  size_t println(int value, int base = 10) { return print(value, base) + println(); }
  size_t println(char letter) { return print(letter) + println(); }
  size_t println(unsigned int value, int base = 10) { return print(value, base) + println(); }
  size_t println(long long value, int base = 10) { return print(value, base) + println(); }
  size_t println(unsigned long long value, int base = 10) { return print(value, base) + println(); }
  size_t println(double value, int digits = 2) { return print(value, digits) + println(); }
  size_t println(const Printable &thing) { return print(thing.toString()) + println(); }
  void flush() { }

  size_t __text(String text) { return print(text); } // for printf()
  size_t __based(String digits) {
    digits.toUpperCase();
    return print(digits);
  }
};
