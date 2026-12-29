// SPDX-License-Identifier: GPL-3.0-or-later
// OLEDs with an SSD1306 or an SH1106 over I2C, and LCDs with an HD44780: behind a PCF8574,
// which gives it six wires more, or with a wire for each of its pins.
#include "devices/letters.h"
#include "kinds.h"

#include <array>
#include <utility>

namespace devices {
namespace {

// What a memory holds when the power comes: anything, but always the same.
std::uint8_t noise(std::uint64_t serial, std::uint64_t at) {
  std::uint64_t v = (serial + 1) * 0x9E3779B97F4A7C15u + at * 0xBF58476D1CE4E5B9u;
  v = (v ^ v >> 30) * 0x94D049BB133111EBu;
  return static_cast<std::uint8_t>(v >> 56);
}

// --- SSD1306, 128 x 64 dots ---

class Ssd1306 final : public Device {
public:
  explicit Ssd1306(std::uint64_t serial) {
    for (std::size_t i = 0; i < memory_.size(); ++i) memory_[i] = noise(serial, i);
  }
  int address(const World &w) const override { return 0x3C + choice(w, 2); }
  bool start(const World &, bool) override { return isControl_ = true, true; }
  bool write(const World &w, std::uint8_t value) override {
    if (isControl_) {
      isData_ = (value & 0x40) != 0;
      single_ = (value & 0x80) != 0; // another control byte follows after one byte
      isControl_ = false;
      return true;
    }
    isControl_ = single_;
    if (isData_) store(value);
    else command(w, value);
    return true;
  }
  std::uint8_t read(const World &) override { return on_ ? 0x00 : 0x40; }

  std::optional<Picture> picture(const World &w) const override {
    Picture p{kColumns, kRows, 0, 0, std::vector<std::uint8_t>(static_cast<std::size_t>(kColumns) * kRows), 0.35 + 0.65 * contrast_ / 255, 0, false};
    if (!on_ || !pump_) return p;
    const int moved = steps(w);
    for (int y = 0; y < kRows; ++y) {
      const int line = lineAt(y);
      if (line < 0) continue;
      int row = (line + startLine_) % kRows;
      if (moved > 0 && up_ > 0 && row >= areaTop_ && row < areaTop_ + areaRows_) row = areaTop_ + (row - areaTop_ + moved * up_) % areaRows_;
      const int page = row / 8;
      for (int x = 0; x < kColumns; ++x) {
        int column = mirrored_ ? x : kColumns - 1 - x;
        if (page >= firstPage_ && page <= lastPage_) column = ((column - moved * direction_) % kColumns + kColumns) % kColumns;
        const bool set = all_ || (memory_[at(page, column)] >> (row % 8) & 1) != 0;
        p.dots[static_cast<std::size_t>(y * kColumns + x)] = set != inverse_ ? 1 : 0;
      }
    }
    return p;
  }

private:
  static constexpr int kColumns = 128, kRows = 64, kPages = 8;
  static std::size_t at(int page, int column) { return static_cast<std::size_t>(page * kColumns + column); }

