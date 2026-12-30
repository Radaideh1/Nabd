// SPDX-License-Identifier: GPL-3.0-or-later
// Reads the sentences GGA and RMC of a GPS receiver.

class TinyGPSLocation {
public:
  bool isValid() { return valid_; }
  bool isUpdated() { return updated_; }
  double lat() { updated_ = false; return lat_; }
  double lng() { updated_ = false; return lng_; }
  unsigned long age() { return valid_ ? millis() - at_ : 0xFFFFFFFF; }
  bool valid_ = false, updated_ = false;
  double lat_ = 0, lng_ = 0;
  unsigned long at_ = 0;
};
class TinyGPSDate {
public:
  bool isValid() { return value_ != 0; }
  uint32_t value() { return value_; } // ddmmyy
  int day() { return value_ / 10000; }
  int month() { return value_ / 100 % 100; }
  int year() { return value_ % 100 + 2000; }
  uint32_t value_ = 0;
};
class TinyGPSTime {
public:
  bool isValid() { return valid_; }
  uint32_t value() { return value_; } // hhmmsscc
  int hour() { return value_ / 1000000; }
  int minute() { return value_ / 10000 % 100; }
  int second() { return value_ / 100 % 100; }
  int centisecond() { return value_ % 100; }
  bool valid_ = false;
  uint32_t value_ = 0;
};
class TinyGPSNumber {
public:
  bool isValid() { return valid_; }
  double value() { return value_; }
  bool valid_ = false;
  double value_ = 0;
};
class TinyGPSAltitude : public TinyGPSNumber {
public:
  double meters() { return value_; }
  double feet() { return value_ * 3.2808399; }
};
class TinyGPSSpeed : public TinyGPSNumber {
public:
  double knots() { return value_; }
  double kmph() { return value_ * 1.852; }
  double mps() { return value_ * 0.51444444; }
};
class TinyGPSCourse : public TinyGPSNumber {
public:
  double deg() { return value_; }
};
class TinyGPSHDOP : public TinyGPSNumber {
public:
  double hdop() { return value_; }
};

class TinyGPSPlus {
public:
  TinyGPSLocation location;
  TinyGPSDate date;
  TinyGPSTime time;
  TinyGPSAltitude altitude;
  TinyGPSSpeed speed;
  TinyGPSCourse course;
  TinyGPSNumber satellites;
  TinyGPSHDOP hdop;

  // True when a whole sentence was read without a mistake.
  bool encode(char letter) {
    chars_++;
    if (letter == '$') {
      line_ = "";
      return false;
    }
    if (letter == '\r') return false;
    if (letter != '\n') {
      if (line_.length() < 100) line_ += letter;
      return false;
    }
    int star = line_.indexOf('*');
    if (star < 0) return false;
    int check = 0;
    for (int i = 0; i < star; i++) check ^= line_[i];
    int told = 0;
    for (int i = star + 1; i < line_.length(); i++) told = told * 16 + (line_[i] <= '9' ? line_[i] - '0' : line_[i] - 'A' + 10);
    if (told != check) {
      failed_++;
      return false;
    }
    take(line_.substring(0, star));
    line_ = "";
    return true;
  }
  uint32_t charsProcessed() { return chars_; }
  uint32_t failedChecksum() { return failed_; }
  uint32_t sentencesWithFix() { return fixes_; }

  static double distanceBetween(double lat1, double lng1, double lat2, double lng2) { // metres
    double turn = 3.14159265358979 / 180;
    double north = sin((lat2 - lat1) * turn / 2), east = sin((lng2 - lng1) * turn / 2);
    double a = north * north + cos(lat1 * turn) * cos(lat2 * turn) * east * east;
    return 2 * 6372795 * atan2(sqrt(a), sqrt(1 - a));
  }

private:
  void take(const String &sentence) {
    String field[13];
    int count = 0, from = 0;
    while (count < 13) {
      int to = sentence.indexOf(',', from);
      field[count++] = to < 0 ? sentence.substring(from) : sentence.substring(from, to);
      if (to < 0) break;
      from = to + 1;
    }
    bool gga = field[0].endsWith("GGA"), rmc = field[0].endsWith("RMC");
    if (!gga && !rmc) return;
    if (field[1].length()) {
      time.value_ = field[1].toFloat() * 100 + 0.5;
      time.valid_ = true;
    }
    if (rmc && field[9].length()) date.value_ = field[9].toInt();
    if (gga) {
      satellites.value_ = field[7].toInt();
      satellites.valid_ = true;
      hdop.value_ = field[8].toDouble();
      hdop.valid_ = true;
    }
    bool fix = gga ? field[6].toInt() > 0 : field[2] == "A";
    if (!fix) return;
    fixes_++;
    int at = gga ? 2 : 3;
    location.lat_ = degreesOf(field[at]) * (field[at + 1] == "S" ? -1 : 1);
    location.lng_ = degreesOf(field[at + 2]) * (field[at + 3] == "W" ? -1 : 1);
    location.valid_ = location.updated_ = true;
    location.at_ = millis();
    if (gga) {
      altitude.value_ = field[9].toDouble();
      altitude.valid_ = true;
    } else {
      speed.value_ = field[7].toDouble();
      course.value_ = field[8].toDouble();
      speed.valid_ = course.valid_ = true;
    }
  }
  double degreesOf(const String &text) { // ddmm.mmmm
    double value = text.toDouble();
    int degrees = value / 100;
    return degrees + (value - degrees * 100) / 60;
  }

  String line_;
  uint32_t chars_ = 0, failed_ = 0, fixes_ = 0;
};
