// SPDX-License-Identifier: GPL-3.0-or-later
// Buses of machines and buildings: an RS-485 driver (MAX485), a sensor that speaks
// Modbus RTU, and a CAN controller (MCP2515, with its transceiver).
#include "serial.h"
#include "spi.h"

#include <array>
#include <string>
#include <utility>

namespace devices {
namespace {

// True if A is not below B; also while nothing says anything about the bus.
bool busHigh(const World &w, std::size_t a, std::size_t b) {
  return !(a < w.volts.size() && b < w.volts.size() && w.volts[a] && w.volts[b] && *w.volts[a] - *w.volts[b] < -0.2);
}

// VCC GND DI DE RE RO A B
class Max485 : public Device {
public:
  void setLevel(const World &w, std::uint32_t pin, bool high) override {
    if (pin == 2) in_ = high;
    if (pin == 3) drive_ = high;
    if (pin == 4) deaf_ = high;
    change(w);
  }
  void sense(const World &w) override {
    bus_ = busHigh(w, 6, 7);
    change(w);
  }
  Line line(std::uint32_t pin) const override {
    if (pin == 6 || pin == 7) return !shownDrive_ ? Line::Released : (shownIn_ == (pin == 6)) ? Line::High : Line::Low;
    if (pin == 5) return shownDeaf_ ? Line::Released : shownBus_ ? Line::High : Line::Low;
    return Line::Released;
  }
  Nanoseconds next() const override { return due_; }
  void proceed(const World &) override { shownIn_ = in_, shownDrive_ = drive_, shownDeaf_ = deaf_, shownBus_ = bus_, due_ = kNever; }

private:
  void change(const World &w) {
    if (due_ == kNever && (in_ != shownIn_ || drive_ != shownDrive_ || deaf_ != shownDeaf_ || bus_ != shownBus_)) due_ = w.now + 100;
  }
  bool in_ = true, drive_ = false, deaf_ = false, bus_ = true;
  bool shownIn_ = true, shownDrive_ = false, shownDeaf_ = false, shownBus_ = true;
  Nanoseconds due_ = kNever;
};

// VCC GND A B. Registers (holding and input): 0 temperature in tenths of a degree,
// 1 humidity in tenths of a percent, 2 a value that a master can write. 9600 baud.
class ModbusSensor : public SerialDevice {
public:
  ModbusSensor() : SerialDevice({kRx, kTx, 9600}) {}

  void sense(const World &w) override {
    if (!busy()) SerialDevice::setLevel(w, kRx, busHigh(w, 2, 3));
  }
  void setLevel(const World &, std::uint32_t, bool) override {}
  Line line(std::uint32_t pin) const override {
    if ((pin != 2 && pin != 3) || !busy()) return Line::Released;
    return (SerialDevice::line(kTx) == Line::High) == (pin == 2) ? Line::High : Line::Low;
  }

protected:
  // A message ends with a silence of three and a half letters.
  void take(const World &w, std::uint8_t byte) override {
    if (asked_.size() < 256) asked_ += static_cast<char>(byte);
    timer_ = w.now + 4 * kMillisecond;
  }
  void ring(const World &w, Nanoseconds) override {
    const std::string asked = std::exchange(asked_, {});
    const auto at = [&](std::size_t i) { return static_cast<std::uint8_t>(asked[i]); };
    const std::uint8_t mine = w.values.empty() ? 1 : static_cast<std::uint8_t>(std::lround(w.values[0]));
    if (asked.size() != 8 || at(0) != mine || crc(asked.substr(0, 6)) != (at(6) | at(7) << 8)) return;
    const int function = at(1), first = at(2) << 8 | at(3), number = at(4) << 8 | at(5);
    const std::uint16_t registers[] = {tenths(w, 0), tenths(w, 1), written_};
    std::string answer{static_cast<char>(mine), static_cast<char>(function)};
    const auto refuse = [&](int why) { answer = {static_cast<char>(mine), static_cast<char>(function | 0x80), static_cast<char>(why)}; };
    if (function == 3 || function == 4) {
      if (number < 1 || first + number > 3) {
        refuse(2);
      } else {
        answer += static_cast<char>(2 * number);
        for (int i = first; i < first + number; ++i) answer += static_cast<char>(registers[i] >> 8), answer += static_cast<char>(registers[i] & 0xFF);
      }
    } else if (function == 6) {
      if (first != 2) {
        refuse(2);
      } else {
        written_ = static_cast<std::uint16_t>(number);
        answer = asked.substr(0, 6);
      }
    } else {
      refuse(1);
    }
    const int check = crc(answer);
    answer += static_cast<char>(check & 0xFF), answer += static_cast<char>(check >> 8);
    say(w, answer);
  }

private:
  static constexpr std::uint32_t kRx = 100, kTx = 101; // not pins: what is between A and B
  static std::uint16_t tenths(const World &w, std::size_t i) { return static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(10 * (i < w.felt.size() ? w.felt[i] : 0)))); }
  static int crc(const std::string &bytes) {
    int crc = 0xFFFF;
    for (const char c : bytes) {
      crc ^= static_cast<std::uint8_t>(c);
      for (int i = 0; i < 8; ++i) crc = (crc & 1) != 0 ? crc >> 1 ^ 0xA001 : crc >> 1;
    }
    return crc;
  }
  std::string asked_;
  std::uint16_t written_ = 0;
};

