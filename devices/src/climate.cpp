// SPDX-License-Identifier: GPL-3.0-or-later
// Temperature, humidity and pressure over I2C: BME280, BMP280, SHT31, AHT20.
#include "devices/bme280.h"
#include "kinds.h"

#include <array>
#include <utility>
#include <vector>

namespace devices {

namespace bme280 {

// Temperature and pressure: the example of the data sheet of the BMP280.
struct Calibration {
  double t1, t2, t3;
  double p1, p2, p3, p4, p5, p6, p7, p8, p9;
  double h1, h2, h3, h4, h5, h6;
};
constexpr Calibration kNumbers{27504, 26435, -1000, 36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000, 75, 362, 0, 324, 50, 30};

double fine(double raw) {
  const Calibration &c = kNumbers;
  const double a = (raw / 16384 - c.t1 / 1024) * c.t2, b = raw / 131072 - c.t1 / 8192;
  return a + b * b * c.t3;
}
double celsius(double raw) { return fine(raw) / 5120; }

double pascal(double raw, double fine) {
  const Calibration &c = kNumbers;
  const double t = fine / 2 - 64000;
  const double offset = (t * t * c.p6 / 32768 + t * c.p5 * 2) / 4 + c.p4 * 65536;
  const double scale = (1 + (c.p3 * t * t / 524288 + c.p2 * t) / 524288 / 32768) * c.p1;
  const double p = (1048576 - raw - offset / 4096) * 6250 / scale;
  return p + (c.p9 * p * p / 2147483648.0 + p * c.p8 / 32768 + c.p7) / 16;
}

double humidity(double raw, double fine) {
  const Calibration &c = kNumbers;
  const double t = fine - 76800;
  const double h = (raw - (c.h4 * 64 + c.h5 / 16384 * t)) * (c.h2 / 65536 * (1 + c.h6 / 67108864 * t * (1 + c.h3 / 67108864 * t)));
  return std::clamp(h * (1 - c.h1 * h / 524288), 0.0, 100.0);
}

namespace {
// The number for which a function that always rises comes closest to a value.
template <typename Function> std::int32_t inverse(double wanted, std::int32_t low, std::int32_t high, Function of) {
  while (low < high) {
    const std::int32_t middle = low + (high - low) / 2;
    if (of(middle) < wanted) low = middle + 1;
    else high = middle;
  }
  return low > 0 && std::abs(of(low - 1) - wanted) < std::abs(of(low) - wanted) ? low - 1 : low;
}
} // namespace

std::int32_t rawTemperature(double wanted) {
  return inverse(wanted, 0, 0xFFFFF, [](std::int32_t raw) { return celsius(raw); });
}
std::int32_t rawPressure(double wanted, double fine) { // it falls
  return 0xFFFFF - inverse(wanted, 0, 0xFFFFF, [fine](std::int32_t raw) { return pascal(0xFFFFF - raw, fine); });
}
std::int32_t rawHumidity(double wanted, double fine) {
  return inverse(wanted, 0, 0xFFFF, [fine](std::int32_t raw) { return humidity(raw, fine); });
}

} // namespace bme280

namespace {

template <bool Humid> class Climate final : public Device {
public:
  Climate() {
    const auto put = [this](std::size_t at, double value) {
      const auto v = static_cast<std::int32_t>(value);
      registers_[at] = byteOf(v, 0), registers_[at + 1] = byteOf(v, 8);
    };
    const bme280::Calibration &c = bme280::kNumbers;
    std::size_t at = 0x88;
    for (const double v : {c.t1, c.t2, c.t3, c.p1, c.p2, c.p3, c.p4, c.p5, c.p6, c.p7, c.p8, c.p9}) put(at, v), at += 2;
    registers_[0xD0] = Humid ? 0x60 : 0x58;
    if constexpr (Humid) {
      const auto h4 = static_cast<std::int32_t>(c.h4), h5 = static_cast<std::int32_t>(c.h5);
      registers_[0xA1] = byteOf(static_cast<std::int32_t>(c.h1), 0);
      put(0xE1, c.h2);
      registers_[0xE3] = byteOf(static_cast<std::int32_t>(c.h3), 0);
      registers_[0xE4] = byteOf(h4, 4);
      registers_[0xE5] = static_cast<std::uint8_t>((h4 & 0xF) | (h5 & 0xF) << 4);
      registers_[0xE6] = byteOf(h5, 4);
      registers_[0xE7] = byteOf(static_cast<std::int32_t>(c.h6), 0);
    }
    restart();
  }

  int address(const World &w) const override { return 0x76 + choice(w, 2); }
  bool start(const World &w, bool read) override {
    if (!read) isPointer_ = true;
    update(w);
    return true;
  }
  // Pairs of a register and its value.
  bool write(const World &w, std::uint8_t value) override {
    if (std::exchange(isPointer_, !isPointer_)) {
      pointer_ = value;
      return true;
    }
    if (pointer_ == 0xE0 && value == 0xB6) return restart(), true;
    if (pointer_ == 0xF2 && Humid) registers_[0xF2] = value & 7;
    if (pointer_ == 0xF5) registers_[0xF5] = value;
    if (pointer_ == 0xF4) {
      registers_[0xF4] = value;
      humidity_ = registers_[0xF2]; // counts from here on
      ready_ = mode() == 0 ? kNever : w.now + duration();
    }
    return true;
  }
  std::uint8_t read(const World &) override { return registers_[pointer_++]; }

private:
  int mode() const { return registers_[0xF4] & 3; } // 0 sleeps, 1 and 2 once, 3 always
  int temperatureOn() const { return registers_[0xF4] >> 5; }
  int pressureOn() const { return registers_[0xF4] >> 2 & 7; }
  Nanoseconds duration() const {
    const auto times = [](int setting) { return setting == 0 ? 0 : 1 << std::min(setting - 1, 4); };
    const int t = times(temperatureOn()), p = times(pressureOn()), h = times(humidity_);
    return kMillisecond + 2 * kMillisecond * (t + p + h) + 500 * kMicrosecond * ((p > 0) + (h > 0)); // the typical time
  }
  void restart() {
    for (std::size_t r = 0xF2; r < 0xF6; ++r) registers_[r] = 0;
    humidity_ = 0;
    ready_ = kNever;
    store(0x80000, 0x80000, 0x8000);
  }
  void store(std::int32_t pressure, std::int32_t temperature, std::int32_t humidity) {
    std::size_t at = 0xF7;
    for (const std::int32_t v : {pressure, temperature}) registers_[at++] = byteOf(v, 12), registers_[at++] = byteOf(v, 4), registers_[at++] = static_cast<std::uint8_t>((v & 0xF) << 4);
    if constexpr (Humid) registers_[0xFD] = byteOf(humidity, 8), registers_[0xFE] = byteOf(humidity, 0);
  }
  void update(const World &w) {
    const bool busy = ready_ != kNever && w.now < ready_;
    registers_[0xF3] = busy && mode() != 3 ? 8 : 0;
    if (ready_ == kNever || busy) return;
    const std::int32_t t = bme280::rawTemperature(w.felt[0]);
    const double fine = bme280::fine(t);
    store(pressureOn() ? bme280::rawPressure(w.felt[Humid ? 2 : 1] * 100, fine) : 0x80000, temperatureOn() ? t : 0x80000, humidity_ ? bme280::rawHumidity(w.felt[1], fine) : 0x8000);
    if (mode() == 3) return;
    ready_ = kNever;
    registers_[0xF4] &= 0xFC;
  }

  std::array<std::uint8_t, 256> registers_{};
  std::uint8_t pointer_ = 0;
  bool isPointer_ = true;
  int humidity_ = 0;
  Nanoseconds ready_ = kNever;
};

// Both others have the same way to check a message.
std::uint8_t checksum(std::span<const std::uint8_t> bytes) {
  std::uint8_t crc = 0xFF;
  for (const std::uint8_t b : bytes) {
    crc = static_cast<std::uint8_t>(crc ^ b);
    for (int i = 0; i < 8; ++i) crc = static_cast<std::uint8_t>((crc & 0x80) != 0 ? crc << 1 ^ 0x31 : crc << 1);
  }
  return crc;
}

class Sht31 final : public Device {
public:
  int address(const World &w) const override { return 0x44 + choice(w, 2); }
  bool start(const World &w, bool read) override {
    if (!read) return command_.clear(), true;
    at_ = 0;
    if (w.now < ready_) return false; // it does not answer before it is done
    return !answer_.empty();
  }
  bool write(const World &w, std::uint8_t value) override {
    command_.push_back(value);
    if (command_.size() != 2) return true;
    const int command = command_[0] << 8 | command_[1];
    const bool holds = command_[0] == 0x2C; // it holds the clock until it is done
    if (command_[0] == 0x24 || holds) {
      const int kind = command_[1];
      const double milliseconds = kind == 0x00 || kind == 0x06 ? 15 : kind == 0x0B || kind == 0x0D ? 6 : 4;
      ready_ = holds ? w.now : w.now + static_cast<Nanoseconds>(milliseconds * 1e6);
      answer_.clear();
      add(rounded((w.felt[0] + 45) / 175 * 65535, 0, 65535));
      add(rounded(w.felt[1] / 100 * 65535, 0, 65535));
    } else if (command == 0xF32D) {
      answer_.clear();
      add(heats_ ? 0x2000 : 0);
    } else if (command == 0x306D || command == 0x3066) {
      heats_ = command == 0x306D;
    } else if (command == 0x30A2) {
      answer_.clear(), heats_ = false;
    }
    return true;
  }
  std::uint8_t read(const World &) override { return at_ < answer_.size() ? answer_[at_++] : 0xFF; }

private:
  void add(std::int32_t word) {
    const std::array<std::uint8_t, 2> bytes{byteOf(word, 8), byteOf(word, 0)};
    answer_.insert(answer_.end(), {bytes[0], bytes[1], checksum(bytes)});
  }
  std::vector<std::uint8_t> command_, answer_;
  std::size_t at_ = 0;
  Nanoseconds ready_ = 0;
  bool heats_ = false;
};

class Aht20 final : public Device {
public:
  int address(const World &) const override { return 0x38; }
  bool start(const World &w, bool read) override {
    if (!read) return command_.clear(), true;
    at_ = 0;
    const bool busy = w.now < ready_;
    answer_[0] = static_cast<std::uint8_t>((busy ? 0x80 : 0) | (isSet_ ? 0x18 : 0x10));
    if (!busy && measures_) {
      measures_ = false;
      const std::int32_t h = rounded(humidity_ / 100 * 1048576, 0, 1048575), t = rounded((temperature_ + 50) / 200 * 1048576, 0, 1048575);
      answer_[1] = byteOf(h, 12), answer_[2] = byteOf(h, 4);
      answer_[3] = static_cast<std::uint8_t>((h & 0xF) << 4 | t >> 16);
      answer_[4] = byteOf(t, 8), answer_[5] = byteOf(t, 0);
    }
    answer_[6] = checksum(std::span(answer_).first(6));
    return true;
  }
  bool write(const World &w, std::uint8_t value) override {
    command_.push_back(value);
    if (command_[0] == 0xBE && command_.size() == 3) isSet_ = true, ready_ = w.now + 10 * kMillisecond;
    if (command_[0] == 0xBA) isSet_ = false, ready_ = w.now + 20 * kMillisecond;
    if (command_[0] == 0xAC && command_.size() == 3) {
      measures_ = true;
      ready_ = w.now + 80 * kMillisecond;
      temperature_ = w.felt[0], humidity_ = w.felt[1];
    }
    return true;
  }
  std::uint8_t read(const World &) override { return at_ < answer_.size() ? answer_[at_++] : 0xFF; }

private:
  std::vector<std::uint8_t> command_;
  std::array<std::uint8_t, 7> answer_{};
  std::size_t at_ = 0;
  Nanoseconds ready_ = 0;
  bool isSet_ = false, measures_ = false;
  double temperature_ = 0, humidity_ = 0;
};

} // namespace

std::unique_ptr<Device> makeBme280(std::uint64_t) { return std::make_unique<Climate<true>>(); }
std::unique_ptr<Device> makeBmp280(std::uint64_t) { return std::make_unique<Climate<false>>(); }
std::unique_ptr<Device> makeSht31(std::uint64_t) { return std::make_unique<Sht31>(); }
std::unique_ptr<Device> makeAht20(std::uint64_t) { return std::make_unique<Aht20>(); }

} // namespace devices