  // How many bytes belong to a command.
  static std::size_t lengthOf(std::uint8_t c) {
    switch (c) {
    case 0x20: case 0x23: case 0x81: case 0x8D: case 0xA8: case 0xD3: case 0xD5: case 0xD6: case 0xD9: case 0xDA: case 0xDB: return 2;
    case 0x21: case 0x22: case 0xA3: return 3;
    case 0x29: case 0x2A: return 6;
    case 0x26: case 0x27: return 7;
    default: return 1;
    }
  }
  void command(const World &w, std::uint8_t value) {
    given_[count_++] = value;
    if (count_ < lengthOf(given_[0])) return;
    count_ = 0;
    const std::uint8_t c = given_[0], a = given_[1], b = given_[2];
    if (c < 0x10) column_ = (column_ & 0xF0) | c;
    else if (c < 0x20) column_ = ((c & 7) << 4) | (column_ & 0x0F);
    else if (c >= 0x40 && c < 0x80) startLine_ = c & 63;
    else if (c >= 0xB0 && c < 0xB8) page_ = c & 7;
    else switch (c) {
      case 0x20: mode_ = a & 3; break;
      case 0x21: column_ = left_ = a & 127, right_ = b & 127; break;
      case 0x22: page_ = top_ = a & 7, bottom_ = b & 7; break;
      case 0x26: case 0x27: scroll(c == 0x26, 0); break;
      case 0x29: case 0x2A: scroll(c == 0x29, given_[5] & 63); break;
      case 0x2E: stop(w); break;
      case 0x2F: moves_ = true, since_ = w.now; break;
      case 0x81: contrast_ = a; break;
      case 0x8D: pump_ = (a & 4) != 0; break;
      case 0xA0: case 0xA1: mirrored_ = c == 0xA1; break;
      case 0xA3: areaTop_ = a & 63, areaRows_ = std::clamp(b & 127, 1, kRows - areaTop_); break;
      case 0xA4: case 0xA5: all_ = c == 0xA5; break;
      case 0xA6: case 0xA7: inverse_ = c == 0xA7; break;
      case 0xA8: last_ = std::max(a & 63, 15); break;
      case 0xAE: case 0xAF: on_ = c == 0xAF; break;
      case 0xC0: case 0xC8: upward_ = c == 0xC8; break;
      case 0xD3: offset_ = a & 63; break;
      case 0xDA: wiring_ = a; break;
      default: break; // times and voltages, which change nothing that can be seen
      }
  }
  void store(std::uint8_t value) {
    memory_[at(page_, column_)] = value;
    if (mode_ == 0) { // along the line, then the next page
      if (column_ == right_) column_ = left_, page_ = page_ == bottom_ ? top_ : (page_ + 1) % kPages;
      else column_ = (column_ + 1) % kColumns;
    } else if (mode_ == 1) {
      if (page_ == bottom_) page_ = top_, column_ = column_ == right_ ? left_ : (column_ + 1) % kColumns;
      else page_ = (page_ + 1) % kPages;
    } else {
      column_ = (column_ + 1) % kColumns;
    }
  }

  // Which line of the picture this row of the glass shows, or -1. The glass is
  // wired for the alternating order of a display with 64 rows; a program for one
  // with 32 rows leaves every second row dark.
  int lineAt(int y) const {
    int com = kRows - 1 - y;
    if ((wiring_ & 0x10) == 0) com = com / 2 + (com % 2 == 0 ? 0 : 32);
    if ((wiring_ & 0x20) != 0) com = (com + 32) % kRows;
    if (com > last_) return -1;
    return ((upward_ ? last_ - com : com) + offset_) % kRows;
  }

  void scroll(bool right, int up) {
    static constexpr int kFrames[] = {5, 64, 128, 256, 3, 4, 25, 2};
    direction_ = right ? 1 : -1;
    firstPage_ = given_[2] & 7;
    interval_ = kFrames[given_[3] & 7];
    lastPage_ = given_[4] & 7;
    up_ = up;
  }
  int steps(const World &w) const {
    // 370 kHz, 66 of them for each row with the times that everybody uses.
    const double frame = 66.0 * (last_ + 1) / 370e3 * kSecond;
    return moves_ ? static_cast<int>(static_cast<std::int64_t>(static_cast<double>(w.now - since_) / (frame * interval_)) % (kColumns * kRows)) : 0;
  }
  void stop(const World &w) { // the memory keeps what was moved
    const int moved = steps(w);
    for (int page = firstPage_; page <= lastPage_ && moved > 0; ++page) {
      const auto old = memory_;
      for (int x = 0; x < kColumns; ++x) memory_[at(page, x)] = old[at(page, ((x - moved * direction_) % kColumns + kColumns) % kColumns)];
    }
    moves_ = false;
  }

