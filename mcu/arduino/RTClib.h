// SPDX-License-Identifier: GPL-3.0-or-later
// Dates, and the clocks DS1307 and DS3231.
#include <__chip.h>
#include <__text.h>

#define SECONDS_PER_DAY 86400L
#define SECONDS_FROM_1970_TO_2000 946684800

class TimeSpan {
public:
  TimeSpan(int32_t seconds = 0) : seconds_(seconds) { }
  TimeSpan(int16_t days, int8_t hours, int8_t minutes, int8_t seconds) : seconds_((int32_t)days * 86400L + (int32_t)hours * 3600 + (int32_t)minutes * 60 + seconds) { }
  int16_t days() const { return seconds_ / 86400L; }
  int8_t hours() const { return seconds_ / 3600 % 24; }
  int8_t minutes() const { return seconds_ / 60 % 60; }
  int8_t seconds() const { return seconds_ % 60; }
  int32_t totalseconds() const { return seconds_; }
  TimeSpan operator+(const TimeSpan &other) const { return TimeSpan(seconds_ + other.seconds_); }
  TimeSpan operator-(const TimeSpan &other) const { return TimeSpan(seconds_ - other.seconds_); }

private:
  int32_t seconds_;
};

class DateTime {
public:
  enum timestampOpt { TIMESTAMP_FULL, TIMESTAMP_TIME, TIMESTAMP_DATE };

  DateTime(uint32_t unixSeconds = SECONDS_FROM_1970_TO_2000) {
    uint32_t t = unixSeconds - SECONDS_FROM_1970_TO_2000;
    second_ = t % 60;
    minute_ = t / 60 % 60;
    hour_ = t / 3600 % 24;
    uint32_t days = t / 86400;
    for (year_ = 0; days >= (year_ % 4 == 0 ? 366 : 365); year_++) days -= year_ % 4 == 0 ? 366 : 365;
    for (month_ = 1; days >= length(year_, month_); month_++) days -= length(year_, month_);
    day_ = days + 1;
  }
  DateTime(uint16_t year, uint8_t month, uint8_t day, uint8_t hour = 0, uint8_t minute = 0, uint8_t second = 0)
      : year_(year >= 2000 ? year - 2000 : year), month_(month), day_(day), hour_(hour), minute_(minute), second_(second) { }
  // As the compiler writes __DATE__ and __TIME__: "Jan  1 2027", "12:00:00".
  DateTime(const char *date, const char *time) {
    year_ = two(date + 9);
    day_ = two(date + 4);
    const char *names = "JanFebMarAprMayJunJulAugSepOctNovDec";
    month_ = 1;
    for (int i = 0; i < 12; i++)
      if (strncmp(date, names + 3 * i, 3) == 0) month_ = i + 1;
    clock(time);
  }
  // "2027-01-01T12:00:00". What is missing at the end is as in the year 2000.
  DateTime(const char *text) {
    char full[] = "2000-01-01T00:00:00";
    for (int i = 0; i < 19 && text[i]; i++) full[i] = text[i];
    year_ = two(full + 2);
    month_ = two(full + 5);
    day_ = two(full + 8);
    clock(full + 11);
  }

  bool isValid() const {
    if (year_ >= 100 || month_ < 1 || month_ > 12 || day_ < 1 || day_ > length(year_, month_)) return false;
    return hour_ < 24 && minute_ < 60 && second_ < 60;
  }
  uint16_t year() const { return 2000 + year_; }
  uint8_t month() const { return month_; }
  uint8_t day() const { return day_; }
  uint8_t hour() const { return hour_; }
  uint8_t twelveHour() const { return hour_ % 12 == 0 ? 12 : hour_ % 12; }
  uint8_t isPM() const { return hour_ >= 12; }
  uint8_t minute() const { return minute_; }
  uint8_t second() const { return second_; }
  uint8_t dayOfTheWeek() const { return (days() + 6) % 7; } // 0: Sunday
  uint32_t secondstime() const { return days() * 86400UL + hour_ * 3600UL + minute_ * 60 + second_; }
  uint32_t unixtime() const { return secondstime() + SECONDS_FROM_1970_TO_2000; }

