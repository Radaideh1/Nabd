// SPDX-License-Identifier: GPL-3.0-or-later
// LoRa chips. The SX1276 is used through its registers, the SX1262 through commands.
#include "spi.h"

#include <cmath>
#include <cstdlib>
#include <string>

namespace devices {
namespace {

// Time on air of a LoRa packet, as the maker of the chips gives it.
Nanoseconds airtime(int spreading, double bandwidth, int coding, int preamble, std::size_t bytes, bool crc, bool implicit) {
  const double symbol = std::pow(2.0, spreading) / bandwidth; // seconds
  const int slow = symbol > 0.016 ? 1 : 0;                    // long symbols are sent with fewer bits
  const double bits = 8.0 * static_cast<double>(bytes) - 4 * spreading + 28 + (crc ? 16 : 0) - (implicit ? 20 : 0);
  const double symbols = 8 + std::max(std::ceil(bits / (4 * (spreading - 2 * slow))) * (coding + 4), 0.0);
  return static_cast<Nanoseconds>(std::llround((preamble + 4.25 + symbols) * symbol * 1e9));
}

// Why a packet cannot be read; empty if it can.
std::string_view differs(const Waves &w, double hertz, double bandwidth, int spreading, int sync) {
  if (std::abs(w.hertz - hertz) > bandwidth / 4) return "A packet came on another frequency, so it is not heard.";
  if (w.spreading != spreading) return "A packet came with another spreading factor, so it cannot be read.";
  if (w.bandwidth != bandwidth) return "A packet came with another bandwidth, so it cannot be read.";
  if (w.sync != sync) return "A packet came with another sync word, so it is not passed on.";
  return {};
}

// VCC GND SCK MISO MOSI NSS RST DIO0
constexpr std::uint32_t kReset = 6, kDio = 7;
constexpr double kBandwidths[] = {7.8e3, 10.4e3, 15.6e3, 20.8e3, 31.25e3, 41.7e3, 62.5e3, 125e3, 250e3, 500e3};
enum Register : std::uint8_t {
  kFifo = 0x00, kMode = 0x01, kFrequency = 0x06, kPower = 0x09, kPointer = 0x0D, kSendAt = 0x0E, kReceiveAt = 0x0F,
  kPacketAt = 0x10, kFlags = 0x12, kCount = 0x13, kSnr = 0x19, kStrength = 0x1A, kConfig1 = 0x1D, kConfig2 = 0x1E,
  kPreamble = 0x20, kLength = 0x22, kSync = 0x39, kMapping = 0x40, kVersion = 0x42
};
constexpr std::uint8_t kSent = 0x08, kReceived = 0x40, kHeader = 0x10;

class Sx1276 : public SpiBytes {
public:
  Sx1276() : SpiBytes({2, 4, 3, 5}) { reset(); }

  void setLevel(const World &w, std::uint32_t pin, bool high) override {
    if (pin != kReset) {
      SpiBytes::setLevel(w, pin, high);
    } else if (!high) {
      reset();
      show_ = w.now + 100;
    }
  }
  Line line(std::uint32_t pin) const override {
    return pin != kDio ? SpiBytes::line(pin) : raised_ ? Line::High : Line::Low;
  }
  Nanoseconds next() const override { return std::min({SpiBytes::next(), done_, show_}); }
  void proceed(const World &w) override {
    if (SpiBytes::next() <= w.now) SpiBytes::proceed(w);
    if (done_ <= w.now) {
      done_ = kNever;
      registers_[kFlags] |= kSent;
      setMode(1);
      show_ = w.now;
    }
    if (show_ <= w.now) {
      show_ = kNever;
      const int what = registers_[kMapping] >> 6;
      raised_ = (registers_[kFlags] & (what == 0 ? kReceived : what == 1 ? kSent : 0)) != 0;
    }
  }

