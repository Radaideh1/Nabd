// SPDX-License-Identifier: GPL-3.0-or-later
// Small modules that a program talks to: a box with the names of the pins, a
// slider for everything that the sensor feels, and a light while it has power.
#include "symbol_drawing.h"

#include <algorithm>
#include <cmath>

namespace app {
namespace {

using core::Params;

struct Module {
  const char *name;
  const char *sign; // for the palette
  std::span<const char *const> left; // names of the pins from top to bottom
  int sliders;
  std::span<const char *const> right = {};
  std::span<const char *const> addresses = {}; // chosen with the first value
  constexpr int leftRows() const { return static_cast<int>(left.size()); }
  constexpr int rightRows() const { return static_cast<int>(right.size()); }
  constexpr double top() const { return -leftRows() - 1.0; }
  constexpr double bottom() const { return leftRows() + 0.6; }
};

constexpr const char *kBus[] = {"VCC", "GND", "SCL", "SDA"};
constexpr const char *kWire[] = {"VCC", "DATA", "GND"};
constexpr const char *kProbe[] = {"VDD", "DQ", "GND"};
constexpr const char *kSound[] = {"VCC", "TRIG", "ECHO", "GND"};
constexpr const char *kInputs[] = {"A0", "A1", "A2", "A3"};
constexpr const char *kShunt[] = {"V+", "V\u2212"};

constexpr const char *kBosch[] = {"0x76", "0x77"};
constexpr const char *kSht[] = {"0x44", "0x45"};
constexpr const char *kAht[] = {"0x38"};
constexpr const char *kLight[] = {"0x23", "0x5C"};
constexpr const char *kMotion[] = {"0x68", "0x69"};
constexpr const char *kAdc[] = {"0x48", "0x49", "0x4A", "0x4B"};
constexpr const char *kMeter[] = {"0x40", "0x41", "0x44", "0x45"};

constexpr Module kDht11{"DHT11", "\u00B0C %", kWire, 2};
constexpr Module kDht22{"DHT22", "\u00B0C %", kWire, 2};
constexpr Module kDs18b20{"DS18B20", "\u00B0C", kProbe, 1};
constexpr Module kUltrasonic{"HC-SR04", "cm", kSound, 1};
constexpr Module kBme280{"BME280", "\u00B0C %", kBus, 3, {}, kBosch};
constexpr Module kBmp280{"BMP280", "hPa", kBus, 2, {}, kBosch};
constexpr Module kSht31{"SHT31", "\u00B0C %", kBus, 2, {}, kSht};
constexpr Module kAht20{"AHT20", "\u00B0C %", kBus, 2, {}, kAht};
constexpr Module kBh1750{"BH1750", "lx", kBus, 1, {}, kLight};
constexpr Module kMpu6050{"MPU6050", "g", kBus, 3, {}, kMotion};
constexpr Module kAds1115{"ADS1115", "V", kBus, 0, kInputs, kAdc};
constexpr Module kIna219{"INA219", "A", kBus, 0, kShunt, kMeter};

constexpr double kWide = 4; // half of it
constexpr int rowY(int row, int rows) { return 2 * row - (rows - 1); }

template <const Module &M> std::vector<PinShape> pins(const Params &) {
  std::vector<PinShape> all;
  for (int row = 0; row < M.leftRows(); ++row) all.push_back({{-5, rowY(row, M.leftRows())}, kLeft});
  for (int row = 0; row < M.rightRows(); ++row) all.push_back({{5, rowY(row, M.rightRows())}, kRight});
  return all;
}
template <const Module &M> QRectF body(const Params &) { return {-kWide, M.top(), 2 * kWide, M.bottom() - M.top()}; }
template <const Module &M> QPointF sliderCenter(int i) { return {1.7, 2.3 * i - 1.15 * (M.sliders - 1) - 0.1}; }

template <const Module &M> void draw(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(body<M>(p), 0.4, 0.4);
  for (int row = 0; row < M.leftRows(); ++row) {
    const double y = rowY(row, M.leftRows());
    line(g, -5, y, -kWide, y);
    drawText(g, M.left[static_cast<std::size_t>(row)], {-2.8, y}, state.rotation, 10);
  }
  for (int row = 0; row < M.rightRows(); ++row) {
    const double y = rowY(row, M.rightRows());
    line(g, kWide, y, 5, y);
    drawText(g, M.right[static_cast<std::size_t>(row)], {3, y}, state.rotation, 10);
  }

  // The name with the address, and the light.
  QString name = QString::fromUtf8(M.name);
  if (!M.addresses.empty()) {
    const double chosen = state.values.empty() ? 0 : std::round(state.values[0]);
    name += QStringLiteral("  ") + QString::fromLatin1(M.addresses[static_cast<std::size_t>(std::clamp(chosen, 0.0, static_cast<double>(M.addresses.size() - 1)))]);
  }
  drawText(g, name.toUtf8().constData(), {-0.4, M.top() + 0.95}, along(state), 11);
  g.save();
  QPen pen = g.pen();
  pen.setWidthF(kThin);
  g.setPen(pen);
  const QPointF lamp(3.3, M.top() + 0.75);
  if (state.light > 0) {
    g.setBrush(state.lit);
    for (int i = 0; i < 4; ++i) { // not by color alone
      const double x = i % 2 == 0 ? 1 : -1, y = i < 2 ? 1 : -1;
      g.drawLine(lamp + QPointF(0.32 * x, 0.32 * y), lamp + QPointF(0.52 * x, 0.52 * y));
    }
  }
  g.drawEllipse(lamp, 0.28, 0.28);
  g.restore();
  for (int i = 0; i < M.sliders; ++i) drawSlider(g, p, colors, state, sliderCenter<M>(i), static_cast<std::size_t>(i));
}

template <const Module &M> std::optional<Choice> numberAt(QPointF at) {
  if (at.x() < -0.8) return std::nullopt; // the names of the pins
  for (int i = 0; i < M.sliders; ++i)
    if (const auto choice = sliderAt(at, sliderCenter<M>(i), static_cast<std::size_t>(i))) return choice;
  return std::nullopt;
}

template <const Module &M> void icon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-2, -2.2, 5, 4.4), 0.4, 0.4);
  for (int i = 0; i < M.leftRows(); ++i) line(g, -2.9, i * 1.1 - 0.55 * (M.leftRows() - 1), -2, i * 1.1 - 0.55 * (M.leftRows() - 1));
  drawText(g, M.sign, {0.5, 0}, 0, 14);
}

