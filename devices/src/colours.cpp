// SPDX-License-Identifier: GPL-3.0-or-later
// Colour displays on SPI: ST7735, ST7789 and ILI9341. They take the same commands
// and differ in their size and in how the glass is mounted.
#include "spi.h"

#include <array>
#include <utility>

namespace devices {
namespace {

struct Panel {
  int columns, rows;         // that can be seen
  int memoryRows;            // the chip can have more
  bool upFromRight, upFromBottom; // where its first column and row are when it stands upright
  bool blueFirst;            // the order of the colours of the glass
  bool inverted;             // it needs the command for inverted colours to look right
  bool openSelect, openLight; // what it does without a wire at CS and at its light
  double fastest;
};
constexpr Panel kSt7735{128, 160, 160, true, true, false, false, false, false, 40e6};
constexpr Panel kSt7789{240, 240, 320, true, true, false, true, true, true, 80e6};
constexpr Panel kIli9341{240, 320, 320, true, false, true, false, false, false, 80e6};

// VCC, GND, CS, RST, DC, SDA, SCK and LED
class Tft final : public SpiBytes {
public:
  Tft(const Panel &panel, std::uint64_t serial) : SpiBytes({6, 5, kNoPin, 2, 0b1001}), panel_(panel), memory_(static_cast<std::size_t>(panel.columns * panel.memoryRows)) {
    std::uint32_t v = static_cast<std::uint32_t>(serial * 2654435761u) | 1; // anything, but always the same
    for (std::uint32_t &dot : memory_) v ^= v << 13, v ^= v >> 17, v ^= v << 5, dot = v & 0xFFFFFF;
    reset();
  }
  bool isSelected() const override { return told_ ? SpiBytes::isSelected() : panel_.openSelect; }
  double fastest(const World &) const override { return panel_.fastest; }
  void setLevel(const World &w, std::uint32_t pin, bool high) override {
    if (pin == kSelect) told_ = true;
    if (pin == kCommand) isData_ = high;
    if (pin == kReset && !high) reset();
    SpiBytes::setLevel(w, pin, high);
  }

  std::optional<Picture> picture(const World &w) const override {
    Picture p{.width = panel_.columns, .height = panel_.rows, .lit = isLit(w), .kind = Picture::Kind::Colours, .colours = std::vector<std::uint32_t>(static_cast<std::size_t>(panel_.columns * panel_.rows))};
    if (!on_ || asleep_) return p;
    const bool swapped = ((order_ & 0x08) != 0) != panel_.blueFirst;
    const std::uint32_t turned = inverted_ != panel_.inverted ? 0xFFFFFF : 0;
    for (int y = 0; y < panel_.rows; ++y) {
      int row = panel_.upFromBottom ? panel_.rows - 1 - y : y;
      if (row >= top_ && row < top_ + moving_ && scroll_ >= top_) row = top_ + (row - top_ + scroll_ - top_) % moving_;
      const std::uint32_t *line = &memory_[static_cast<std::size_t>(row * panel_.columns)];
      for (int x = 0; x < panel_.columns; ++x) {
        std::uint32_t c = line[panel_.upFromRight ? panel_.columns - 1 - x : x] ^ turned;
        if (swapped) c = (c & 0xFF) << 16 | (c & 0xFF00) | c >> 16;
        p.colours[static_cast<std::size_t>(y * panel_.columns + x)] = c;
      }
    }
    return p;
  }
  std::string_view trouble(const World &w) const override {
    if (!w.volts[kCommand]) return "DC of the display is not connected, so it cannot tell commands from colours.";
    if (bytes_ > 200 && !changed_) return "DC of the display never changes. Is it at the GPIO that the program names?";
    if (!isLit(w)) return "The light of the display is off. Connect LED to 3.3 V.";
    return {};
  }

private:
  static constexpr std::uint32_t kSelect = 2, kReset = 3, kCommand = 4, kLed = 7;
  bool isLit(const World &w) const { return w.volts[kLed] ? *w.volts[kLed] > 2.5 : panel_.openLight; }
  void reset() {
    command_ = 0, count_ = 0, order_ = 0, wide_ = false;
    left_ = top0_ = 0, right_ = panel_.columns - 1, bottom_ = panel_.memoryRows - 1;
    on_ = false, asleep_ = true, inverted_ = false;
    top_ = 0, moving_ = panel_.memoryRows, scroll_ = 0;
  }

