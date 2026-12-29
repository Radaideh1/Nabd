// SPDX-License-Identifier: GPL-3.0-or-later
// SPI: chips on three shared wires, and a wire of its own (CS) for each of them.

#define FSPI 0
#define HSPI 1
#define VSPI 0
#define SPI_LSBFIRST 0
#define SPI_MSBFIRST 1
#define SPI_BITORDER_LSBFIRST 0
#define SPI_BITORDER_MSBFIRST 1
#define SPI_MODE0 0
#define SPI_MODE1 1
#define SPI_MODE2 2
#define SPI_MODE3 3
#define SPI_HAS_TRANSACTION 1

class SPISettings {
public:
  SPISettings() { }
  SPISettings(uint32_t clock, uint8_t bitOrder, uint8_t dataMode) : _clock(clock), _bitOrder(bitOrder), _dataMode(dataMode) { }
  uint32_t _clock = 1000000;
  uint8_t _bitOrder = 1, _dataMode = 0;
};

class SPIClass {
public:
  SPIClass(uint8_t bus = 1) : bus_(bus) { }

  bool begin(int sck = -1, int miso = -1, int mosi = -1, int ss = -1) {
    if (sck < 0 && begun_) return true; // the pins stay
    begun_ = __spiBegin(bus_, sck, miso, mosi);
    if (ss >= 0) ss_ = ss;
    return begun_;
  }
  void end() {
    __spiEnd(bus_);
    begun_ = false;
  }
  int pinSS() { return ss_; }
  void setHwCs(bool use) { }

  void beginTransaction(SPISettings settings) {
    clock_ = settings._clock;
    order_ = settings._bitOrder;
    mode_ = settings._dataMode;
  }
  void endTransaction() { }
  void setFrequency(uint32_t frequency) { clock_ = frequency; }
  void setBitOrder(uint8_t order) { order_ = order; }
  void setDataMode(uint8_t mode) { mode_ = mode; }

  uint8_t transfer(uint8_t value) {
    uint8_t in[1], out[1];
    out[0] = value;
    __spiExchange(bus_, clock_, mode_, order_, out, in, 1);
    return in[0];
  }
  uint16_t transfer16(uint16_t value) {
    uint8_t in[2], out[2];
    out[0] = order_ ? value >> 8 : value;
    out[1] = order_ ? value : value >> 8;
    __spiExchange(bus_, clock_, mode_, order_, out, in, 2);
    return order_ ? in[0] << 8 | in[1] : in[1] << 8 | in[0];
  }
  uint32_t transfer32(uint32_t value) {
    uint32_t high = transfer16(order_ ? value >> 16 : value), low = transfer16(order_ ? value : value >> 16);
    return order_ ? high << 16 | low : low << 16 | high;
  }
  void transfer(uint8_t *data, uint32_t count) { transferBytes(data, data, count); }
  void transferBytes(const uint8_t *out, uint8_t *in, uint32_t count) {
    for (uint32_t i = 0; i < count; i += 32768) __spiExchange(bus_, clock_, mode_, order_, out ? out + i : nullptr, in ? in + i : nullptr, min(count - i, 32768));
  }
  void write(uint8_t value) { transfer(value); }
  void write16(uint16_t value) { transfer16(value); }
  void write32(uint32_t value) { transfer32(value); }
  // The same bytes again and again, as for an area of one colour.
  void writePattern(const uint8_t *data, uint8_t size, uint32_t repeat) { __spiRepeat(bus_, clock_, mode_, order_, data, size, repeat); }
  void writePixels(const void *data, uint32_t size) { // numbers of 16 bits, the high byte first
    const uint8_t *from = (const uint8_t *)data;
    uint8_t turned[256];
    for (uint32_t i = 0; i < size; i += 256) {
      int part = min(size - i, 256);
      for (int k = 0; k + 1 < part; k += 2) {
        turned[k] = from[i + k + 1];
        turned[k + 1] = from[i + k];
      }
      writeBytes(turned, part);
    }
  }
  void writeBytes(const uint8_t *data, uint32_t count) { transferBytes(data, nullptr, count); }

private:
  uint8_t bus_;
  bool begun_ = false;
  int ss_ = -1;
  uint32_t clock_ = 1000000;
  uint8_t order_ = 1, mode_ = 0;
};

SPIClass SPI(0);
