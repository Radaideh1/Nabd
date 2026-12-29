// SPDX-License-Identifier: GPL-3.0-or-later
// Gases over I2C: SGP30 and CCS811 (what evaporates) and SCD41 (carbon dioxide).
#include "kinds.h"

#include <array>
#include <iterator>
#include <utility>
#include <vector>

namespace devices {
namespace {

// The sensors of Sensirion: a command of 16 bits, then words with a checksum behind
// each of them.
class Commands : public Device {
public:
  bool start(const World &w, bool read) override {
    if (w.now < ready_) return false; // it does not answer before it is done
    if (!read) return bytes_.clear(), true;
    at_ = 0;
    return !answer_.empty();
  }
  bool write(const World &w, std::uint8_t value) override {
    bytes_.push_back(value);
    if (bytes_.size() == 2) return answer_.clear(), command(w, bytes_[0] << 8 | bytes_[1]);
    if (bytes_.size() % 3 != 2 || bytes_.size() < 5) return true;
    const std::span<const std::uint8_t> word = std::span(bytes_).last(3);
    if (checksum(word.first(2)) != word[2]) return false;
    set(bytes_[0] << 8 | bytes_[1], bytes_.size() / 3 - 1, word[0] << 8 | word[1]);
    return true;
  }
  std::uint8_t read(const World &) override { return at_ < answer_.size() ? answer_[at_++] : 0xFF; }

protected:
  virtual bool command(const World &, int number) = 0; // false: it does not know it, or not now
  virtual void set(int /*command*/, std::size_t /*which*/, int /*word*/) {}
  void answer(const World &w, Nanoseconds after, std::initializer_list<int> words) {
    answer_.clear();
    for (const int word : words) {
      const std::array<std::uint8_t, 2> two{byteOf(word, 8), byteOf(word, 0)};
      answer_.insert(answer_.end(), {two[0], two[1], checksum(two)});
    }
    ready_ = w.now + after;
  }
  void busy(const World &w, Nanoseconds duration) { answer(w, duration, {}); }

private:
  std::vector<std::uint8_t> bytes_, answer_;
  std::size_t at_ = 0;
  Nanoseconds ready_ = 0;
};

// It heats up first: for 15 seconds after the start it always says 400 and 0.
class Sgp30 final : public Commands {
public:
  explicit Sgp30(std::uint64_t serial) : serial_(serial) {}
  int address(const World &) const override { return 0x58; }

private:
  bool command(const World &w, int number) override {
    const bool warm = runs_ && w.now >= since_ + 15 * kSecond;
    switch (number) {
    case 0x3682: answer(w, kMillisecond / 2, {0, static_cast<int>(serial_ >> 16 & 0xFFFF), static_cast<int>(serial_ & 0xFFFF)}); return true;
    case 0x202F: answer(w, 10 * kMillisecond, {0x0022}); return true;
    case 0x2032: answer(w, 220 * kMillisecond, {0xD400}); return true; // it tests itself
    case 0x2003: runs_ = true, since_ = w.now, busy(w, 10 * kMillisecond); return true;
    case 0x2008:
      if (!runs_) return false;
      answer(w, 12 * kMillisecond, {warm ? rounded(w.felt[0], 400, 60000) : 400, warm ? rounded(w.felt[1], 0, 60000) : 0});
      return true;
    case 0x2050: // both raw numbers fall with more gas, as a logarithm
      answer(w, 25 * kMillisecond, {rounded(13500 - 512 * std::log(std::max(w.felt[0], 400.0) / 400), 0, 65535), rounded(18500 - 512 * std::log1p(w.felt[1] / 100), 0, 65535)});
      return true;
    case 0x2015: answer(w, 10 * kMillisecond, {base_[0], base_[1]}); return true;
    case 0x201E:
    case 0x2061: busy(w, 10 * kMillisecond); return true;
    default: return false;
    }
  }
  void set(int number, std::size_t which, int word) override {
    if (number == 0x201E && which < 3) base_[which == 1 ? 1 : 0] = word; // the other way round than it tells them
  }
  std::uint64_t serial_;
  bool runs_ = false;
  Nanoseconds since_ = 0;
  std::array<int, 2> base_{0x8E68, 0x8F41};
};

class Scd41 final : public Commands {
public:
  explicit Scd41(std::uint64_t serial) : serial_(serial) {}
  int address(const World &) const override { return 0x62; }

private:
  // Every five seconds, or every thirty to save power.
  bool command(const World &w, int number) override {
    if (sleeps_ && number != 0x36F6) return false;
    update(w);
    constexpr int kWhileItRuns[] = {0xEC05, 0x3F86, 0xE4B8, 0xE000};
    if (period_ > 0 && std::find(std::begin(kWhileItRuns), std::end(kWhileItRuns), number) == std::end(kWhileItRuns)) return false;
    switch (number) {
    case 0x21B1: period_ = 5 * kSecond, due_ = w.now + period_, busy(w, 0); return true;
    case 0x21AC: period_ = 30 * kSecond, due_ = w.now + period_, busy(w, 0); return true;
    case 0x219D: due_ = w.now + 5 * kSecond, busy(w, 5 * kSecond); return true;
    case 0x2196: due_ = w.now + 50 * kMillisecond, onlyClimate_ = true, busy(w, 50 * kMillisecond); return true;
    case 0x3F86: period_ = 0, due_ = kNever, busy(w, 500 * kMillisecond); return true;
    case 0xE4B8: answer(w, kMillisecond, {fresh_ ? 0x8006 : 0x8000}); return true;
    case 0xEC05:
      if (!std::exchange(fresh_, false)) return false; // it refuses to tell the same twice
      answer(w, kMillisecond, {values_[0], values_[1], values_[2]});
      return true;
    case 0x3682: answer(w, kMillisecond, {0xA5F0, static_cast<int>(serial_ >> 16 & 0xFFFF), static_cast<int>(serial_ & 0xFFFF)}); return true;
    case 0x202F: answer(w, kMillisecond, {0x1440}); return true;
    case 0x36E0: sleeps_ = true, busy(w, kMillisecond); return true;
    case 0x36F6: sleeps_ = false; return false; // it wakes up without an answer
    case 0x3646: busy(w, 30 * kMillisecond); return true;
    case 0x3632: offset_ = 4, height_ = 0, corrects_ = true, busy(w, 1200 * kMillisecond); return true;
    case 0x3639: answer(w, 10 * kSecond, {0}); return true;
    case 0x362F: answer(w, 400 * kMillisecond, {0x8000}); return true;
    case 0x2318: answer(w, kMillisecond, {rounded(offset_ * 65535 / 175, 0, 65535)}); return true;
    case 0x2322: answer(w, kMillisecond, {height_}); return true;
    case 0x2313: answer(w, kMillisecond, {corrects_ ? 1 : 0}); return true;
    case 0x3615: busy(w, 800 * kMillisecond); return true;
    case 0x241D:
    case 0x2427:
    case 0x2416:
    case 0xE000: busy(w, kMillisecond); return true;
    default: return false;
    }
  }
  void set(int number, std::size_t, int word) override {
    if (number == 0x241D) offset_ = word * 175.0 / 65535;
    if (number == 0x2427) height_ = word;
    if (number == 0x2416) corrects_ = word != 0;
  }
  void update(const World &w) {
    if (w.now < due_) return;
    fresh_ = true;
    // The offset is the warmth of its own circuit. It leaves the factory with the right one.
    const double celsius = w.felt[1] + 4 - offset_;
    values_ = {std::exchange(onlyClimate_, false) ? 0 : rounded(w.felt[0], 0, 40000), rounded((celsius + 45) / 175 * 65535, 0, 65535), rounded(w.felt[2] / 100 * 65535, 0, 65535)};
    due_ = period_ > 0 ? due_ + (w.now - due_) / period_ * period_ + period_ : kNever;
  }

