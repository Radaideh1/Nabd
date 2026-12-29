// SPDX-License-Identifier: GPL-3.0-or-later
// Counts four times for each step of a rotary encoder.
#include <__encoder.h>

class Encoder {
public:
  Encoder() { }
  Encoder(uint8_t pin1, uint8_t pin2) { begin(pin1, pin2); }
  void begin(uint8_t pin1, uint8_t pin2) { __follow(&turns_, pin1, pin2, 4, INPUT_PULLUP); }
  int32_t read() { return turns_.count; }
  int32_t readAndReset() {
    int32_t count = turns_.count;
    turns_.count = 0;
    return count;
  }
  void write(int32_t count) { turns_.count = count; }

private:
  __Turns turns_;
};