  std::array<std::uint8_t, kColumns * kPages> memory_{};
  std::array<std::uint8_t, 8> given_{};
  std::size_t count_ = 0;
  bool isControl_ = true, isData_ = false, single_ = false;
  bool on_ = false, pump_ = false, all_ = false, inverse_ = false, mirrored_ = false, upward_ = false, moves_ = false;
  int mode_ = 2, column_ = 0, page_ = 0, left_ = 0, right_ = kColumns - 1, top_ = 0, bottom_ = kPages - 1;
  int contrast_ = 0x7F, startLine_ = 0, offset_ = 0, last_ = kRows - 1, wiring_ = 0x12;
  int direction_ = 1, firstPage_ = 0, lastPage_ = 0, interval_ = 5, up_ = 0, areaTop_ = 0, areaRows_ = kRows;
  Nanoseconds since_ = 0;
};

// --- SH1106, also 128 x 64 dots ---

// Its memory has 132 columns, the glass shows those from 2 on. A program must choose
// each of the eight pages by itself.
class Sh1106 final : public Device {
public:
  explicit Sh1106(std::uint64_t serial) {
    for (std::size_t i = 0; i < memory_.size(); ++i) memory_[i] = noise(serial, i);
  }
  int address(const World &w) const override { return 0x3C + choice(w, 2); }
  bool start(const World &, bool) override { return isControl_ = true, true; }
  bool write(const World &, std::uint8_t value) override {
    if (isControl_) {
      isData_ = (value & 0x40) != 0, single_ = (value & 0x80) != 0, isControl_ = false;
      return true;
    }
    isControl_ = single_;
    if (!isData_) return command(value), true;
    if (column_ < kColumns) memory_[static_cast<std::size_t>(page_ * kColumns + column_)] = value;
    if (column_ < kColumns) ++column_;
    return true;
  }
  std::uint8_t read(const World &) override { return on_ ? 0x00 : 0x40; }
  std::optional<Picture> picture(const World &) const override {
    Picture p{128, 64, 0, 0, std::vector<std::uint8_t>(128 * 64), 0.35 + 0.65 * contrast_ / 255, 0, false};
    if (!on_ || !pump_) return p;
    for (int y = 0; y < 64; ++y)
      for (int x = 0; x < 128; ++x) {
        const int row = ((upward_ ? y : 63 - y) + offset_ + startLine_) % 64, column = mirrored_ ? x + 2 : 129 - x;
        const bool set = all_ || (memory_[static_cast<std::size_t>(row / 8 * kColumns + column)] >> (row % 8) & 1) != 0;
        p.dots[static_cast<std::size_t>(y * 128 + x)] = set != inverse_ ? 1 : 0;
      }
    return p;
  }

private:
  static constexpr int kColumns = 132;
  void command(std::uint8_t c) {
    if (const std::uint8_t before = std::exchange(waits_, std::uint8_t{0}); before != 0) {
      if (before == 0x81) contrast_ = c;
      else if (before == 0xAD) pump_ = (c & 1) != 0;
      else if (before == 0xD3) offset_ = c & 63;
      return;
    }
    if (c < 0x10) column_ = (column_ & 0xF0) | c;
    else if (c < 0x20) column_ = (c & 15) << 4 | (column_ & 15);
    else if (c >= 0x40 && c < 0x80) startLine_ = c & 63;
    else if (c >= 0xB0 && c < 0xB8) page_ = c & 7;
    else switch (c) {
      case 0x81: case 0xA8: case 0xAD: case 0xD3: case 0xD5: case 0xD9: case 0xDA: case 0xDB: waits_ = c; break;
      case 0xA0: case 0xA1: mirrored_ = c == 0xA1; break;
      case 0xA4: case 0xA5: all_ = c == 0xA5; break;
      case 0xA6: case 0xA7: inverse_ = c == 0xA7; break;
      case 0xAE: case 0xAF: on_ = c == 0xAF; break;
      case 0xC0: case 0xC8: upward_ = c == 0xC8; break;
      default: break;
      }
  }
  std::array<std::uint8_t, kColumns * 8> memory_{};
  bool isControl_ = true, isData_ = false, single_ = false, on_ = false, pump_ = true, all_ = false, inverse_ = false, mirrored_ = false, upward_ = false;
  std::uint8_t waits_ = 0; // a command whose number comes next
  int column_ = 0, page_ = 0, contrast_ = 0x80, startLine_ = 0, offset_ = 0;
};

// --- HD44780, 16 x 2 or 20 x 4 letters ---

constexpr std::uint8_t kLetters[][7] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, // space
    {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04}, // !
    {0x0A, 0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00}, // "
    {0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A}, // #
    {0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04}, // $
    {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03}, // %
    {0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D}, // &
    {0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00}, // '
    {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}, // (
    {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}, // )
    {0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00}, // *
    {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}, // +
    {0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08}, // ,
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}, // -
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}, // .
    {0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x00}, // /
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, // 0
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, // 1
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, // 2
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}, // 3
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, // 4
    {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, // 5
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, // 6
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, // 7
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, // 8
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, // 9
    {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}, // :
    {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x04, 0x08}, // ;
    {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}, // <
    {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}, // =
    {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08}, // >
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}, // ?
    {0x0E, 0x11, 0x01, 0x0D, 0x15, 0x15, 0x0E}, // @
    {0x0E, 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11}, // A
    {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}, // B
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, // C
    {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}, // D
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, // E
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}, // F
    {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, // G
    {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, // H
    {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, // I
    {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}, // J
    {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}, // K
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}, // L
    {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, // M
    {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11}, // N
    {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, // O
    {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}, // P
    {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}, // Q
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}, // R
    {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}, // S
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, // T
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, // U
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}, // V
    {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A}, // W
    {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}, // X
    {0x11, 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04}, // Y
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}, // Z
    {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E}, // [
    {0x00, 0x10, 0x08, 0x04, 0x02, 0x01, 0x00}, // backslash
    {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E}, // ]
    {0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00}, // ^
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}, // _
    {0x08, 0x04, 0x02, 0x00, 0x00, 0x00, 0x00}, // `
    {0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F}, // a
    {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x1E}, // b
    {0x00, 0x00, 0x0E, 0x10, 0x10, 0x11, 0x0E}, // c
    {0x01, 0x01, 0x0D, 0x13, 0x11, 0x11, 0x0F}, // d
    {0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E}, // e
    {0x06, 0x09, 0x08, 0x1C, 0x08, 0x08, 0x08}, // f
    {0x00, 0x0F, 0x11, 0x11, 0x0F, 0x01, 0x0E}, // g
    {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x11}, // h
    {0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E}, // i
    {0x02, 0x00, 0x06, 0x02, 0x02, 0x12, 0x0C}, // j
    {0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12}, // k
    {0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, // l
    {0x00, 0x00, 0x1A, 0x15, 0x15, 0x11, 0x11}, // m
    {0x00, 0x00, 0x16, 0x19, 0x11, 0x11, 0x11}, // n
    {0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E}, // o
    {0x00, 0x00, 0x1E, 0x11, 0x1E, 0x10, 0x10}, // p
    {0x00, 0x00, 0x0D, 0x13, 0x0F, 0x01, 0x01}, // q
    {0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10}, // r
    {0x00, 0x00, 0x0E, 0x10, 0x0E, 0x01, 0x1E}, // s
    {0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06}, // t
    {0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D}, // u
    {0x00, 0x00, 0x11, 0x11, 0x11, 0x0A, 0x04}, // v
    {0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0A}, // w
    {0x00, 0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11}, // x
    {0x00, 0x00, 0x11, 0x11, 0x0F, 0x01, 0x0E}, // y
    {0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F}, // z
    {0x02, 0x04, 0x04, 0x08, 0x04, 0x04, 0x02}, // {
    {0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, // |
    {0x08, 0x04, 0x04, 0x02, 0x04, 0x04, 0x08}, // }
    {0x00, 0x00, 0x08, 0x15, 0x02, 0x00, 0x00}, // ~
};
struct Special {
  std::uint8_t code;
  std::array<std::uint8_t, 8> rows;
};
// Where the chip has something else than ASCII. Its Japanese letters are missing.
constexpr Special kSpecials[] = {
    {0x5C, {0x11, 0x0A, 0x1F, 0x04, 0x1F, 0x04, 0x04}}, // yen
    {0x7E, {0x00, 0x04, 0x02, 0x1F, 0x02, 0x04, 0x00}}, // arrow to the right
    {0x7F, {0x00, 0x04, 0x08, 0x1F, 0x08, 0x04, 0x00}}, // arrow to the left
    {0xDF, {0x1C, 0x14, 0x1C}},                         // degree
    {0xE0, {0x00, 0x00, 0x09, 0x15, 0x12, 0x12, 0x0D}}, // alpha
    {0xE4, {0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x1D, 0x10}}, // micro
    {0xF4, {0x00, 0x0E, 0x11, 0x11, 0x0A, 0x0A, 0x1B}}, // ohm
    {0xF6, {0x1F, 0x10, 0x08, 0x04, 0x08, 0x10, 0x1F}}, // sum
    {0xF7, {0x00, 0x00, 0x1F, 0x0A, 0x0A, 0x0A, 0x13}}, // pi
    {0xFD, {0x00, 0x04, 0x00, 0x1F, 0x00, 0x04, 0x00}}, // divided by
    {0xFF, {0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F}},
};

} // namespace

