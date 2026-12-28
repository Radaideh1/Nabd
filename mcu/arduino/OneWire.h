// SPDX-License-Identifier: GPL-3.0-or-later
// The 1-Wire bus: many chips on one wire.

class OneWire {
public:
  OneWire(uint8_t pin) : pin_(pin) { }
  void begin(uint8_t pin) { pin_ = pin; }

  uint8_t reset() {
    pinMode(pin_, INPUT);
    delayMicroseconds(5);
    if (!digitalRead(pin_)) return 0; // nothing pulls the wire up
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, LOW);
    delayMicroseconds(480);
    pinMode(pin_, INPUT);
    delayMicroseconds(70);
    bool found = !digitalRead(pin_);
    delayMicroseconds(410);
    return found;
  }

  void write_bit(uint8_t bit) {
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, LOW);
    delayMicroseconds(bit & 1 ? 6 : 60);
    pinMode(pin_, INPUT);
    delayMicroseconds(bit & 1 ? 64 : 10);
  }
  uint8_t read_bit() {
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, LOW);
    delayMicroseconds(3);
    pinMode(pin_, INPUT);
    delayMicroseconds(9);
    uint8_t bit = digitalRead(pin_);
    delayMicroseconds(55);
    return bit;
  }
  void write(uint8_t value, uint8_t power = 0) {
    for (int i = 0; i < 8; i++) write_bit(value >> i & 1);
  }
  uint8_t read() {
    uint8_t value = 0;
    for (int i = 0; i < 8; i++) value |= read_bit() << i;
    return value;
  }
  void write_bytes(const uint8_t *values, uint16_t count, bool power = false) {
    for (int i = 0; i < count; i++) write(values[i]);
  }
  void read_bytes(uint8_t *values, uint16_t count) {
    for (int i = 0; i < count; i++) values[i] = read();
  }
  void depower() { }

  void select(const uint8_t *address) {
    write(0x55);
    for (int i = 0; i < 8; i++) write(address[i]);
  }
  void skip() { write(0xCC); }

  void reset_search() {
    split_ = -1;
    done_ = false;
    for (int i = 0; i < 8; i++) found_[i] = 0;
  }
  // Goes through the numbers of all chips like through a tree: where two of them
  // differ, it takes the 0 first and comes back for the 1.
  bool search(uint8_t *address, bool all = true) {
    if (done_ || !reset()) {
      reset_search();
      return false;
    }
    write(all ? 0xF0 : 0xEC);
    int last = -1;
    for (int i = 0; i < 64; i++) {
      uint8_t bit = read_bit(), other = read_bit();
      if (bit && other) {
        reset_search();
        return false;
      }
      if (!bit && !other) {
        bit = i == split_ ? 1 : i > split_ ? 0 : found_[i / 8] >> (i % 8) & 1;
        if (!bit) last = i;
      }
      if (bit) found_[i / 8] |= 1 << (i % 8);
      else found_[i / 8] &= ~(1 << (i % 8));
      write_bit(bit);
    }
    split_ = last;
    done_ = last < 0;
    for (int i = 0; i < 8; i++) address[i] = found_[i];
    return true;
  }

  static uint8_t crc8(const uint8_t *values, uint8_t count) {
    uint8_t crc = 0;
    for (int i = 0; i < count; i++) {
      uint8_t b = values[i];
      for (int k = 0; k < 8; k++) {
        crc = (crc ^ b) & 1 ? crc >> 1 ^ 0x8C : crc >> 1;
        b >>= 1;
      }
    }
    return crc;
  }

private:
  uint8_t pin_;
  uint8_t found_[8];
  int split_ = -1;
  bool done_ = false;
};