// VCC GND SCK MISO MOSI CS INT CANH CANL, with a crystal of 8 MHz.
class Mcp2515 : public SpiBytes {
public:
  Mcp2515() : SpiBytes({2, 4, 3, 5}) { reset(); }

  Line line(std::uint32_t pin) const override { return pin != 6 ? SpiBytes::line(pin) : interrupt_ ? Line::Low : Line::High; }
  Nanoseconds next() const override { return std::min(SpiBytes::next(), show_); }
  void proceed(const World &w) override {
    if (SpiBytes::next() <= w.now) SpiBytes::proceed(w);
    if (show_ <= w.now) show_ = kNever, interrupt_ = (registers_[kFlags] & registers_[kEnable]) != 0;
  }

  std::optional<Waves> sent() override { return std::exchange(out_, std::nullopt); }
  void delivered(const World &w, bool anyone) override {
    registers_[kSendControl] &= static_cast<std::uint8_t>(~0x08);
    if (anyone) {
      registers_[kFlags] |= 0x04, trouble_ = {};
    } else {
      registers_[kSendControl] |= 0x10; // an error: nobody answered
      trouble_ = "Nobody on the CAN bus answered. CANH belongs to CANH, CANL to CANL, and the other side needs power and the same speed.";
    }
    show_ = w.now;
  }
  bool hearsBus(double speed) const override { return (registers_[kStatus] & 0xE0) == 0 && std::abs(bitRate() - speed) < speed / 100; }
  void hear(const World &w, const Waves &waves, double, double) override {
    if (!hearsBus(waves.hertz) || waves.bytes.size() < 13) return;
    // Into the first free of two buffers.
    const int buffer = (registers_[kFlags] & 1) == 0 ? 0 : (registers_[kFlags] & 2) == 0 ? 1 : -1;
    if (buffer < 0) return void(trouble_ = "A CAN frame was lost: the program does not read fast enough.");
    for (std::size_t i = 0; i < 13; ++i) registers_[0x61 + 16 * static_cast<std::size_t>(buffer) + i] = static_cast<std::uint8_t>(waves.bytes[i]);
    registers_[kFlags] |= static_cast<std::uint8_t>(1 << buffer);
    show_ = w.now;
  }
  std::string_view trouble(const World &) const override { return trouble_; }

protected:
  void begin(const World &) override { command_.clear(); }
  std::uint8_t take(const World &w, std::uint8_t byte) override {
    command_.push_back(byte);
    const std::size_t n = command_.size();
    switch (command_[0]) {
    case 0xC0: reset(); show_ = w.now + 100; return 0;
    case 0x03: return n >= 2 ? registers_[(command_[1] + n - 2) & 0x7F] : 0;
    case 0x02:
      if (n >= 3) store(w, (command_[1] + n - 3) & 0x7F, byte);
      return 0;
    case 0x05:
      if (n == 4) store(w, command_[1] & 0x7F, static_cast<std::uint8_t>((registers_[command_[1] & 0x7F] & ~command_[2]) | (byte & command_[2])));
      return 0;
    case 0xA0: return static_cast<std::uint8_t>(registers_[kFlags] & 3);
    case 0x81: store(w, kSendControl, static_cast<std::uint8_t>(registers_[kSendControl] | 0x08)); return 0;
    default: return 0;
    }
  }

private:
  static constexpr std::size_t kStatus = 0x0E, kControl = 0x0F, kEnable = 0x2B, kFlags = 0x2C, kSendControl = 0x30;
  void reset() { registers_.fill(0), registers_[kControl] = 0x87, registers_[kStatus] = 0x80, out_.reset(), trouble_ = {}; }
  double bitRate() const {
    const int quantum = 2 * ((registers_[0x2A] & 0x3F) + 1);
    const int count = 1 + (registers_[0x29] & 7) + 1 + (registers_[0x29] >> 3 & 7) + 1 + (registers_[0x28] & 7) + 1;
    return 8e6 / (quantum * count);
  }
  void store(const World &w, std::size_t address, std::uint8_t byte) {
    if (address == kStatus) return;
    registers_[address] = byte;
    if (address == kControl) registers_[kStatus] = static_cast<std::uint8_t>(byte & 0xE0);
    if (address == kSendControl && (byte & 0x08) != 0) transmit();
    show_ = w.now + 100;
  }
  void transmit() {
    const int mode = registers_[kStatus] & 0xE0;
    std::string bytes(registers_.begin() + 0x31, registers_.begin() + 0x31 + 13);
    if (mode == 0x40) { // loopback: it hears itself only
      registers_[kSendControl] &= static_cast<std::uint8_t>(~0x08);
      registers_[kFlags] |= 0x05;
      for (std::size_t i = 0; i < 13; ++i) registers_[0x61 + i] = static_cast<std::uint8_t>(bytes[i]);
    } else if (mode == 0) {
      const int data = std::min(registers_[0x35] & 15, 8), head = (registers_[0x32] & 8) != 0 ? 67 : 47;
      const auto time = static_cast<Nanoseconds>(std::llround((head + 8 * data) / bitRate() * 1e9));
      Waves waves;
      waves.hertz = bitRate(), waves.airtime = time, waves.bytes = std::move(bytes), waves.wired = true;
      out_ = std::move(waves);
    }
  }
  std::array<std::uint8_t, 128> registers_{};
  std::vector<std::uint8_t> command_;
  bool interrupt_ = false;
  Nanoseconds show_ = kNever;
  std::optional<Waves> out_;
  std::string_view trouble_;
};