  std::optional<Waves> sent() override { return std::exchange(out_, std::nullopt); }
  void hear(const World &w, const Waves &waves, double rssi, double snr) override {
    const int mode = registers_[kMode] & 7;
    if ((registers_[kMode] & 0x80) == 0 || (mode != 5 && mode != 6)) return;
    trouble_ = differs(waves, hertz(), bandwidth(), spreading(), registers_[kSync]);
    if (!trouble_.empty()) return;
    const std::uint8_t at = registers_[kReceiveAt];
    for (std::size_t i = 0; i < waves.bytes.size(); ++i) fifo_[static_cast<std::uint8_t>(at + i)] = static_cast<std::uint8_t>(waves.bytes[i]);
    registers_[kPacketAt] = at;
    registers_[kCount] = static_cast<std::uint8_t>(waves.bytes.size());
    registers_[kSnr] = static_cast<std::uint8_t>(static_cast<int>(std::lround(snr * 4)));
    registers_[kStrength] = static_cast<std::uint8_t>(std::clamp<long>(std::lround(rssi + offset()), 0, 255));
    registers_[kFlags] |= kReceived | kHeader;
    if (mode == 6) setMode(1);
    show_ = w.now;
  }
  std::string_view trouble(const World &) const override { return trouble_; }

protected:
  void begin(const World &) override { first_ = true; }
  std::uint8_t take(const World &w, std::uint8_t byte) override {
    if (first_) {
      first_ = false;
      address_ = byte & 0x7F;
      writing_ = (byte & 0x80) != 0;
      return writing_ ? 0 : peek();
    }
    if (writing_) store(w, byte);
    if (address_ == kFifo) {
      if (!writing_) ++registers_[kPointer];
    } else {
      address_ = (address_ + 1) & 0x7F;
    }
    return writing_ ? 0 : peek();
  }

private:
  void reset() {
    registers_.fill(0);
    registers_[kMode] = 0x09, registers_[kFrequency] = 0x6C, registers_[kFrequency + 1] = 0x80, registers_[kPower] = 0x4F;
    registers_[kSendAt] = 0x80, registers_[kConfig1] = 0x72, registers_[kConfig2] = 0x70, registers_[kPreamble + 1] = 8;
    registers_[kLength] = 1, registers_[kSync] = 0x12, registers_[kVersion] = 0x12;
    done_ = kNever, out_.reset(), trouble_ = {};
  }
  std::uint8_t peek() const { return address_ == kFifo ? fifo_[registers_[kPointer]] : registers_[address_]; }
  void setMode(int mode) { registers_[kMode] = static_cast<std::uint8_t>((registers_[kMode] & ~7) | mode); }
  void store(const World &w, std::uint8_t byte) {
    switch (address_) {
    case kFifo: fifo_[registers_[kPointer]++] = byte; return;
    case kFlags: registers_[kFlags] &= static_cast<std::uint8_t>(~byte); break;
    case kVersion: return;
    case kMode:
      registers_[kMode] = byte;
      if ((byte & 7) != 3) done_ = kNever;
      else if (byte & 0x80) transmit(w);
      return;
    default: registers_[address_] = byte; break;
    }
    if (address_ == kFlags || address_ == kMapping) show_ = w.now + 100;
  }
  double hertz() const {
    const std::uint32_t steps = static_cast<std::uint32_t>(registers_[kFrequency]) << 16 | static_cast<std::uint32_t>(registers_[kFrequency + 1]) << 8 | registers_[kFrequency + 2];
    return steps * 32e6 / (1 << 19);
  }
  double offset() const { return hertz() > 779e6 ? 157 : 164; }
  double bandwidth() const { return kBandwidths[std::min(registers_[kConfig1] >> 4, 9)]; }
  int spreading() const { return std::clamp(registers_[kConfig2] >> 4, 6, 12); }
  void transmit(const World &w) {
    std::string bytes;
    for (std::size_t i = 0; i < registers_[kLength]; ++i) bytes += static_cast<char>(fifo_[static_cast<std::uint8_t>(registers_[kSendAt] + i)]);
    const int preamble = registers_[kPreamble] << 8 | registers_[kPreamble + 1];
    const Nanoseconds time = airtime(spreading(), bandwidth(), registers_[kConfig1] >> 1 & 7, preamble, bytes.size(), (registers_[kConfig2] & 4) != 0, (registers_[kConfig1] & 1) != 0);
    // With the pin PA_BOOST: 2 dBm and more.
    const double dbm = (registers_[kPower] & 0x80) != 0 ? 2 + (registers_[kPower] & 15) : (registers_[kPower] & 15) - 1;
    done_ = w.now + time;
    out_ = Waves{hertz(), bandwidth(), spreading(), registers_[kSync], dbm, time, std::move(bytes)};
  }

  std::array<std::uint8_t, 128> registers_{};
  std::array<std::uint8_t, 256> fifo_{};
  std::uint8_t address_ = 0;
  bool first_ = false, writing_ = false, raised_ = false;
  Nanoseconds done_ = kNever, show_ = kNever;
  std::optional<Waves> out_;
  std::string_view trouble_;
};

} // namespace

std::unique_ptr<Device> makeSx1276(std::uint64_t) { return std::make_unique<Sx1276>(); }

} // namespace devices