  String timestamp(timestampOpt what = TIMESTAMP_FULL) const {
    char text[24];
    if (what == TIMESTAMP_TIME) snprintf(text, sizeof(text), "%02d:%02d:%02d", hour_, minute_, second_);
    else if (what == TIMESTAMP_DATE) snprintf(text, sizeof(text), "%d-%02d-%02d", year(), month_, day_);
    else snprintf(text, sizeof(text), "%d-%02d-%02dT%02d:%02d:%02d", year(), month_, day_, hour_, minute_, second_);
    return String(text);
  }
  // Puts numbers where `text` has YYYY, YY, MMM, MM, DDD, DD, hh, mm, ss and AP or ap.
  char *toString(char *text) const {
    const char *months = "JanFebMarAprMayJunJulAugSepOctNovDec", *days = "SunMonTueWedThuFriSat";
    bool twelve = strstr(text, "ap") != nullptr || strstr(text, "AP") != nullptr;
    for (int i = 0; text[i] && text[i + 1]; i++) {
      char *at = text + i;
      if (strncmp(at, "YYYY", 4) == 0) { put(at, 20); put(at + 2, year_); i += 3; }
      else if (strncmp(at, "YY", 2) == 0) { put(at, year_); i++; }
      else if (strncmp(at, "MMM", 3) == 0) { memcpy(at, months + 3 * (month_ - 1), 3); i += 2; }
      else if (strncmp(at, "MM", 2) == 0) { put(at, month_); i++; }
      else if (strncmp(at, "DDD", 3) == 0) { memcpy(at, days + 3 * dayOfTheWeek(), 3); i += 2; }
      else if (strncmp(at, "DD", 2) == 0) { put(at, day_); i++; }
      else if (strncmp(at, "hh", 2) == 0) { put(at, twelve ? twelveHour() : hour_); i++; }
      else if (strncmp(at, "mm", 2) == 0) { put(at, minute_); i++; }
      else if (strncmp(at, "ss", 2) == 0) { put(at, second_); i++; }
      else if (strncmp(at, "AP", 2) == 0) { at[0] = isPM() ? 'P' : 'A'; at[1] = 'M'; i++; }
      else if (strncmp(at, "ap", 2) == 0) { at[0] = isPM() ? 'p' : 'a'; at[1] = 'm'; i++; }
    }
    return text;
  }

  DateTime operator+(const TimeSpan &span) const { return DateTime((uint32_t)(unixtime() + span.totalseconds())); }
  DateTime operator-(const TimeSpan &span) const { return DateTime((uint32_t)(unixtime() - span.totalseconds())); }
  TimeSpan operator-(const DateTime &other) const { return TimeSpan((int32_t)(unixtime() - other.unixtime())); }
  bool operator<(const DateTime &other) const { return unixtime() < other.unixtime(); }
  bool operator>(const DateTime &other) const { return unixtime() > other.unixtime(); }
  bool operator<=(const DateTime &other) const { return unixtime() <= other.unixtime(); }
  bool operator>=(const DateTime &other) const { return unixtime() >= other.unixtime(); }
  bool operator==(const DateTime &other) const { return unixtime() == other.unixtime(); }
  bool operator!=(const DateTime &other) const { return unixtime() != other.unixtime(); }

private:
  static uint8_t length(int year, int month) {
    if (month == 2) return year % 4 == 0 ? 29 : 28;
    return month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31;
  }
  uint16_t days() const {
    uint16_t n = year_ * 365 + (year_ + 3) / 4 + day_ - 1;
    for (int m = 1; m < month_; m++) n += length(year_, m);
    return n;
  }
  static uint8_t two(const char *at) { return (at[0] >= '0' && at[0] <= '9' ? at[0] - '0' : 0) * 10 + at[1] - '0'; }
  static void put(char *at, int value) {
    at[0] = '0' + value / 10;
    at[1] = '0' + value % 10;
  }
  void clock(const char *time) {
    hour_ = two(time);
    minute_ = two(time + 3);
    second_ = two(time + 6);
  }
  uint8_t year_, month_, day_, hour_, minute_, second_;
};