template <const Module &M> void add(std::vector<Symbol> &all, const char *type, const char *name, const char *keywords) {
  static const char *const modules = QT_TRANSLATE_NOOP("Symbols", "Sensors for programs");
  all.push_back({type, name, modules, keywords, false, pins<M>, body<M>, draw<M>, icon<M>, M.sliders > 0 ? numberAt<M> : nullptr});
}

} // namespace

void addModuleSymbols(std::vector<Symbol> &all) {
  add<kDht11>(all, "dht11", QT_TRANSLATE_NOOP("Symbols", "DHT11 temperature and humidity"), "analog iot sensor module one wire weather");
  add<kDht22>(all, "dht22", QT_TRANSLATE_NOOP("Symbols", "DHT22 temperature and humidity"), "analog iot sensor module one wire weather am2302");
  add<kDs18b20>(all, "ds18b20", QT_TRANSLATE_NOOP("Symbols", "DS18B20 temperature"), "analog iot sensor 1-wire onewire dallas probe water");
  add<kUltrasonic>(all, "hcsr04", QT_TRANSLATE_NOOP("Symbols", "HC-SR04 distance"), "analog iot sensor module ultrasonic sound echo robot level");
  add<kBme280>(all, "bme280", QT_TRANSLATE_NOOP("Symbols", "BME280 temperature, humidity, pressure"), "analog iot sensor module i2c weather bosch");
  add<kBmp280>(all, "bmp280", QT_TRANSLATE_NOOP("Symbols", "BMP280 temperature, pressure"), "analog iot sensor module i2c weather bosch altitude");
  add<kSht31>(all, "sht31", QT_TRANSLATE_NOOP("Symbols", "SHT31 temperature and humidity"), "analog iot sensor module i2c weather sht30");
  add<kAht20>(all, "aht20", QT_TRANSLATE_NOOP("Symbols", "AHT20 temperature and humidity"), "analog iot sensor module i2c weather aht10");
  add<kBh1750>(all, "bh1750", QT_TRANSLATE_NOOP("Symbols", "BH1750 light"), "analog iot sensor module i2c lux brightness");
  add<kMpu6050>(all, "mpu6050", QT_TRANSLATE_NOOP("Symbols", "MPU6050 motion"), "analog iot sensor module i2c acceleration gyroscope tilt imu gy-521");
  add<kAds1115>(all, "ads1115", QT_TRANSLATE_NOOP("Symbols", "ADS1115 voltage inputs"), "analog iot module i2c adc converter analog 16 bit");
  add<kIna219>(all, "ina219", QT_TRANSLATE_NOOP("Symbols", "INA219 current and voltage"), "analog iot sensor module i2c power battery");
}

} // namespace app
