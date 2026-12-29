// SPDX-License-Identifier: GPL-3.0-or-later
// Temperature, humidity, air pressure and gas from a BME680, over I2C.
#include <__chip.h>

#define BME68X_DEFAULT_ADDRESS 0x77
#define BME680_DEFAULT_ADDRESS 0x77
#define BME680_OS_NONE 0
#define BME680_OS_1X 1
#define BME680_OS_2X 2
#define BME680_OS_4X 3
#define BME680_OS_8X 4
#define BME680_OS_16X 5
#define BME680_FILTER_SIZE_0 0
#define BME680_FILTER_SIZE_1 1
#define BME680_FILTER_SIZE_3 2
#define BME680_FILTER_SIZE_7 3
#define BME680_FILTER_SIZE_15 4
#define BME680_FILTER_SIZE_31 5
#define BME680_FILTER_SIZE_63 6
#define BME680_FILTER_SIZE_127 7

class Adafruit_BME680 {
public:
  float temperature = NAN, humidity = NAN;
  uint32_t pressure = 0, gas_resistance = 0;

  Adafruit_BME680(TwoWire *wire = &Wire) { wire_ = wire; }

  bool begin(uint8_t address = BME68X_DEFAULT_ADDRESS, bool initSettings = true) {
    if (!chip_.begin(address, wire_) || chip_.read(0xD0) != 0x61) return false;
    chip_.write(0xE0, 0xB6);
    delay(10);
    t1_ = both(0xE9), t2_ = (int16_t)both(0x8A), t3_ = small(0x8C);
    p1_ = both(0x8E), p2_ = (int16_t)both(0x90), p3_ = small(0x92), p4_ = (int16_t)both(0x94), p5_ = (int16_t)both(0x96);
    p6_ = small(0x99), p7_ = small(0x98), p8_ = (int16_t)both(0x9C), p9_ = (int16_t)both(0x9E), p10_ = chip_.read(0xA0);
    int middle = chip_.read(0xE2);
    h2_ = chip_.read(0xE1) << 4 | middle >> 4;
    h1_ = chip_.read(0xE3) << 4 | (middle & 0xF);
    h3_ = small(0xE4), h4_ = small(0xE5), h5_ = small(0xE6), h6_ = chip_.read(0xE7), h7_ = small(0xE8);
    g1_ = small(0xED), g2_ = (int16_t)both(0xEB), g3_ = small(0xEE);
    heatRange_ = chip_.read(0x02) >> 4 & 3;
    heatValue_ = small(0x00);
    error_ = small(0x04) >> 4;
    if (initSettings) {
      setTemperatureOversampling(BME680_OS_8X);
      setHumidityOversampling(BME680_OS_2X);
      setPressureOversampling(BME680_OS_4X);
      setIIRFilterSize(BME680_FILTER_SIZE_3);
      setGasHeater(320, 150);
    }
    return true;
  }

  bool setTemperatureOversampling(uint8_t value) { return choose(t_, value); }
  bool setHumidityOversampling(uint8_t value) { return choose(h_, value); }
  bool setPressureOversampling(uint8_t value) { return choose(p_, value); }
  bool setIIRFilterSize(uint8_t value) { return choose(filter_, value); }
  bool setGasHeater(uint16_t celsius, uint16_t milliseconds) {
    celsius_ = celsius;
    milliseconds_ = milliseconds;
    return true;
  }
  bool setODR(uint8_t value) { return true; }