enum Ds1307SqwPinMode { DS1307_OFF = 0x00, DS1307_ON = 0x80, DS1307_SquareWave1HZ = 0x10, DS1307_SquareWave4kHz = 0x11, DS1307_SquareWave8kHz = 0x12, DS1307_SquareWave32kHz = 0x13 };
enum Ds3231SqwPinMode { DS3231_OFF = 0x1C, DS3231_SquareWave1Hz = 0x00, DS3231_SquareWave1kHz = 0x08, DS3231_SquareWave4kHz = 0x10, DS3231_SquareWave8kHz = 0x18 };
enum Ds3231Alarm1Mode { DS3231_A1_PerSecond = 0x0F, DS3231_A1_Second = 0x0E, DS3231_A1_Minute = 0x0C, DS3231_A1_Hour = 0x08, DS3231_A1_Date = 0x00, DS3231_A1_Day = 0x10 };
enum Ds3231Alarm2Mode { DS3231_A2_PerMinute = 0x7, DS3231_A2_Minute = 0x6, DS3231_A2_Hour = 0x4, DS3231_A2_Date = 0x0, DS3231_A2_Day = 0x8 };

class __Clock {
public:
  bool begin(TwoWire *wire = &Wire) { return chip_.begin(0x68, wire); }
  void adjust(const DateTime &t) {
    uint8_t week = t.dayOfTheWeek();
    wire()->beginTransmission(0x68);
    wire()->write(0);
    wire()->write(bcd(t.second()));
    wire()->write(bcd(t.minute()));
    wire()->write(bcd(t.hour()));
    wire()->write(week == 0 ? 7 : week);
    wire()->write(bcd(t.day()));
    wire()->write(bcd(t.month()));
    wire()->write(bcd(t.year() - 2000));
    wire()->endTransmission();
    adjusted();
  }
  DateTime now() {
    uint8_t v[7];
    chip_.read(0, v, 7);
    return DateTime(2000 + number(v[6]), number(v[5] & 0x7F), number(v[4]), number(v[2]), number(v[1]), number(v[0] & 0x7F));
  }

protected:
  virtual void adjusted() { }
  TwoWire *wire() { return &Wire; }
  static uint8_t bcd(uint8_t v) { return v + 6 * (v / 10); }
  static uint8_t number(uint8_t v) { return v - 6 * (v >> 4); }
  __Chip chip_;
};

class RTC_DS1307 : public __Clock {
public:
  uint8_t isrunning() { return !(chip_.read(0) >> 7); }
  Ds1307SqwPinMode readSqwPinMode() { return (Ds1307SqwPinMode)(chip_.read(7) & 0x93); }
  void writeSqwPinMode(Ds1307SqwPinMode mode) { chip_.write(7, mode); }
  uint8_t readnvram(uint8_t at) { return chip_.read(at + 8); }
  void readnvram(uint8_t *to, uint8_t count, uint8_t at) {
    for (int i = 0; i < count; i++) to[i] = readnvram(at + i);
  }
  void writenvram(uint8_t at, uint8_t value) { chip_.write(at + 8, value); }
  void writenvram(uint8_t at, const uint8_t *from, uint8_t count) {
    for (int i = 0; i < count; i++) writenvram(at + i, from[i]);
  }
};

class RTC_DS3231 : public __Clock {
public:
  bool lostPower() { return chip_.read(0x0F) >> 7; }
  float getTemperature() {
    uint8_t v[2];
    chip_.read(0x11, v, 2);
    return (int8_t)v[0] + (v[1] >> 6) * 0.25f;
  }
  Ds3231SqwPinMode readSqwPinMode() {
    int mode = chip_.read(0x0E) & 0x1C;
    return (mode & 4) ? DS3231_OFF : (Ds3231SqwPinMode)mode;
  }
  void writeSqwPinMode(Ds3231SqwPinMode mode) { chip_.write(0x0E, (chip_.read(0x0E) & ~0x1C) | mode); }

