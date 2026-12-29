// SPDX-License-Identifier: GPL-3.0-or-later
// Four numbers, the first in the highest place.
#include <Print.h>

class IPAddress : public Printable {
public:
  IPAddress() { }
  IPAddress(uint32_t all) : all_(all) { }
  IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) { all_ = (uint32_t)a << 24 | (uint32_t)b << 16 | (uint32_t)c << 8 | d; }
  String toString() const override { return String(all_ >> 24) + "." + String(all_ >> 16 & 255) + "." + String(all_ >> 8 & 255) + "." + String(all_ & 255); }
  bool fromString(const char *text) {
    uint32_t all = 0;
    int parts = 0, digits = 0, part = 0;
    for (int i = 0;; i++) {
      char c = text[i];
      if (c >= '0' && c <= '9') {
        part = part * 10 + c - '0';
        if (++digits > 3 || part > 255) return false;
      } else if ((c == '.' || c == 0) && digits > 0) {
        all = all << 8 | part;
        parts++;
        part = digits = 0;
        if (c == 0) break;
      } else {
        return false;
      }
    }
    if (parts != 4) return false;
    all_ = all;
    return true;
  }
  bool fromString(const String &text) { return fromString(text.c_str()); }
  uint8_t operator[](int i) const { return all_ >> (24 - 8 * i) & 255; }
  bool operator==(const IPAddress &other) const { return all_ == other.all_; }
  bool operator!=(const IPAddress &other) const { return all_ != other.all_; }
  uint32_t __all() const { return all_; }

private:
  uint32_t all_ = 0;
};
const IPAddress INADDR_NONE;
