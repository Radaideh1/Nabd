// SPDX-License-Identifier: GPL-3.0-or-later
// Clocks with a small battery, and the memory chip that often sits beside them.
#include "registers.h"

#include <cstring>

namespace devices {
namespace {

std::uint8_t toBcd(std::int64_t v) { return static_cast<std::uint8_t>(v / 10 % 10 << 4 | v % 10); }
int fromBcd(int v) { return (v >> 4) * 10 + (v & 15); }

// Of a register: 12 or 24 hours a day.
int hourOf(std::uint8_t v) { return (v & 0x40) != 0 ? fromBcd(v & 0x1F) % 12 + ((v & 0x20) != 0 ? 12 : 0) : fromBcd(v & 0x3F); }

// Days since the first of January 2000. These chips believe that every fourth year is
// a leap year, and count two centuries.
constexpr int kMonths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
constexpr int daysIn(int year, int month) { return kMonths[month - 1] + (month == 2 && year % 4 == 0 ? 1 : 0); }
constexpr std::int64_t kDay = 86400;

struct Moment {
  int year = 0, month = 1, day = 1, hour = 0, minute = 0, second = 0; // the year after 2000
  std::int64_t days() const {
    std::int64_t n = year * INT64_C(365) + (year + 3) / 4 + day - 1;
    for (int m = 1; m < std::clamp(month, 1, 12); ++m) n += daysIn(year, m);
    return n;
  }
  std::int64_t seconds() const { return days() * kDay + hour * 3600 + minute * 60 + second; }
  static Moment at(std::int64_t seconds) {
    Moment m;
    std::int64_t day = seconds / kDay;
    const int rest = static_cast<int>(seconds % kDay);
    m.hour = rest / 3600, m.minute = rest / 60 % 60, m.second = rest % 60;
    for (m.year = static_cast<int>(day / 1461 % 50 * 4), day %= 1461; day >= (m.year % 4 == 0 ? 366 : 365); ++m.year) day -= m.year % 4 == 0 ? 366 : 365;
    for (; day >= daysIn(m.year, m.month); ++m.month) day -= daysIn(m.year, m.month);
    m.day = static_cast<int>(day) + 1;
    return m;
  }
};

// What both have: second, minute, hour, day of the week, day, month and year in the
// first seven registers, and a wire that gives a square wave. The battery keeps all.
class Clock : public Registers {
public:
  int address(const World &) const override { return 0x68; }
  bool start(const World &w, bool read) override {
    begin(w);
    show(w.now);
    return Registers::start(w, read);
  }
  void sense(const World &w) override {
    begin(w);
    if (const bool is = w.volts.size() > 4 && w.volts[4]; is != isConnected_) isConnected_ = is, due_ = w.now;
  }
  Line line(std::uint32_t pin) const override { return pin == 4 && low_ ? Line::Low : Line::Released; }
  Nanoseconds next() const override { return due_; }
  void proceed(const World &w) override {
    begin(w);
    if (runs_ && w.now >= nextSecond_) {
      tick(secondsAt(w.now));
      nextSecond_ = started_ + (secondsAt(w.now) - seconds_ + 1) * kSecond;
    }
    due_ = runs_ ? nextSecond_ : kNever;
    low_ = !level();
    // A fast wave that goes nowhere would only cost time.
    const int hertz = runs_ ? wave() : 0;
    if (hertz == 0 || !isConnected_) return;
    const std::int64_t halves = (w.now - started_) * 2 * hertz / kSecond;
    low_ = halves % 2 == 0;
    due_ = std::min(due_, started_ + ((halves + 1) * kSecond + 2 * hertz - 1) / (2 * hertz));
  }

  std::vector<std::uint8_t> memory() const override {
    if (!begun_) return {};
    std::vector<std::uint8_t> all(kKept);
    std::memcpy(all.data(), &seconds_, 8);
    std::memcpy(all.data() + 8, &started_, 8);
    all[16] = runs_ ? 1 : 0, all[17] = static_cast<std::uint8_t>(weekShift_);
    std::copy_n(bytes_.begin(), 64, all.begin() + 18);
    return all;
  }
  void remember(std::span<const std::uint8_t> all) override {
    if (all.size() != kKept) return void(begun_ = false);
    std::memcpy(&seconds_, all.data(), 8);
    std::memcpy(&started_, all.data() + 8, 8);
    runs_ = all[16] != 0, weekShift_ = all[17];
    std::copy_n(all.begin() + 18, 64, bytes_.begin());
    begun_ = true;
    nextSecond_ = kNever; // see begin()
  }

protected:
  virtual void tick(std::int64_t /*second*/) {}
  virtual int wave() const = 0;   // how often the wire goes up and down in a second; 0: not at all
  virtual bool level() const = 0; // that it has then
  virtual bool wantsToRun() const { return true; }
  std::uint8_t weekday(std::int64_t second) const { return static_cast<std::uint8_t>((second / kDay + weekShift_) % 7 + 1); }