std::array<std::uint8_t, 8> letterOf(std::uint8_t code) {
  for (const Special &s : kSpecials)
    if (s.code == code) return s.rows;
  std::array<std::uint8_t, 8> rows{};
  if (code >= 0x20 && code < 0x7F) std::copy_n(kLetters[code - 0x20], 7, rows.begin());
  else if (code > 0xA0) rows = {0x1F, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1F}; // one that is missing here
  return rows;
}

namespace {

// The chip, however its wires get to it.
template <int Columns, int Rows> class Letters : public Device {
protected:
  explicit Letters(std::uint64_t serial) {
    text_.fill(' ');
    for (std::size_t i = 0; i < own_.size(); ++i) own_[i] = noise(serial, i) & 0x1F;
  }

  // What it puts on its data wires while E is HIGH.
  int answer(const World &w, bool isData) {
    const int whole = isData ? *cell() : (w.now < ready_ ? 0x80 : 0) | place_;
    return four_ && second_ ? whole << 4 : whole;
  }
  // `on` and `off`: how clearly the dots of both kinds can be seen.
  Picture shown(const World &w, double on, double off, bool lit) const {
    Picture p{Columns * 5, Rows * 8, 5, 8, std::vector<std::uint8_t>(static_cast<std::size_t>(Columns * 5 * Rows * 8)), std::clamp(on, 0.0, 1.0), std::clamp(off, 0.0, 1.0), lit};
    for (int row = 0; row < Rows; ++row)
      for (int column = 0; column < Columns; ++column) {
        std::array<std::uint8_t, 8> rows{};
        if (on_) rows = shape(row, column, w);
        // Nobody has told it yet how many lines there are.
        else if (!two_ && row % 2 == 0) rows.fill(0x1F);
        for (int y = 0; y < 8; ++y)
          for (int x = 0; x < 5; ++x) p.dots[static_cast<std::size_t>((row * 8 + y) * Columns * 5 + column * 5 + x)] = rows[static_cast<std::size_t>(y)] >> (4 - x) & 1;
      }
    return p;
  }

  // The enable wire goes LOW: the chip takes what is on the others.
  void clock(const World &w, bool isData, bool reads, std::uint8_t bits) {
    if (reads) {
      if (four_ && !std::exchange(second_, !second_)) return;
      if (isData) move(right_ ? 1 : -1);
      return;
    }
    if (w.now < ready_) return; // still busy
    if (!four_) return take(w, isData, bits);
    if (!std::exchange(second_, !second_)) high_ = bits & 0xF0;
    else take(w, isData, static_cast<std::uint8_t>(high_ | bits >> 4));
  }

private:
  static constexpr int kLine = 40; // letters in the memory for each of two lines

  void take(const World &w, bool isData, std::uint8_t v) {
    if (isData) {
      const bool letter = !isOwn_;
      *cell() = v;
      move(right_ ? 1 : -1);
      if (letter && follows_) shift_ += right_ ? 1 : -1;
    } else if (v >= 0x80) {
      isOwn_ = false, place_ = v & 0x7F;
    } else if (v >= 0x40) {
      isOwn_ = true, place_ = v & 0x3F;
    } else if (v >= 0x20) {
      four_ = (v & 0x10) == 0, two_ = (v & 8) != 0, second_ = false;
    } else if (v >= 0x10) {
      if ((v & 8) != 0) shift_ += (v & 4) != 0 ? -1 : 1;
      else move((v & 4) != 0 ? 1 : -1);
    } else if (v >= 0x08) {
      on_ = (v & 4) != 0, cursor_ = (v & 2) != 0, blinks_ = (v & 1) != 0;
    } else if (v >= 0x04) {
      right_ = (v & 2) != 0, follows_ = (v & 1) != 0;
    } else if (v >= 0x01) {
      if (v == 1) text_.fill(' '), right_ = true;
      isOwn_ = false, place_ = 0, shift_ = 0;
      ready_ = w.now + 1520 * kMicrosecond;
    }
  }
  std::size_t indexOf(int place) const { return static_cast<std::size_t>(two_ ? ((place & 0x40) != 0 ? kLine : 0) + (place & 0x3F) % kLine : place % (2 * kLine)); }
  std::uint8_t *cell() { return isOwn_ ? &own_[static_cast<std::size_t>(place_ & 0x3F)] : &text_[indexOf(place_)]; }
  void move(int by) {
    if (isOwn_) return void(place_ = (place_ + by) & 0x3F);
    const int next = (static_cast<int>(indexOf(place_)) + by + 2 * kLine) % (2 * kLine);
    place_ = two_ && next >= kLine ? next - kLine + 0x40 : next;
  }
  // Rows 3 and 4 are the second halves of the lines 1 and 2.
  std::size_t shownAt(int row, int column) const {
    const int along = column + row / 2 * Columns + shift_, length = two_ ? kLine : 2 * kLine;
    return static_cast<std::size_t>((two_ && row % 2 == 1 ? kLine : 0) + (along % length + length) % length);
  }
  std::array<std::uint8_t, 8> shape(int row, int column, const World &w) const {
    if (!two_ && row % 2 == 1) return {};
    const std::size_t at = shownAt(row, column);
    const std::uint8_t code = text_[at];
    std::array<std::uint8_t, 8> rows = letterOf(code);
    if (code < 16) std::copy_n(own_.begin() + (code & 7) * 8, 8, rows.begin());
    if (isOwn_ || at != indexOf(place_)) return rows;
    if (cursor_) rows[7] = 0x1F;
    if (blinks_ && w.now / (409600 * kMicrosecond) % 2 == 1) rows.fill(0x1F);
    return rows;
  }

  std::array<std::uint8_t, 2 * kLine> text_{};
  std::array<std::uint8_t, 64> own_{}; // eight letters that the program draws
  std::uint8_t high_ = 0;
  bool four_ = false, second_ = false, two_ = false, isOwn_ = false;
  bool on_ = false, cursor_ = false, blinks_ = false, right_ = true, follows_ = false;
  int place_ = 0, shift_ = 0;
  Nanoseconds ready_ = 0;
};

// With a PCF8574 in front of it.
template <int Columns, int Rows> class Lcd final : public Letters<Columns, Rows> {
public:
  explicit Lcd(std::uint64_t serial) : Letters<Columns, Rows>(serial) {}
  int address(const World &w) const override { return choice(w, 2) == 0 ? 0x27 : 0x3F; }
  bool write(const World &w, std::uint8_t value) override {
    const std::uint8_t before = std::exchange(wires_, value);
    if ((before & kEnable) != 0 && (value & kEnable) == 0) this->clock(w, (before & kIsData) != 0, (before & kReads) != 0, before & 0xF0);
    return true;
  }
  std::uint8_t read(const World &w) override {
    if ((wires_ & kEnable) == 0 || (wires_ & kReads) == 0) return wires_;
    return static_cast<std::uint8_t>((wires_ & 0x0F) | (this->answer(w, (wires_ & kIsData) != 0) & 0xF0));
  }
  std::optional<Picture> picture(const World &w) const override {
    // The voltage at the liquid crystals: from the supply, less what the contrast takes.
    const double volts = w.volts[0].value_or(0) * (0.75 + 0.25 * (w.felt.empty() ? 0.5 : w.felt[0] / 100));
    return this->shown(w, (volts - 3.4) / 0.5, (volts - 4.55) / 0.4, (wires_ & kLight) != 0);
  }

private:
  static constexpr int kIsData = 1, kReads = 2, kEnable = 4, kLight = 8; // the wires; the other four are data
  std::uint8_t wires_ = 0xFF; // the PCF8574 starts with all of them HIGH
};

// With a wire for each bit: VSS, VDD, V0, RS, RW, E, D0 to D7, A and K. It never
// drives its data wires, because no program here reads from it.
template <int Columns, int Rows> class WiredLcd final : public Letters<Columns, Rows> {
public:
  explicit WiredLcd(std::uint64_t serial) : Letters<Columns, Rows>(serial) {}
  void setLevel(const World &w, std::uint32_t pin, bool high) override {
    const std::uint32_t before = levels_, bit = 1u << pin;
    levels_ = high ? levels_ | bit : levels_ & ~bit;
    if (pin == kEnable && !high && (before & bit) != 0) this->clock(w, (levels_ >> kIsData & 1) != 0, (levels_ >> kReads & 1) != 0, static_cast<std::uint8_t>(levels_ >> kFirst & 0xFF));
  }
  std::optional<Picture> picture(const World &w) const override {
    // Without a voltage at V0 there is none at the liquid crystals. Even with 0 V
    // there the letters can still be read.
    const double volts = w.volts[kContrast] ? w.volts[1].value_or(0) - *w.volts[kContrast] : 0;
    const bool lit = w.volts[kAnode] && w.volts[kCathode] && *w.volts[kAnode] - *w.volts[kCathode] > 2.9;
    return this->shown(w, (volts - 3.4) / 0.5, (volts - 4.4) / 1.2, lit);
  }
  std::string_view trouble(const World &w) const override {
    if (!w.volts[kReads]) return "RW is not connected. Connect it to GND, or the display does not listen.";
    if ((levels_ >> kReads & 1) != 0) return "RW is HIGH, so the display does not listen. Connect it to GND.";
    if (!w.volts[kContrast]) return "V0 is not connected, so nothing can be seen. It needs about 0.5 V, from a potentiometer between 5 V and GND.";
    return {};
  }

private:
  static constexpr std::uint32_t kContrast = 2, kIsData = 3, kReads = 4, kEnable = 5, kFirst = 6, kAnode = 14, kCathode = 15;
  // The chip holds open inputs at HIGH, but nobody can rely on E.
  std::uint32_t levels_ = 0x3FFF & ~(1u << kEnable);
};

} // namespace

std::unique_ptr<Device> makeSsd1306(std::uint64_t serial) { return std::make_unique<Ssd1306>(serial); }
std::unique_ptr<Device> makeSh1106(std::uint64_t serial) { return std::make_unique<Sh1106>(serial); }
std::unique_ptr<Device> makeLcd1602(std::uint64_t serial) { return std::make_unique<Lcd<16, 2>>(serial); }
std::unique_ptr<Device> makeLcd2004(std::uint64_t serial) { return std::make_unique<Lcd<20, 4>>(serial); }
std::unique_ptr<Device> makeWired1602(std::uint64_t serial) { return std::make_unique<WiredLcd<16, 2>>(serial); }
std::unique_ptr<Device> makeWired2004(std::uint64_t serial) { return std::make_unique<WiredLcd<20, 4>>(serial); }

} // namespace devices