  void begin(const World &) override {}
  std::uint8_t take(const World &, std::uint8_t byte) override {
    ++bytes_;
    changed_ = changed_ || (bytes_ > 1 && isData_ != wasData_);
    wasData_ = isData_;
    if (!isData_) {
      command_ = byte, count_ = 0;
      switch (byte) {
      case 0x01: reset(); break;
      case 0x10: case 0x11: asleep_ = byte == 0x10; break;
      case 0x20: case 0x21: inverted_ = byte == 0x21; break;
      case 0x28: case 0x29: on_ = byte == 0x29; break;
      case 0x2C: x_ = left_, y_ = top0_; break;
      default: break; // all others wait for their numbers, or change only voltages and times
      }
      return 0xFF;
    }
    if (command_ == 0x2C || command_ == 0x3C) return colour(byte), std::uint8_t{0xFF};
    if (count_ < given_.size()) given_[count_] = byte;
    ++count_;
    const auto pair = [this](std::size_t at) { return given_[at] << 8 | given_[at + 1]; };
    if (command_ == 0x2A && count_ == 4) left_ = pair(0), right_ = pair(2);
    if (command_ == 0x2B && count_ == 4) top0_ = pair(0), bottom_ = pair(2);
    if (command_ == 0x33 && count_ == 4) top_ = std::min(pair(0), panel_.memoryRows - 1), moving_ = std::clamp(pair(2), 1, panel_.memoryRows - top_);
    if (command_ == 0x36 && count_ == 1) order_ = byte;
    if (command_ == 0x37 && count_ == 2) scroll_ = pair(0) % panel_.memoryRows;
    if (command_ == 0x3A && count_ == 1) wide_ = (byte & 7) == 6;
    return 0xFF;
  }
  // Two bytes for a dot, or three.
  void colour(std::uint8_t byte) {
    given_[count_++] = byte;
    if (count_ < (wide_ ? 3u : 2u)) return;
    count_ = 0;
    std::uint32_t c = 0;
    if (wide_) {
      c = static_cast<std::uint32_t>(given_[0] & 0xFC) << 16 | static_cast<std::uint32_t>(given_[1] & 0xFC) << 8 | (given_[2] & 0xFCu);
    } else {
      const std::uint32_t v = static_cast<std::uint32_t>(given_[0]) << 8 | given_[1], r = v >> 11, g = v >> 5 & 63, b = v & 31;
      c = (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
    }
    const bool turned = (order_ & 0x20) != 0; // rows and columns change places
    int column = turned ? y_ : x_, row = turned ? x_ : y_;
    if ((order_ & 0x40) != 0) column = panel_.columns - 1 - column;
    if ((order_ & 0x80) != 0) row = panel_.memoryRows - 1 - row;
    if (column >= 0 && column < panel_.columns && row >= 0 && row < panel_.memoryRows) memory_[static_cast<std::size_t>(row * panel_.columns + column)] = c;
    if (++x_ > right_) {
      x_ = left_;
      if (++y_ > bottom_) y_ = top0_;
    }
  }

  const Panel &panel_;
  std::vector<std::uint32_t> memory_;
  std::array<std::uint8_t, 6> given_{};
  std::size_t count_ = 0;
  std::uint64_t bytes_ = 0;
  std::uint8_t command_ = 0, order_ = 0;
  bool told_ = false, isData_ = false, wasData_ = false, changed_ = false, wide_ = false, on_ = false, asleep_ = true, inverted_ = false;
  int left_ = 0, right_ = 0, top0_ = 0, bottom_ = 0, x_ = 0, y_ = 0;
  int top_ = 0, moving_ = 1, scroll_ = 0; // the area that can be moved up and down
};

} // namespace

std::unique_ptr<Device> makeSt7735(std::uint64_t serial) { return std::make_unique<Tft>(kSt7735, serial); }
std::unique_ptr<Device> makeSt7789(std::uint64_t serial) { return std::make_unique<Tft>(kSt7789, serial); }
std::unique_ptr<Device> makeIli9341(std::uint64_t serial) { return std::make_unique<Tft>(kIli9341, serial); }

} // namespace devices