  void set(const World &w, std::uint8_t at, std::uint8_t value) override {
    bytes_[at] = value;
    due_ = w.now + 100;
    if (at > 6) return;
    if (runs_) started_ += (w.now - started_) / kSecond * kSecond;
    if (at == 0 || !runs_) started_ = w.now; // a new second begins
    runs_ = wantsToRun();
    seconds_ = written();
    weekShift_ = static_cast<int>(((bytes_[3] & 7) + 6 - seconds_ / kDay % 7 + 7) % 7);
    nextSecond_ = started_ + kSecond;
  }

private:
  static constexpr std::size_t kKept = 18 + 64;
  std::int64_t secondsAt(Nanoseconds now) const { return seconds_ + (runs_ ? std::max<Nanoseconds>(0, now - started_) / kSecond : 0); }

  // The date in its values is that of the beginning of the simulation.
  void begin(const World &w) {
    if (!begun_) {
      const auto value = [&w](std::size_t i, int least, int most, int other) { return i < w.values.size() ? rounded(w.values[i], least, most) : other; };
      Moment m{value(0, 2000, 2099, 2027) - 2000, value(1, 1, 12, 1), value(2, 1, 31, 1), value(3, 0, 23, 12), value(4, 0, 59, 0)};
      m.day = std::min(m.day, daysIn(m.year, m.month));
      seconds_ = m.seconds();
      nextSecond_ = kNever;
      begun_ = true;
    }
    if (nextSecond_ == kNever && runs_) nextSecond_ = started_ + (secondsAt(w.now) - seconds_ + 1) * kSecond, due_ = w.now;
  }

  void show(Nanoseconds now) {
    const std::int64_t all = secondsAt(now);
    const Moment m = Moment::at(all);
    bytes_[0] = static_cast<std::uint8_t>(toBcd(m.second) | (bytes_[0] & 0x80));
    bytes_[1] = toBcd(m.minute);
    bytes_[2] = (bytes_[2] & 0x40) != 0 ? static_cast<std::uint8_t>(0x40 | (m.hour >= 12 ? 0x20 : 0) | toBcd((m.hour + 11) % 12 + 1)) : toBcd(m.hour);
    bytes_[3] = weekday(all);
    bytes_[4] = toBcd(m.day);
    bytes_[5] = static_cast<std::uint8_t>(toBcd(m.month) | (m.year >= 100 ? 0x80 : 0));
    bytes_[6] = toBcd(m.year % 100);
  }
  std::int64_t written() const {
    Moment m;
    m.second = fromBcd(bytes_[0] & 0x7F);
    m.minute = fromBcd(bytes_[1] & 0x7F);
    m.hour = hourOf(bytes_[2]);
    m.day = std::max(1, fromBcd(bytes_[4] & 0x3F));
    m.month = std::max(1, fromBcd(bytes_[5] & 0x1F));
    m.year = fromBcd(bytes_[6]) + ((bytes_[5] & 0x80) != 0 ? 100 : 0);
    return m.seconds();
  }

