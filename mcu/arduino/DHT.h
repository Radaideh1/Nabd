// SPDX-License-Identifier: GPL-3.0-or-later
// Temperature and humidity from a DHT11 or DHT22.

#define DHT11 11
#define DHT12 12
#define DHT21 21
#define DHT22 22
#define AM2301 21

class DHT {
public:
  DHT(uint8_t pin, uint8_t type, uint8_t count = 6) : pin_(pin), type_(type) { }

  void begin(uint8_t microseconds = 55) { pinMode(pin_, INPUT_PULLUP); }

  float readTemperature(bool fahrenheit = false, bool force = false) {
    if (!read(force)) return NAN;
    float t = type_ == DHT11 || type_ == DHT12 ? data_[2] + (data_[3] & 0x0F) * 0.1f : ((data_[2] & 0x7F) * 256 + data_[3]) * 0.1f;
    if ((type_ == DHT11 || type_ == DHT12 ? data_[3] : data_[2]) & 0x80) t = -t;
    return fahrenheit ? convertCtoF(t) : t;
  }
  float readHumidity(bool force = false) {
    if (!read(force)) return NAN;
    return type_ == DHT11 || type_ == DHT12 ? data_[0] + data_[1] * 0.1f : (data_[0] * 256 + data_[1]) * 0.1f;
  }

  float convertCtoF(float c) { return c * 1.8f + 32; }
  float convertFtoC(float f) { return (f - 32) / 1.8f; }
  // How warm it feels, after the equation of the weather service of the USA.
  float computeHeatIndex(float temperature, float humidity, bool isFahrenheit = true) {
    float t = isFahrenheit ? temperature : convertCtoF(temperature), h = humidity;
    float result = 0.5f * (t + 61.0f + (t - 68.0f) * 1.2f + h * 0.094f);
    if ((result + t) / 2 >= 80) {
      result = -42.379f + 2.04901523f * t + 10.14333127f * h - 0.22475541f * t * h - 0.00683783f * t * t - 0.05481717f * h * h + 0.00122874f * t * t * h + 0.00085282f * t * h * h - 0.00000199f * t * t * h * h;
      if (h < 13 && t >= 80 && t <= 112) result -= (13 - h) / 4 * sqrt((17 - fabs(t - 95)) / 17);
      else if (h > 85 && t >= 80 && t <= 87) result += (h - 85) / 10 * (87 - t) / 5;
    }
    return isFahrenheit ? result : convertFtoC(result);
  }

  // The sensor needs two seconds between two measurements.
  bool read(bool force = false) {
    if (asked_ && !force && millis() - last_ < 2000) return good_;
    asked_ = true;
    last_ = millis();
    good_ = false;
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, LOW);
    if (type_ == DHT11) delay(20);
    else delayMicroseconds(1100);
    pinMode(pin_, INPUT_PULLUP);
    if (pulseIn(pin_, HIGH, 1000) == 0) return false;
    for (int i = 0; i < 5; i++) data_[i] = 0;
    for (int i = 0; i < 40; i++) {
      unsigned long high = pulseIn(pin_, HIGH, 1000);
      if (high == 0) return false;
      data_[i / 8] = data_[i / 8] << 1 | (high > 48 ? 1 : 0);
    }
    good_ = ((data_[0] + data_[1] + data_[2] + data_[3]) & 0xFF) == data_[4];
    return good_;
  }

private:
  uint8_t pin_, type_;
  uint8_t data_[5];
  unsigned long last_ = 0;
  bool asked_ = false, good_ = false;
};