  // They pull SQW to LOW when it does not give a wave.
  bool setAlarm1(const DateTime &t, Ds3231Alarm1Mode mode) {
    if (!(chip_.read(0x0E) & 4)) return false;
    write3(0x08, t, mode >> 1, mode & 0x10);
    chip_.write(0x07, bcd(t.second()) | (mode & 1) << 7);
    chip_.write(0x0E, chip_.read(0x0E) | 1);
    return true;
  }
  bool setAlarm2(const DateTime &t, Ds3231Alarm2Mode mode) {
    if (!(chip_.read(0x0E) & 4)) return false;
    write3(0x0B, t, mode, mode & 8);
    chip_.write(0x0E, chip_.read(0x0E) | 2);
    return true;
  }
  DateTime getAlarm1() { return DateTime(2000, 5, dayAt(0x0A), number(chip_.read(0x09) & 0x3F), number(chip_.read(0x08) & 0x7F), number(chip_.read(0x07) & 0x7F)); }
  DateTime getAlarm2() { return DateTime(2000, 5, dayAt(0x0D), number(chip_.read(0x0C) & 0x3F), number(chip_.read(0x0B) & 0x7F), 0); }
  Ds3231Alarm1Mode getAlarm1Mode() {
    int day = chip_.read(0x0A);
    return (Ds3231Alarm1Mode)(chip_.read(0x07) >> 7 | chip_.read(0x08) >> 7 << 1 | chip_.read(0x09) >> 7 << 2 | day >> 7 << 3 | (day & 0x40) >> 2);
  }
  Ds3231Alarm2Mode getAlarm2Mode() {
    int day = chip_.read(0x0D);
    return (Ds3231Alarm2Mode)(chip_.read(0x0B) >> 7 | chip_.read(0x0C) >> 7 << 1 | day >> 7 << 2 | (day & 0x40) >> 3);
  }
  void disableAlarm(uint8_t which) { chip_.write(0x0E, chip_.read(0x0E) & ~(1 << (which - 1))); }
  void clearAlarm(uint8_t which) { chip_.write(0x0F, chip_.read(0x0F) & ~(1 << (which - 1))); }
  bool alarmFired(uint8_t which) { return chip_.read(0x0F) >> (which - 1) & 1; }
  void enable32K() { chip_.write(0x0F, chip_.read(0x0F) | 8); }
  void disable32K() { chip_.write(0x0F, chip_.read(0x0F) & ~8); }
  bool isEnabled32K() { return chip_.read(0x0F) >> 3 & 1; }

protected:
  void adjusted() override { chip_.write(0x0F, chip_.read(0x0F) & 0x7F); }

private:
  // Minute, hour and day. Each has a bit in `ignored` if it does not matter.
  void write3(uint8_t place, const DateTime &t, int ignored, bool isWeekday) {
    uint8_t week = t.dayOfTheWeek() == 0 ? 7 : t.dayOfTheWeek();
    chip_.write(place, bcd(t.minute()) | (ignored & 1) << 7);
    chip_.write(place + 1, bcd(t.hour()) | (ignored >> 1 & 1) << 7);
    chip_.write(place + 2, (isWeekday ? week | 0x40 : bcd(t.day())) | (ignored >> 2 & 1) << 7);
  }
  // May 2000 begins with a Monday, so the day of the week is a date, too.
  int dayAt(uint8_t place) {
    uint8_t v = chip_.read(place);
    return (v & 0x40) ? v & 15 : number(v & 0x3F);
  }
};

// Without a chip: counts from the date in adjust().
class RTC_Millis {
public:
  void begin(const DateTime &t) { adjust(t); }
  void adjust(const DateTime &t) {
    start_ = t.unixtime();
    at_ = millis();
  }
  DateTime now() { return DateTime((uint32_t)(start_ + (millis() - at_) / 1000)); }

private:
  uint32_t start_ = SECONDS_FROM_1970_TO_2000, at_ = 0;
};
