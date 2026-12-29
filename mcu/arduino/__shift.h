// SPDX-License-Identifier: GPL-3.0-or-later
// shiftOut() and shiftIn(): a byte bit by bit over two pins.

void shiftOut(uint8_t dataPin, uint8_t clockPin, uint8_t order, uint8_t value) {
  for (int i = 0; i < 8; i++) {
    digitalWrite(dataPin, value >> (order == LSBFIRST ? i : 7 - i) & 1);
    digitalWrite(clockPin, HIGH);
    delayMicroseconds(1);
    digitalWrite(clockPin, LOW);
    delayMicroseconds(1);
  }
}
uint8_t shiftIn(uint8_t dataPin, uint8_t clockPin, uint8_t order) {
  uint8_t value = 0;
  for (int i = 0; i < 8; i++) {
    digitalWrite(clockPin, HIGH);
    delayMicroseconds(1);
    value |= digitalRead(dataPin) << (order == LSBFIRST ? i : 7 - i);
    digitalWrite(clockPin, LOW);
    delayMicroseconds(1);
  }
  return value;
}