// VCC GND CTX CRX CANH CANL: the transceiver beside the CAN controller of the ESP32.
// The controller itself is in driver/twai.h, which speaks to it at 1 MBd on CTX
// and CRX: 'S' and the speed, or 'F' and a frame of 13 bytes; back come 'F' and a
// frame, 'A' (somebody has it) or 'N' (nobody answered).
class Sn65hvd230 : public SerialDevice {
public:
  Sn65hvd230() : SerialDevice({2, 3, 1000000}) {}

  std::optional<Waves> sent() override { return std::exchange(out_, std::nullopt); }
  void delivered(const World &w, bool anyone) override { say(w, std::string(1, anyone ? 'A' : 'N')); }
  bool hearsBus(double speed) const override { return std::abs(rate_ - speed) < 1; }
  void hear(const World &w, const Waves &waves, double, double) override {
    if (hearsBus(waves.hertz)) say(w, 'F' + waves.bytes);
  }

protected:
  void take(const World &w, std::uint8_t byte) override {
    message_ += static_cast<char>(byte);
    if (message_[0] == 'S' && message_.size() == 2) {
      rate_ = 25000.0 * static_cast<std::uint8_t>(message_[1]);
      message_.clear();
    } else if (message_[0] == 'F' && message_.size() == 14) {
      if (rate_ > 0) {
        const bool extended = (message_[2] & 8) != 0;
        const int data = std::min(message_[5] & 15, 8);
        Waves waves;
        waves.hertz = rate_, waves.bytes = message_.substr(1), waves.wired = true;
        waves.airtime = static_cast<Nanoseconds>(std::llround(((extended ? 67 : 47) + 8 * data) / rate_ * 1e9));
        out_ = std::move(waves);
      }
      message_.clear();
    } else if (message_[0] != 'S' && message_[0] != 'F') {
      message_.clear();
    }
    timer_ = w.now + kMillisecond; // what is left of a broken message is forgotten
  }
  void ring(const World &, Nanoseconds) override { message_.clear(); }

private:
  std::string message_;
  double rate_ = 0;
  std::optional<Waves> out_;
};

} // namespace

std::unique_ptr<Device> makeSn65hvd230(std::uint64_t) { return std::make_unique<Sn65hvd230>(); }
std::unique_ptr<Device> makeMax485(std::uint64_t) { return std::make_unique<Max485>(); }
std::unique_ptr<Device> makeModbusSensor(std::uint64_t) { return std::make_unique<ModbusSensor>(); }
std::unique_ptr<Device> makeMcp2515(std::uint64_t) { return std::make_unique<Mcp2515>(); }

} // namespace devices

namespace devices {
namespace {

// VCC GND SCK MISO MOSI CS. Of the W5500 only what tells that it is there: the
// sockets of a program go over the network of the simulator.
class W5500 : public SpiBytes {
public:
  W5500() : SpiBytes({2, 4, 3, 5}) {}

protected:
  void begin(const World &) override { count_ = 0, address_ = 0; }
  std::uint8_t take(const World &, std::uint8_t byte) override {
    if (count_ < 2) address_ = address_ << 8 | byte;
    ++count_;
    // After the address and the control byte comes the data: the version register
    // says 4, and PHYCFGR says that a cable with 100 Mbit/s is there.
    const int at = address_ + count_ - 3;
    return count_ < 3 ? 0 : at == 0x39 ? 0x04 : at == 0x2E ? 0xBF : 0;
  }

private:
  int count_ = 0, address_ = 0;
};

} // namespace

std::unique_ptr<Device> makeW5500(std::uint64_t) { return std::make_unique<W5500>(); }

} // namespace devices
