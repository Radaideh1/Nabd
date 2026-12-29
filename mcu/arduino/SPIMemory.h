// SPDX-License-Identifier: GPL-3.0-or-later
// Flash chips on SPI, such as W25Q80. What is written can only be written again after
// its sector of 4096 bytes was erased.
#include <SPI.h>
#include <__text.h>

class SPIFlash {
private:
  template <class T> T value(uint32_t at) {
    T v = 0;
    readByteArray(at, (uint8_t *)&v, sizeof(T));
    return v;
  }

public:
  SPIFlash(uint8_t cs = SS, SPIClass *spi = &SPI) : cs_(cs), spi_(spi) { }

  bool begin(uint32_t size = 0) {
    spi_->begin();
    pinMode(cs_, OUTPUT);
    digitalWrite(cs_, HIGH);
    uint32_t id = getJEDECID();
    capacity_ = 0;
    if (id != 0 && id != 0xFFFFFF) capacity_ = 1UL << (id & 0xFF);
    if (size > 0) capacity_ = size;
    return capacity_ > 0;
  }
  void setClock(uint32_t clock) { clock_ = clock; }
  uint32_t getCapacity() { return capacity_; }
  uint32_t getMaxPage() { return capacity_ / 256; }
  uint8_t getManID() { return getJEDECID() >> 16; }
  uint32_t getJEDECID() {
    uint8_t v[3];
    start(0x9F);
    spi_->transferBytes(nullptr, v, 3);
    stop();
    return (uint32_t)v[0] << 16 | v[1] << 8 | v[2];
  }

  bool readByteArray(uint32_t at, uint8_t *to, size_t count, bool fast = false) {
    if (!fits(at, count) || !wait()) return false;
    startAt(0x03, at);
    spi_->transferBytes(nullptr, to, count);
    stop();
    return true;
  }
  bool writeByteArray(uint32_t at, const uint8_t *from, size_t count, bool check = true) {
    if (!fits(at, count)) return false;
    for (size_t done = 0; done < count;) {
      size_t part = min(count - done, 256 - (at + done) % 256); // not over the end of a page
      if (!mayChange()) return false;
      startAt(0x02, at + done);
      spi_->writeBytes(from + done, part);
      stop();
      if (!wait()) return false;
      if (check && !isSame(at + done, from + done, part)) {
        __remark("This place of the flash memory was not empty, so the new values are wrong. Erase its sector first with eraseSector().");
        return false;
      }
      done += part;
    }
    return true;
  }
  uint8_t readByte(uint32_t at, bool fast = false) { return value<uint8_t>(at); }
  char readChar(uint32_t at, bool fast = false) { return value<char>(at); }
  int16_t readShort(uint32_t at, bool fast = false) { return value<int16_t>(at); }
  uint16_t readWord(uint32_t at, bool fast = false) { return value<uint16_t>(at); }
  int32_t readLong(uint32_t at, bool fast = false) { return value<int32_t>(at); }
  uint32_t readULong(uint32_t at, bool fast = false) { return value<uint32_t>(at); }
  float readFloat(uint32_t at, bool fast = false) { return value<float>(at); }
  bool writeByte(uint32_t at, uint8_t v, bool check = true) { return writeByteArray(at, &v, 1, check); }
  bool writeChar(uint32_t at, char v, bool check = true) { return writeAnything(at, v, check); }
  bool writeShort(uint32_t at, int16_t v, bool check = true) { return writeAnything(at, v, check); }
  bool writeWord(uint32_t at, uint16_t v, bool check = true) { return writeAnything(at, v, check); }
  bool writeLong(uint32_t at, int32_t v, bool check = true) { return writeAnything(at, v, check); }
  bool writeULong(uint32_t at, uint32_t v, bool check = true) { return writeAnything(at, v, check); }
  bool writeFloat(uint32_t at, float v, bool check = true) { return writeAnything(at, v, check); }
  template <class T> bool writeAnything(uint32_t at, const T &v, bool check = true) { return writeByteArray(at, (const uint8_t *)&v, sizeof(T), check); }
  template <class T> bool readAnything(uint32_t at, T &v, bool fast = false) { return readByteArray(at, (uint8_t *)&v, sizeof(T)); }
  bool writeStr(uint32_t at, String &text, bool check = true) { // with its length before it
    uint16_t count = text.length();
    return writeWord(at, count, check) && writeByteArray(at + 2, (const uint8_t *)text.c_str(), count, check);
  }
  bool readStr(uint32_t at, String &text, bool fast = false) {
    uint16_t count = readWord(at);
    text = "";
    if (count == 0xFFFF || !fits(at + 2, count)) return false;
    for (int i = 0; i < count; i++) text += readChar(at + 2 + i);
    return true;
  }

  bool eraseSector(uint32_t at) { return erase(0x20, at); }
  bool eraseBlock32K(uint32_t at) { return erase(0x52, at); }
  bool eraseBlock64K(uint32_t at) { return erase(0xD8, at); }
  bool eraseSection(uint32_t at, uint32_t size) {
    for (uint32_t i = at / 4096 * 4096; i < at + size; i += 4096)
      if (!eraseSector(i)) return false;
    return true;
  }
  bool eraseChip() {
    if (!mayChange()) return false;
    start(0xC7);
    stop();
    return wait();
  }
  bool powerDown() {
    start(0xB9);
    stop();
    return true;
  }
  bool powerUp() {
    start(0xAB);
    stop();
    return true;
  }

private:
  bool fits(uint32_t at, size_t count) {
    if (capacity_ == 0) __remark("begin() of SPIFlash is missing before this, or it found no chip.");
    return at + count <= capacity_;
  }
  void start(uint8_t command) {
    spi_->beginTransaction(SPISettings(clock_, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_, LOW);
    spi_->transfer(command);
  }
  void startAt(uint8_t command, uint32_t at) {
    uint8_t place[3];
    place[0] = at >> 16;
    place[1] = at >> 8;
    place[2] = at;
    start(command);
    spi_->writeBytes(place, 3);
  }
  void stop() {
    digitalWrite(cs_, HIGH);
    spi_->endTransaction();
  }
  bool mayChange() {
    if (!wait()) return false;
    start(0x06);
    stop();
    return true;
  }
  bool erase(uint8_t command, uint32_t at) {
    if (!fits(at, 1) || !mayChange()) return false;
    startAt(command, at);
    stop();
    return wait();
  }
  bool wait() {
    for (int i = 0; i < 30000; i++) {
      start(0x05);
      uint8_t state = spi_->transfer(0);
      stop();
      if (!(state & 1)) return true;
      delayMicroseconds(100);
    }
    return false;
  }
  bool isSame(uint32_t at, const uint8_t *with, size_t count) {
    uint8_t back[256];
    readByteArray(at, back, count);
    return memcmp(back, with, count) == 0;
  }
  uint8_t cs_;
  SPIClass *spi_;
  uint32_t capacity_ = 0, clock_ = 20000000;
};