  bool begun_ = false, runs_ = true, low_ = false, isConnected_ = false;
  std::int64_t seconds_ = 0; // since 2000, at started_
  Nanoseconds started_ = 0, nextSecond_ = kNever, due_ = kNever;
  int weekShift_ = 5; // the first of January 2000 was a Saturday; Monday is 1 until a program writes another day
};

// The bit CH in the seconds stops it. The 56 bytes behind the control register are free.
class Ds1307 final : public Clock {
  bool wantsToRun() const override { return (bytes_[0] & 0x80) == 0; }
  int wave() const override {
    constexpr int kHertz[] = {1, 4096, 8192, 32768};
    return (bytes_[7] & 0x10) != 0 ? kHertz[bytes_[7] & 3] : 0;
  }
  bool level() const override { return (bytes_[7] & 0x80) != 0; }
  std::uint8_t after(std::uint8_t at) const override { return at >= 0x3F ? 0 : static_cast<std::uint8_t>(at + 1); }
};

class Ds3231 final : public Clock {
public:
  Ds3231() { bytes_[kControl] = 0x1C; }

private:
  static constexpr std::uint8_t kControl = 0x0E, kStatus = 0x0F;
  void set(const World &w, std::uint8_t at, std::uint8_t value) override {
    if (at == 0) value &= 0x7F;
    if (at == kStatus) value = static_cast<std::uint8_t>((value & 0x08) | (bytes_[at] & value & 0x83)); // its flags can only be cleared
    if (at == 0x11 || at == 0x12) return;
    Clock::set(w, at, value);
  }
  bool start(const World &w, bool read) override {
    const std::int32_t quarters = w.felt.empty() ? 100 : rounded(w.felt[0] * 4, -512, 511);
    bytes_[0x11] = byteOf(quarters, 2), bytes_[0x12] = static_cast<std::uint8_t>((quarters & 3) << 6);
    return Clock::start(w, read);
  }
  int wave() const override {
    constexpr int kHertz[] = {1, 1024, 4096, 8192};
    return (bytes_[kControl] & 4) == 0 ? kHertz[bytes_[kControl] >> 3 & 3] : 0;
  }
  bool level() const override { return (bytes_[kControl] & bytes_[kStatus] & 3) == 0; } // LOW: an alarm
  void tick(std::int64_t second) override {
    const Moment m = Moment::at(second);
    // The highest bit of a register: this one does not matter.
    const auto fits = [this](std::uint8_t at, int is) { return (bytes_[at] & 0x80) != 0 || fromBcd(bytes_[at] & 0x7F) == is; };
    const auto rest = [&](std::uint8_t minutes) {
      const std::uint8_t hour = bytes_[minutes + 1], day = bytes_[minutes + 2];
      if (!fits(minutes, m.minute) || ((hour & 0x80) == 0 && hourOf(hour) != m.hour)) return false;
      return (day & 0x80) != 0 || ((day & 0x40) != 0 ? (day & 15) == weekday(second) : fromBcd(day & 0x3F) == m.day);
    };
    if (fits(0x07, m.second) && rest(0x08)) bytes_[kStatus] |= 1;
    if (m.second == 0 && rest(0x0B)) bytes_[kStatus] |= 2;
  }
  std::uint8_t after(std::uint8_t at) const override { return at >= 0x12 ? 0 : static_cast<std::uint8_t>(at + 1); }
};

// 4096 bytes. It writes at most 32 of them at once, the rest begins at the front of the
// same page again. Then it is busy for some milliseconds and does not answer.
class At24c32 final : public Device {
public:
  int address(const World &w) const override { return 0x50 + choice(w, 8); }
  bool start(const World &w, bool read) override {
    if (w.now < ready_) return false;
    if (!read) placeBytes_ = 2;
    return true;
  }
  bool write(const World &w, std::uint8_t value) override {
    if (placeBytes_ > 0) return place_ = static_cast<std::uint16_t>((place_ << 8 | value) & (kBytes - 1)), --placeBytes_, true;
    bytes_[place_] = value;
    place_ = static_cast<std::uint16_t>((place_ & ~31) | ((place_ + 1) & 31));
    ready_ = w.now + 5 * kMillisecond;
    return true;
  }
  std::uint8_t read(const World &) override {
    const std::uint8_t value = bytes_[place_];
    place_ = (place_ + 1) & (kBytes - 1);
    return value;
  }
  std::vector<std::uint8_t> memory() const override {
    if (std::all_of(bytes_.begin(), bytes_.end(), [](std::uint8_t b) { return b == 0xFF; })) return {};
    return bytes_;
  }
  void remember(std::span<const std::uint8_t> all) override {
    std::fill(bytes_.begin(), bytes_.end(), std::uint8_t{0xFF});
    std::copy_n(all.begin(), std::min<std::size_t>(all.size(), kBytes), bytes_.begin());
  }

private:
  static constexpr std::uint16_t kBytes = 4096;
  std::vector<std::uint8_t> bytes_ = std::vector<std::uint8_t>(kBytes, 0xFF);
  std::uint16_t place_ = 0;
  int placeBytes_ = 0;
  Nanoseconds ready_ = 0;
};

} // namespace

std::unique_ptr<Device> makeDs1307(std::uint64_t) { return std::make_unique<Ds1307>(); }
std::unique_ptr<Device> makeDs3231(std::uint64_t) { return std::make_unique<Ds3231>(); }
std::unique_ptr<Device> makeAt24c32(std::uint64_t) { return std::make_unique<At24c32>(); }

} // namespace devices
