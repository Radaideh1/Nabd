// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace mcu {

// Something that went over the wires between a program and another chip.
struct Talk {
  enum class Bus : std::uint8_t { I2c, Spi, Uart, Lights } bus = Bus::I2c;
  int port = 0;       // 0 for Wire and SPI, 1 for Wire1, Serial1 ...; the pin of LEDs
  std::int64_t start = 0, end = 0; // nanoseconds, as Machine::time()
  int address = -1;   // I2C
  std::vector<std::uint8_t> out = {}, in = {}; // to the other chip, and from it
  std::size_t more = 0; // bytes that are not kept here, because there were too many
  bool good = true;   // false: nobody answered, or the bytes did not fit
};

// Bytes of Serial1 come one by one. Puts them together if they follow each other
// without a pause; false if they do not belong together.
bool join(Talk &talk, const Talk &next);

} // namespace mcu
