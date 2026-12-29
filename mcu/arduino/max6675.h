// SPDX-License-Identifier: GPL-3.0-or-later
// The temperature of a thermocouple from a MAX6675: MAX6675 name(SCK, CS, SO);
// It needs 0.22 seconds for a new value.

class MAX6675 {
public:
  MAX6675(int8_t sck, int8_t cs, int8_t miso) : sck_(sck), cs_(cs), miso_(miso) {
    pinMode(cs_, OUTPUT);
    pinMode(sck_, OUTPUT);
    pinMode(miso_, INPUT);
    digitalWrite(cs_, HIGH);
  }
  float readCelsius() {
    uint16_t value = 0;
    digitalWrite(cs_, LOW);
    delayMicroseconds(10);
    for (int i = 0; i < 16; i++) {
      digitalWrite(sck_, LOW);
      delayMicroseconds(10);
      value = value << 1 | digitalRead(miso_);
      digitalWrite(sck_, HIGH);
      delayMicroseconds(10);
    }
    digitalWrite(cs_, HIGH);
    if (value & 4) return NAN; // no thermocouple is attached
    return (value >> 3) * 0.25;
  }
  float readFahrenheit() { return readCelsius() * 9.0 / 5.0 + 32; }

private:
  int8_t sck_, cs_, miso_;
};