  std::uint64_t serial_;
  std::array<int, 3> values_{};
  Nanoseconds period_ = 0, due_ = kNever;
  bool fresh_ = false, sleeps_ = false, onlyClimate_ = false, corrects_ = true;
  double offset_ = 4;
  int height_ = 0;
};

// Its program begins only after a command. The pin WAK has to be LOW while somebody
// talks to it.
class Ccs811 final : public Device {
public:
  static constexpr std::uint32_t kWake = 4;
  int address(const World &w) const override { return 0x5A + choice(w, 2); }
  void setLevel(const World &, std::uint32_t, bool high) override { awake_ = !high; }
  std::string_view trouble(const World &) const override { return awake_ ? "" : "WAK of the CCS811 must be connected to GND. Otherwise it sleeps and does not answer."; }

  bool start(const World &w, bool read) override {
    if (!awake_ || w.now < ready_) return false;
    update(w);
    if (!read) return bytes_.clear(), true;
    at_ = 0;
    answer_ = mailbox();
    return true;
  }
  bool write(const World &w, std::uint8_t value) override {
    bytes_.push_back(value);
    if (bytes_[0] == 0xF4) runs_ = true, ready_ = w.now + kMillisecond;
    if (bytes_[0] == 0xFF && bytes_ == std::vector<std::uint8_t>{0xFF, 0x11, 0xE5, 0x72, 0x8A}) *this = Ccs811(), awake_ = true, ready_ = w.now + 2 * kMillisecond;
    if (bytes_.size() == 2 && bytes_[0] == 0x01 && runs_) {
      constexpr Nanoseconds kPeriods[] = {0, kSecond, 10 * kSecond, 60 * kSecond, kSecond / 4, 0, 0, 0};
      mode_ = value;
      period_ = kPeriods[value >> 4 & 7];
      due_ = period_ > 0 ? w.now + period_ : kNever;
    }
    if (bytes_.size() == 3 && bytes_[0] == 0x11) base_ = {bytes_[1], bytes_[2]};
    return true;
  }
  std::uint8_t read(const World &) override { return at_ < answer_.size() ? answer_[at_++] : 0; }

private:
  std::uint8_t status() const { return static_cast<std::uint8_t>((runs_ ? 0x80 : 0) | 0x10 | (fresh_ ? 8 : 0)); }
  std::vector<std::uint8_t> mailbox() {
    switch (bytes_.empty() ? 0 : bytes_[0]) {
    case 0x00: return {status()};
    case 0x01: return {mode_};
    case 0x02: {
      fresh_ = false;
      const std::uint8_t now = status();
      return {byteOf(values_[0], 8), byteOf(values_[0], 0), byteOf(values_[1], 8), byteOf(values_[1], 0), now, 0, 0x1C, 0x80};
    }
    case 0x03: return {0x1C, 0x80};
    case 0x11: return {base_[0], base_[1]};
    case 0x20: return {0x81};
    case 0x21: return {0x12};
    case 0x23: return {0x10, 0};
    case 0x24: return {0x11, 0};
    default: return {0};
    }
  }
  void update(const World &w) {
    if (period_ == 0 || w.now < due_) return;
    due_ += ((w.now - due_) / period_ + 1) * period_;
    values_ = {rounded(w.felt[0], 400, 8192), rounded(w.felt[1], 0, 1187)};
    fresh_ = true;
  }

  std::vector<std::uint8_t> bytes_, answer_;
  std::size_t at_ = 0;
  std::array<std::int32_t, 2> values_{400, 0};
  std::array<std::uint8_t, 2> base_{0x84, 0x7A};
  std::uint8_t mode_ = 0;
  bool awake_ = false, runs_ = false, fresh_ = false;
  Nanoseconds ready_ = 0, period_ = 0, due_ = kNever;
};

} // namespace

std::unique_ptr<Device> makeSgp30(std::uint64_t serial) { return std::make_unique<Sgp30>(serial); }
std::unique_ptr<Device> makeScd41(std::uint64_t serial) { return std::make_unique<Scd41>(serial); }
std::unique_ptr<Device> makeCcs811(std::uint64_t) { return std::make_unique<Ccs811>(); }

} // namespace devices