  unsigned long beginReading() {
    if (ready_ != 0) return ready_;
    bool heats = celsius_ > 0 && milliseconds_ > 0;
    if (heats) {
      double a = g1_ / 16.0 + 49, b = g2_ / 32768.0 * 0.0005 + 0.00235, c = g3_ / 1024.0;
      double wanted = a * (1 + b * min(celsius_, 400)) + c * 25;
      chip_.write(0x5A, (uint8_t)(3.4 * (wanted * (4.0 / (4 + heatRange_)) * (1 / (1 + heatValue_ * 0.002)) - 25)));
      int time = milliseconds_, times = 0;
      while (time > 63 && times < 3) time /= 4, times++;
      chip_.write(0x64, time > 63 ? 0xFF : time | times << 6);
    }
    chip_.write(0x70, heats ? 0 : 8);
    chip_.write(0x71, heats ? 0x10 : 0);
    chip_.write(0x72, h_);
    chip_.write(0x75, filter_ << 2);
    chip_.write(0x74, t_ << 5 | p_ << 2 | 1);
    unsigned long micro = (cycles(t_) + cycles(p_) + cycles(h_)) * 1963 + 477 * 9 + 1000;
    ready_ = millis() + micro / 1000 + 1 + (heats ? milliseconds_ : 0);
    return ready_;
  }
  int remainingReadingMillis() {
    if (ready_ == 0) return -1;
    long left = ready_ - millis();
    return left > 0 ? left : 0;
  }
  bool endReading() {
    if (beginReading() == 0) return false;
    delay(remainingReadingMillis());
    ready_ = 0;
    for (int i = 0; i < 20 && !(chip_.read(0x1D) & 0x80); i++) delay(5);
    uint8_t data[15];
    if (!chip_.read(0x1D, data, 15) || !(data[0] & 0x80)) return false;
    long p = (long)data[2] << 12 | (long)data[3] << 4 | data[4] >> 4, t = (long)data[5] << 12 | (long)data[6] << 4 | data[7] >> 4;
    int h = data[8] << 8 | data[9], gas = data[13] << 2 | data[14] >> 6;
    double a = (t / 16384.0 - t1_ / 1024.0) * t2_, b = t / 131072.0 - t1_ / 8192.0;
    double fine = a + b * b * t3_ * 16;
    temperature = t_ ? fine / 5120 : NAN;
    humidity = h_ ? relative(h, fine / 5120) : NAN;
    pressure = p_ ? (uint32_t)(pascal(p, fine) + 0.5) : 0;
    gas_resistance = (data[14] & 0x30) == 0x30 ? (uint32_t)(ohms(gas, data[14] & 0xF) + 0.5) : 0;
    return true;
  }
  bool performReading() { return endReading(); }

  float readTemperature() { return performReading() ? temperature : NAN; }
  float readPressure() { return performReading() ? pressure : NAN; } // in Pa
  float readHumidity() { return performReading() ? humidity : NAN; }
  uint32_t readGas() { return performReading() ? gas_resistance : 0; } // in ohms
  float readAltitude(float seaLevel) { return 44330.0 * (1.0 - pow(readPressure() / 100.0F / seaLevel, 0.1903)); }

private:
  uint16_t both(uint8_t place) { return chip_.read16low(place); }
  int small(uint8_t place) { return (int8_t)chip_.read(place); }
  bool choose(uint8_t &setting, uint8_t value) {
    if (value > 7) return false;
    setting = value;
    return true;
  }
  int cycles(int setting) { return setting == 0 ? 0 : 1 << (setting > 5 ? 4 : setting - 1); }
  double pascal(long raw, double fine) {
    double a = fine / 2 - 64000;
    double b = a * a * p6_ / 131072 + a * p5_ * 2;
    b = b / 4 + p4_ * 65536.0;
    double c = (p3_ * a * a / 16384 + p2_ * a) / 524288;
    c = (1 + c / 32768) * p1_;
    double p = (1048576 - raw - b / 4096) * 6250 / c, q = p / 256;
    return p + (p9_ * p * p / 2147483648.0 + p * p8_ / 32768 + q * q * q * p10_ / 131072 + p7_ * 128) / 16;
  }
  double relative(int raw, double celsius) {
    double a = raw - (h1_ * 16 + h3_ / 2.0 * celsius);
    double b = a * h2_ / 262144.0 * (1 + h4_ / 16384.0 * celsius + h5_ / 1048576.0 * celsius * celsius);
    double all = b + (h6_ / 16384.0 + h7_ / 2097152.0 * celsius) * b * b;
    return constrain(all, 0.0, 100.0);
  }
  double ohms(int raw, int range) {
    const float first[16] = {0, 0, 0, 0, 0, -1, 0, -0.8, 0, 0, -0.2, -0.5, 0, -1, 0, 0};
    const float second[16] = {0, 0, 0, 0, 0.1, 0.7, 0, -0.8, -0.1, 0, 0, 0, 0, 0, 0, 0};
    double a = (1340 + 5.0 * error_) * (1 + first[range] / 100), b = 1 + second[range] / 100;
    return 1 / (b * 0.000000125 * (1 << range) * ((raw - 512) / a + 1));
  }

  TwoWire *wire_;
  __Chip chip_;
  uint8_t t_ = 0, p_ = 0, h_ = 0, filter_ = 0;
  uint16_t celsius_ = 0, milliseconds_ = 0;
  unsigned long ready_ = 0;
  int t1_, t2_, t3_, p1_, p2_, p3_, p4_, p5_, p6_, p7_, p8_, p9_, p10_, h1_, h2_, h3_, h4_, h5_, h6_, h7_, g1_, g2_, g3_;
  int heatRange_ = 0, heatValue_ = 0, error_ = 0;
};
