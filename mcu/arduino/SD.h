// SPDX-License-Identifier: GPL-3.0-or-later
// An SD card on SPI.
#include <FS.h>

enum sdcard_type_t { CARD_NONE, CARD_MMC, CARD_SD, CARD_SDHC, CARD_UNKNOWN };

class SDFS : public FS {
public:
  bool begin(int cs = SS, SPIClass &spi = SPI, uint32_t frequency = 4000000, const char *mountpoint = "/sd", uint8_t maxFiles = 5, bool formatIfEmpty = false) {
    ready_ = card_.begin(cs, &spi, frequency);
    return ready_;
  }
  void end() {
    card_.end();
    ready_ = false;
  }
  sdcard_type_t cardType() { return ready_ ? CARD_SDHC : CARD_NONE; }
  uint64_t cardSize() { return info(0); }
  uint64_t totalBytes() { return info(0); }
  uint64_t usedBytes() { return info(4); }

private:
  uint32_t info(int at) {
    uint8_t back[8];
    return card_.ask(__Card::Info, "", 0, nullptr, 0, back, 8) == __Card::Done ? __Card::number(back + at) : 0;
  }
  bool ready_ = false;
};

SDFS SD;
