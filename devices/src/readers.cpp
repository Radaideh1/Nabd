// SPDX-License-Identifier: GPL-3.0-or-later
// What reads from outside: an MFRC522 with cards of MIFARE Classic 1K, a NEO-6M
// GPS receiver, and a receiver of infrared light with a remote control.
#include "serial.h"
#include "spi.h"

#include <cstdio>
#include <deque>
#include <string>

namespace devices {
namespace {

int chosen(const World &w) { return w.felt.empty() ? 0 : static_cast<int>(std::lround(w.felt[0])); }

// VCC GND RST SCK MISO MOSI SDA
class Mfrc522 : public SpiBytes {
public:
  Mfrc522() : SpiBytes({3, 5, 4, 6}) {
    reset();
    for (std::size_t card = 0; card < kCards; ++card) {
      std::uint8_t *first = &data_[card * kSize];
      std::uint8_t check = 0;
      for (int i = 0; i < 4; ++i) first[i] = kUids[card][i], check ^= kUids[card][i];
      first[4] = check, first[5] = 0x08, first[6] = 0x04;
      // The last block of each sector holds its keys.
      for (std::size_t block = 3; block < 64; block += 4) {
        std::uint8_t *keys = first + 16 * block;
        std::fill(keys, keys + 16, std::uint8_t{0xFF});
        keys[6] = 0xFF, keys[7] = 0x07, keys[8] = 0x80, keys[9] = 0x69;
      }
    }
  }

  void sense(const World &w) override {
    if (const int card = std::clamp(chosen(w), 0, static_cast<int>(kCards)); card != card_) card_ = card, halted_ = selected_ = false, writing_to_ = -1;
  }
  void setLevel(const World &w, std::uint32_t pin, bool high) override {
    if (pin != 2) SpiBytes::setLevel(w, pin, high);
    else if (!high) reset();
  }
  std::vector<std::uint8_t> memory() const override { return {data_.begin(), data_.end()}; }
  void remember(std::span<const std::uint8_t> bytes) override {
    if (bytes.size() == data_.size()) std::copy(bytes.begin(), bytes.end(), data_.begin());
  }

protected:
  void begin(const World &) override { first_ = true; }
  std::uint8_t take(const World &, std::uint8_t byte) override {
    if (first_) {
      first_ = false;
      address_ = byte >> 1 & 0x3F;
      writes_ = (byte & 0x80) == 0;
      return writes_ ? 0 : peek();
    }
    if (writes_) store(byte);
    else if (address_ == kFifo && !fifo_.empty()) fifo_.pop_front();
    return writes_ ? 0 : peek();
  }

private:
  static constexpr std::size_t kCards = 3, kSize = 1024;
  static constexpr std::uint8_t kUids[kCards][4] = {{0xDE, 0xAD, 0xBE, 0xEF}, {0x04, 0x3A, 0x9C, 0x51}, {0x7B, 0x21, 0x66, 0x0F}};
  static constexpr std::uint8_t kCommand = 0x01, kIrq = 0x04, kError = 0x06, kStatus2 = 0x08, kFifo = 0x09, kLevel = 0x0A, kFraming = 0x0D, kVersion = 0x37;
  static constexpr std::uint8_t kReceived = 0x30, kTimedOut = 0x01, kCrypto = 0x08;

  void reset() { registers_.fill(0), registers_[kVersion] = 0x92, fifo_.clear(), selected_ = halted_ = false, writing_to_ = -1; }
  std::uint8_t peek() const {
    if (address_ == kFifo) return fifo_.empty() ? 0 : fifo_.front();
    if (address_ == kLevel) return static_cast<std::uint8_t>(fifo_.size());
    return registers_[address_];
  }
  void store(std::uint8_t byte) {
    switch (address_) {
    case kFifo:
      if (fifo_.size() < 64) fifo_.push_back(byte);
      break;
    case kLevel:
      if (byte & 0x80) fifo_.clear();
      break;
    case kIrq: registers_[kIrq] = (byte & 0x80) != 0 ? registers_[kIrq] | (byte & 0x7F) : registers_[kIrq] & ~byte; break;
    case kCommand:
      registers_[kCommand] = byte;
      if ((byte & 0x0F) == 0x0E) authenticate();
      if ((byte & 0x0F) == 0x0F) reset();
      break;
    case kStatus2:
      registers_[kStatus2] = byte;
      break;
    case kVersion: break;
    case kFraming:
      registers_[kFraming] = byte & 0x7F;
      if ((byte & 0x80) != 0 && (registers_[kCommand] & 0x0F) == 0x0C) transceive();
      break;
    default: registers_[address_] = byte; break;
    }
  }
  std::uint8_t *card() { return &data_[static_cast<std::size_t>(card_ - 1) * kSize]; }
  void authenticate() {
    const std::vector<std::uint8_t> in(fifo_.begin(), fifo_.end());
    fifo_.clear();
    bool good = card_ > 0 && selected_ && in.size() >= 8 && (in[0] == 0x60 || in[0] == 0x61) && in[1] < 64;
    if (good) {
      const std::uint8_t *key = card() + 16 * (in[1] / 4 * 4 + 3) + (in[0] == 0x60 ? 0 : 10);
      good = std::equal(key, key + 6, in.begin() + 2);
    }
    if (good) registers_[kStatus2] |= kCrypto, sector_ = in[1] / 4, registers_[kIrq] |= 0x10;
    else registers_[kIrq] |= kTimedOut;
  }
  // What the card says to what was sent.
  void transceive() {
    const std::vector<std::uint8_t> in(fifo_.begin(), fifo_.end());
    fifo_.clear();
    std::vector<std::uint8_t> out;
    const bool open = card_ > 0 && selected_ && (registers_[kStatus2] & kCrypto) != 0;
    if (card_ > 0 && writing_to_ >= 0 && in.size() == 16) {
      std::copy(in.begin(), in.end(), card() + 16 * writing_to_);
      writing_to_ = -1;
      out = {0x0A};
    } else if (card_ > 0 && in.size() == 1 && in[0] == 0x26 && !halted_) {
      out = {0x04, 0x00};
    } else if (card_ > 0 && !halted_ && in.size() >= 2 && in[0] == 0x93 && in[1] == 0x20) {
      out.assign(card(), card() + 5);
    } else if (card_ > 0 && !halted_ && in.size() >= 6 && in[0] == 0x93 && in[1] == 0x70) {
      selected_ = true;
      out = {0x08};
    } else if (in.size() >= 2 && in[0] == 0x50) {
      halted_ = card_ > 0, selected_ = false;
    } else if (open && in.size() >= 2 && in[1] < 64 && in[1] / 4 == sector_ && in[0] == 0x30) {
      out.assign(card() + 16 * in[1], card() + 16 * in[1] + 16);
      if (in[1] % 4 == 3) std::fill(out.begin(), out.begin() + 6, std::uint8_t{0}); // key A is never told
    } else if (open && in.size() >= 2 && in[1] > 0 && in[1] < 64 && in[1] / 4 == sector_ && in[0] == 0xA0) {
      writing_to_ = in[1];
      out = {0x0A};
    }
    if (out.empty()) registers_[kIrq] |= kTimedOut;
    else registers_[kIrq] |= kReceived;
    fifo_.assign(out.begin(), out.end());
  }

  std::array<std::uint8_t, 64> registers_{};
  std::array<std::uint8_t, kCards * kSize> data_{};
  std::deque<std::uint8_t> fifo_;
  std::uint8_t address_ = 0;
  bool first_ = false, writes_ = false, selected_ = false, halted_ = false;
  int card_ = 0, sector_ = -1, writing_to_ = -1;
};

// Sends the sentences GGA and RMC once in a second. It starts at 2027-01-01 00:00 UTC.
class Neo6m : public SerialDevice {
public:
  Neo6m() : SerialDevice({2, 3, 9600}) {}

  void sense(const World &w) override {
    if (timer_ == kNever) timer_ = (w.now / kSecond + 1) * kSecond;
  }

protected:
  void take(const World &, std::uint8_t) override {} // its settings are not modelled
  void ring(const World &w, Nanoseconds at) override {
    timer_ = at + kSecond;
    const int satellites = std::clamp(chosen(w), 0, 12);
    const bool fix = satellites >= 4; // fewer do not give a position
    const long long all = at / kSecond;
    char time[16], date[16];
    std::snprintf(time, sizeof time, "%02d%02d%02d.00", static_cast<int>(all / 3600 % 24), static_cast<int>(all / 60 % 60), static_cast<int>(all % 60));
    std::snprintf(date, sizeof date, "%02d0127", static_cast<int>(all / 86400 % 31 + 1));
    const double latitude = w.values.empty() ? 0 : w.values[0], longitude = w.values.size() > 1 ? w.values[1] : 0;
    const std::string place = fix ? angle(latitude, 2, "N", "S") + "," + angle(longitude, 3, "E", "W") : std::string(",,,");
    char rest[64];
    std::snprintf(rest, sizeof rest, "%02d,%s,%.1f,M,0.0,M,,", satellites, fix ? "1.0" : "99.9", w.values.size() > 2 ? w.values[2] : 0);
    say(w, sentence("GPGGA," + std::string(time) + "," + place + "," + (fix ? "1," : "0,") + rest));
    say(w, sentence("GPRMC," + std::string(time) + "," + (fix ? "A," : "V,") + place + "," + (fix ? "0.0,0.0," : ",,") + date + ",,," + (fix ? "A" : "N")));
  }

private:
  // Degrees and minutes, as ddmm.mmmm,N
  static std::string angle(double value, int digits, const char *plus, const char *minus) {
    const double all = std::round(std::abs(value) * 600000) / 600000;
    const int degrees = static_cast<int>(all);
    char text[32];
    std::snprintf(text, sizeof text, "%0*d%08.5f,%s", digits, degrees, (all - degrees) * 60, value < 0 ? minus : plus);
    return text;
  }
  static std::string sentence(const std::string &text) {
    unsigned check = 0;
    for (const char c : text) check ^= static_cast<unsigned char>(c);
    char end[8];
    std::snprintf(end, sizeof end, "*%02X\r\n", check);
    return "$" + text + end;
  }
};

// VCC GND OUT. The slider is the key of the remote control that is held: 0 none.
// OUT is HIGH at rest, and LOW while light of 38 kHz arrives (protocol NEC).
class IrReceiver : public Device {
public:
  void sense(const World &w) override {
    const int key = std::clamp(chosen(w), 0, 12);
    if (key == key_) return;
    key_ = key;
    if (key == 0 || !edges_.empty()) return;
    constexpr std::uint8_t kCodes[] = {0x16, 0x0C, 0x18, 0x5E, 0x08, 0x1C, 0x5A, 0x42, 0x52, 0x4A, 0x07, 0x15}; // 0 to 9, -, +
    const std::uint32_t command = kCodes[key - 1];
    const std::uint32_t data = 0x0000FF00u | command << 16 | (~command & 0xFF) << 24; // address 0
    Nanoseconds at = w.now + 100 * kMicrosecond;
    const auto pulse = [&](int low, int high) {
      edges_.push_back(at);
      at += low * kMicrosecond;
      edges_.push_back(at);
      at += high * kMicrosecond;
    };
    pulse(9000, 4500);
    for (int bit = 0; bit < 32; ++bit) pulse(562, (data >> bit & 1) != 0 ? 1687 : 562);
    pulse(562, 0);
  }
  Line line(std::uint32_t pin) const override { return pin != 2 ? Line::Released : low_ ? Line::Low : Line::High; }
  Nanoseconds next() const override { return edges_.empty() ? kNever : edges_.front(); }
  void proceed(const World &) override {
    edges_.pop_front();
    low_ = !low_;
  }

private:
  std::deque<Nanoseconds> edges_;
  int key_ = 0;
  bool low_ = false;
};

} // namespace

std::unique_ptr<Device> makeMfrc522(std::uint64_t) { return std::make_unique<Mfrc522>(); }
std::unique_ptr<Device> makeNeo6m(std::uint64_t) { return std::make_unique<Neo6m>(); }
std::unique_ptr<Device> makeIrReceiver(std::uint64_t) { return std::make_unique<IrReceiver>(); }

} // namespace devices
