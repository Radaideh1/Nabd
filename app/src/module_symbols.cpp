// SPDX-License-Identifier: GPL-3.0-or-later
// Small modules that a program talks to: a box with the names of the pins, a
// slider for everything that the sensor feels, and a light while it has power.
#include "symbol_drawing.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace app {
namespace {

using core::Params;

struct Module {
  const char *name;
  const char *sign; // for the palette
  std::span<const char *const> left = {}; // names of the pins from top to bottom, null for a gap
  int sliders;
  std::span<const char *const> right = {};
  std::span<const char *const> addresses = {}; // chosen with the first value
  std::span<const std::uint8_t> order = {};    // the pin at each name, if they do not follow each other
  bool light = true;                           // it shows whether it has its supply
  constexpr int leftRows() const { return static_cast<int>(left.size()); }
  constexpr int rightRows() const { return static_cast<int>(right.size()); }
  constexpr double height() const { return std::max({static_cast<double>(leftRows()), static_cast<double>(rightRows()), 1.2 * sliders}); }
  constexpr double top() const { return -height() - 1.4; }
  constexpr double bottom() const { return height() + 0.6; }
};

constexpr const char *kBus[] = {"VCC", "GND", "SCL", "SDA"};
constexpr const char *kBusWake[] = {"VCC", "GND", "SCL", "SDA", "WAK"};
constexpr const char *kBusTells[] = {"VCC", "GND", "SCL", "SDA", "INT"};
constexpr const char *kBusSleeps[] = {"VCC", "GND", "SCL", "SDA", "XSH"};
constexpr const char *kWire[] = {"VCC", "DATA", "GND"};
constexpr const char *kProbe[] = {"VDD", "DQ", "GND"};
constexpr const char *kSound[] = {"VCC", "TRIG", "ECHO", "GND"};
constexpr const char *kPortPins[] = {"VIN", "GND", "RX", "TX", "PWM"};
constexpr const char *kDustPins[] = {"VCC", "GND", "SET", "RX", "TX", "RST"};
constexpr const char *kCouplePins[] = {"GND", "VCC", "SCK", "CS", "SO"};
constexpr const char *kInputs[] = {"A0", "A1", "A2", "A3"};
constexpr const char *kChannels[] = {"CH0", "CH1", "CH2", "CH3", "CH4", "CH5", "CH6", "CH7"};
constexpr const char *kConverterPins[] = {"VDD", "VREF", "AGND", "CLK", "DOUT", "DIN", "CS", "DGND"};
constexpr const char *kOutput[] = {"OUT"};
constexpr const char *kShunt[] = {"V+", "V\u2212"};
constexpr const char *kFineShunt[] = {"IN+", "IN\u2212", "VBUS"};
constexpr const char *kHallPins[] = {"VCC", "OUT", "GND"};
constexpr const char *kScalePins[] = {"VCC", "GND", "DT", "SCK"};
constexpr const char *kBridges[] = {"E+", "E\u2212", "A+", "A\u2212", "B+", "B\u2212"};
constexpr const char *kThrough[] = {"IP+", "IP\u2212"};
constexpr const char *kEight[] = {"P0", "P1", "P2", "P3", "P4", "P5", "P6", "P7"};
constexpr const char *kPortB[] = {"VCC", "GND", "SCL", "SDA", "PB0", "PB1", "PB2", "PB3", "PB4", "PB5", "PB6", "PB7"};
constexpr const char *kPortA[] = {"RST", "INTA", "INTB", nullptr, "PA0", "PA1", "PA2", "PA3", "PA4", "PA5", "PA6", "PA7"};
constexpr std::uint8_t kSixteen[] = {0, 1, 2, 3, 15, 16, 17, 18, 19, 20, 21, 22, 4, 5, 6, 0, 7, 8, 9, 10, 11, 12, 13, 14};
constexpr const char *kLastOutputs[] = {"VCC", "GND", "SCL", "SDA", "OE", "8", "9", "10", "11", "12", "13", "14", "15"};
constexpr const char *kFirstOutputs[] = {"0", "1", "2", "3", "4", "5", "6", "7"};
constexpr std::uint8_t kSixteenOutputs[] = {0, 1, 2, 3, 4, 13, 14, 15, 16, 17, 18, 19, 20, 5, 6, 7, 8, 9, 10, 11, 12};
constexpr const char *kFirstWays[] = {"VIN", "GND", "SCL", "SDA", "RST", "SD0", "SC0", "SD1", "SC1", "SD2", "SC2"};
constexpr const char *kOtherWays[] = {"SD3", "SC3", "SD4", "SC4", "SD5", "SC5", "SD6", "SC6", "SD7", "SC7"};

constexpr const char *kBosch[] = {"0x76", "0x77"};
constexpr const char *kSht[] = {"0x44", "0x45"};
constexpr const char *kAht[] = {"0x38"};
constexpr const char *kLight[] = {"0x23", "0x5C"};
constexpr const char *kMotion[] = {"0x68", "0x69"};
constexpr const char *kTilts[] = {"0x53", "0x1D"};
constexpr const char *kPositions[] = {"0x28", "0x29"};
constexpr const char *kCompass[] = {"0x1E"};
constexpr const char *kLaser[] = {"0x29"};
constexpr const char *kAdc[] = {"0x48", "0x49", "0x4A", "0x4B"};
constexpr const char *kMeter[] = {"0x40", "0x41", "0x44", "0x45"};
constexpr const char *kFine[] = {"0x40", "0x41", "0x42", "0x43", "0x44", "0x45", "0x46", "0x47", "0x48", "0x49", "0x4A", "0x4B", "0x4C", "0x4D", "0x4E", "0x4F"};
constexpr const char *kGas[] = {"0x77", "0x76"};
constexpr const char *kVapour[] = {"0x5A", "0x5B"};
constexpr const char *kSgp[] = {"0x58"};
constexpr const char *kScd[] = {"0x62"};
constexpr const char *kVeml[] = {"0x10"};
constexpr const char *kDiodes[] = {"0x39", "0x29", "0x49"};
constexpr const char *kColour[] = {"0x29"};
constexpr const char *kGesture[] = {"0x39"};
constexpr const char *kDac[] = {"0x60", "0x61", "0x62", "0x63", "0x64", "0x65", "0x66", "0x67"};
constexpr const char *kExpander[] = {"0x20", "0x21", "0x22", "0x23", "0x24", "0x25", "0x26", "0x27"};
constexpr const char *kSwitch[] = {"0x70", "0x71", "0x72", "0x73", "0x74", "0x75", "0x76", "0x77"};
constexpr const char *kTouch[] = {"0x5A", "0x5B", "0x5C", "0x5D"};
constexpr const char *kRanges[] = {"5 A", "20 A", "30 A"};

constexpr Module kDht11{"DHT11", "\u00B0C %", kWire, 2};
constexpr Module kDht22{"DHT22", "\u00B0C %", kWire, 2};
constexpr Module kDs18b20{"DS18B20", "\u00B0C", kProbe, 1};
constexpr Module kMax6675{"MAX6675", "1000\u00B0", kCouplePins, 1};
constexpr Module kSht31{"SHT31", "\u00B0C %", kBus, 2, {}, kSht};
constexpr Module kAht20{"AHT20", "\u00B0C %", kBus, 2, {}, kAht};
constexpr Module kBmp280{"BMP280", "hPa", kBus, 2, {}, kBosch};
constexpr Module kBme280{"BME280", "\u00B0C %", kBus, 3, {}, kBosch};
constexpr Module kBme680{"BME680", "gas", kBus, 4, {}, kGas};
constexpr Module kSgp30{"SGP30", "gas", kBus, 2, {}, kSgp};
constexpr Module kCcs811{"CCS811", "gas", kBusWake, 2, {}, kVapour};
constexpr Module kScd41{"SCD41", "CO\u2082", kBus, 3, {}, kScd};
constexpr Module kMhz19{"MH-Z19B", "CO\u2082", kPortPins, 2};
constexpr Module kPms5003{"PMS5003", "dust", kDustPins, 1};

constexpr Module kUltrasonic{"HC-SR04", "cm", kSound, 1};
constexpr Module kVl53l0x{"VL53L0X", "mm", kBusSleeps, 1, {}, kLaser};
constexpr Module kSharp{"GP2Y0A21", "cm", kHallPins, 1, {}, {}, {}, false};
constexpr Module kMpu6050{"MPU6050", "g", kBus, 3, {}, kMotion};
constexpr Module kAdxl345{"ADXL345", "g", kBus, 2, {}, kTilts};
constexpr Module kBno055{"BNO055", "x y z", kBus, 3, {}, kPositions};
constexpr Module kHmc5883l{"HMC5883L", "N", kBus, 1, {}, kCompass};
constexpr Module kHx711{"HX711", "24 bit", kScalePins, 0, kBridges};
constexpr Module kFlow{"YF-S201", "L/min", kHallPins, 1};
constexpr Module kApds9960{"APDS-9960", "hand", kBus, 3, {}, kGesture};
constexpr Module kBh1750{"BH1750", "lx", kBus, 1, {}, kLight};
constexpr Module kVeml7700{"VEML7700", "lx", kBus, 1, {}, kVeml};
constexpr Module kTsl2561{"TSL2561", "lx", kBus, 1, {}, kDiodes};
constexpr Module kTcs34725{"TCS34725", "RGB", kBus, 3, {}, kColour};

constexpr Module kAds1115{"ADS1115", "V", kBus, 0, kInputs, kAdc};
constexpr Module kMcp3008{"MCP3008", "V", kChannels, 0, kConverterPins};
constexpr Module kMcp4725{"MCP4725", "V", kBus, 0, kOutput, kDac};
constexpr Module kIna219{"INA219", "A", kBus, 0, kShunt, kMeter};
constexpr Module kIna226{"INA226", "A", kBus, 0, kFineShunt, kFine};
constexpr Module kAcs712{"ACS712", "A", kHallPins, 0, kThrough, kRanges, {}, false};
constexpr Module kPcf8574{"PCF8574", "8 pins", kBusTells, 0, kEight, kExpander};
constexpr Module kMcp23017{"MCP23017", "16 pins", kPortB, 0, kPortA, kExpander, kSixteen};
constexpr Module kPca9685{"PCA9685", "16 PWM", kLastOutputs, 0, kFirstOutputs, kFine, kSixteenOutputs};
constexpr Module kTca9548a{"TCA9548A", "8 I\u00B2C", kFirstWays, 0, kOtherWays, kSwitch};
constexpr Module kMpr121{"MPR121", "touch", kBusTells, 0, {}, kTouch};

constexpr const char *kBusWave[] = {"VCC", "GND", "SCL", "SDA", "SQW"};
constexpr const char *kPages[] = {"0x50", "0x51", "0x52", "0x53", "0x54", "0x55", "0x56", "0x57"};
constexpr Module kDs1307{"DS1307", "clock", kBusWave, 0};
constexpr Module kDs3231{"DS3231", "clock", kBusWave, 1};
constexpr Module kAt24c32{"AT24C32", "4 KB", kBus, 0, {}, kPages};

constexpr const char *kCardPins[] = {"VCC", "GND", "SCK", "MISO", "MOSI", "CS"};
constexpr const char *kFlashPins[] = {"VCC", "GND", "CS", "DO", "DI", "CLK"};
constexpr Module kSdCard{"SD card", "SD", kCardPins, 0};
constexpr Module kW25q80{"W25Q80", "1 MB", kFlashPins, 0};

constexpr const char *kRadioPins[] = {"VCC", "GND", "SCK", "MISO", "MOSI", "NSS", "RST", "DIO0"};
constexpr Module kSx1276{"SX1276", "LoRa", kRadioPins, 1};
constexpr const char *kCommandPins[] = {"VCC", "GND", "SCK", "MISO", "MOSI", "NSS", "RST", "BUSY", "DIO1"};
constexpr Module kSx1262{"SX1262", "LoRa", kCommandPins, 1};

constexpr const char *kReaderPins[] = {"VCC", "GND", "RST", "SCK", "MISO", "MOSI", "SDA"};
constexpr const char *kPositionPins[] = {"VCC", "GND", "RX", "TX"};
constexpr const char *kLightPins[] = {"VCC", "GND", "OUT"};
constexpr Module kMfrc522{"MFRC522", "RFID", kReaderPins, 1};
constexpr Module kNeo6m{"NEO-6M", "GPS", kPositionPins, 1};
constexpr Module kIrReceiver{"IR remote", "IR", kLightPins, 1};

constexpr const char *kDriverPins[] = {"VCC", "GND", "DI", "DE", "RE", "RO"};
constexpr const char *kPairPins[] = {"A", "B"};
constexpr const char *kPowerPins[] = {"VCC", "GND"};
constexpr const char *kCanPins[] = {"VCC", "GND", "SCK", "MISO", "MOSI", "CS", "INT"};
constexpr const char *kCanWires[] = {"CANH", "CANL"};
constexpr Module kMax485{"MAX485", "485", kDriverPins, 0, kPairPins};
constexpr Module kModbusSensor{"Modbus", "T/H", kPowerPins, 2, kPairPins};
constexpr Module kMcp2515{"MCP2515", "CAN", kCanPins, 0, kCanWires};

constexpr const char *kCellPins[] = {"B+", "B\u2212"};
constexpr const char *kChargerIn[] = {"IN+", "IN\u2212"};
constexpr const char *kOut[] = {"OUT+", "OUT\u2212"};
constexpr const char *kPlusMinus[] = {"+", "\u2212"};
constexpr const char *kEnds[] = {"A", "B"};
constexpr const char *kWatched[] = {"VCC", "GND", "RST"};
constexpr Module kMax17048{"MAX17048", "%", kBus, 0};
constexpr Module kLipo{"Li-ion", "BAT", kCellPins, 0, {}, {}, {}, false};
constexpr Module kTp4056{"TP4056", "CHG", kChargerIn, 0, kCellPins, {}, {}, false};
constexpr Module kSolarCell{"Solar", "SUN", kPlusMinus, 1, {}, {}, {}, false};
constexpr Module kLm2596{"LM2596", "BUCK", kChargerIn, 0, kOut, {}, {}, false};
constexpr Module kMt3608{"MT3608", "BOOST", kChargerIn, 0, kOut, {}, {}, false};
constexpr Module kPolyfuse{"PTC fuse", "PTC", kEnds, 0, {}, {}, {}, false};
constexpr Module kTvsDiode{"TVS", "TVS", kEnds, 0, {}, {}, {}, false};
constexpr Module kSupervisorChip{"Supervisor", "RST", kWatched, 0, {}, {}, {}, false};

constexpr Module kW5500{"W5500", "LAN", kCardPins, 0};

constexpr const char *kCtxPins[] = {"VCC", "GND", "CTX", "CRX"};
constexpr Module kSn65hvd230{"SN65HVD230", "CAN", kCtxPins, 0, kCanWires};

constexpr double kWide = 4; // half of it
constexpr int rowY(int row, int rows) { return 2 * row - (rows - 1); }

template <const Module &M> std::vector<PinShape> pins(const Params &) {
  std::vector<PinShape> all;
  std::vector<std::size_t> order;
  const auto place = [&](std::span<const char *const> names, int x, io::Point away) {
    for (std::size_t row = 0; row < names.size(); ++row) {
      const std::size_t at = static_cast<std::size_t>(x < 0 ? 0 : M.leftRows()) + row;
      if (!names[row]) continue;
      all.push_back({{x, rowY(static_cast<int>(row), static_cast<int>(names.size()))}, away});
      order.push_back(M.order.empty() ? all.size() - 1 : M.order[at]);
    }
  };
  place(M.left, -5, kLeft);
  place(M.right, 5, kRight);
  std::vector<PinShape> sorted(all.size());
  for (std::size_t i = 0; i < all.size(); ++i) sorted[order[i]] = all[i];
  return sorted;
}
template <const Module &M> QRectF body(const Params &) { return {-kWide, M.top(), 2 * kWide, M.bottom() - M.top()}; }
template <const Module &M> QPointF sliderCenter(int i) { return {M.rightRows() > 0 ? 0.35 : 1.7, 2.3 * i - 1.15 * (M.sliders - 1) - 0.1}; }

template <const Module &M> void draw(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  if (!state.reading.empty()) drawText(g, state.reading.c_str(), {0, M.bottom() - 0.7}, state.rotation, 11);
  g.setBrush(colors.fill);
  g.drawRoundedRect(body<M>(p), 0.4, 0.4);
  const auto names = [&](std::span<const char *const> all, double x, double middle) {
    for (std::size_t row = 0; row < all.size(); ++row) {
      if (!all[row]) continue;
      const double y = rowY(static_cast<int>(row), static_cast<int>(all.size()));
      line(g, x, y, std::copysign(kWide, x), y);
      drawText(g, all[row], {middle, y}, state.rotation, 10);
    }
  };
  names(M.left, -5, -2.8);
  names(M.right, 5, 2.9);

  // The name with the address, and the light.
  QString name = QString::fromUtf8(M.name);
  if (!M.addresses.empty()) {
    const double chosen = state.values.empty() ? 0 : std::round(state.values[0]);
    name += QStringLiteral("  ") + QString::fromLatin1(M.addresses[static_cast<std::size_t>(std::clamp(chosen, 0.0, static_cast<double>(M.addresses.size() - 1)))]);
  }
  drawText(g, name.toUtf8().constData(), {-0.4, M.top() + 0.95}, along(state), 11);
  if (M.light) drawPowerLight(g, {3.3, M.top() + 0.75}, state);
  for (int i = 0; i < M.sliders; ++i) drawSlider(g, p, colors, state, sliderCenter<M>(i), static_cast<std::size_t>(i));
}

template <const Module &M> std::optional<Choice> numberAt(QPointF at) {
  for (int i = 0; i < M.sliders; ++i) {
    if (std::abs(at.x() - sliderCenter<M>(i).x()) > 2.5) return std::nullopt; // the names of the pins
    if (const auto choice = sliderAt(at, sliderCenter<M>(i), static_cast<std::size_t>(i))) return choice;
  }
  return std::nullopt;
}

// The twelve keys of an MPR121, three in a row. One finger can touch one of them.
constexpr int kTouchKeys = 12;
QRectF touchArea(int key) { return {-1.05 + 1.65 * (key % 3), -3.35 + 1.95 * (key / 3), 1.4, 1.7}; }
unsigned touchNumber(int key) { return static_cast<unsigned>(std::lround(100.0 * (key + 1) / kTouchKeys)); }
void drawTouchKeys(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  draw<kMpr121>(g, p, colors, state);
  const QPen pen = g.pen();
  const long touched = std::lround(percentOf(p, state) / 100.0 * kTouchKeys) - 1;
  for (int key = 0; key < kTouchKeys; ++key) {
    const bool on = key == touched;
    g.setBrush(on ? colors.line : colors.fill);
    g.drawRoundedRect(touchArea(key), 0.5, 0.5);
    if (on) g.setPen(colors.fill);
    drawText(g, QByteArray::number(key).constData(), touchArea(key).center(), state.rotation, 11);
    g.setPen(pen);
  }
}
std::optional<Choice> touchAt(QPointF at) {
  for (int key = 0; key < kTouchKeys; ++key)
    if (touchArea(key).contains(at)) return Choice{touchNumber(key), 0, true};
  return std::nullopt;
}

template <const Module &M> void icon(QPainter &g, const SymbolColors &colors) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-2, -2.2, 5, 4.4), 0.4, 0.4);
  const int wires = std::min(M.leftRows(), 4);
  for (int i = 0; i < wires; ++i) line(g, -2.9, i * 1.1 - 0.55 * (wires - 1), -2, i * 1.1 - 0.55 * (wires - 1));
  drawText(g, M.sign, {0.5, 0}, 0, std::string_view(M.sign).size() > 5 ? 11 : 14);
}

template <const Module &M> Symbol symbol(const char *group, const char *type, const char *name, const char *keywords) {
  return {type, name, group, keywords, false, pins<M>, body<M>, draw<M>, icon<M>, M.sliders > 0 ? numberAt<M> : nullptr};
}

} // namespace

void addModuleSymbols(std::vector<Symbol> &all) {
  const auto append = [&all](std::initializer_list<Symbol> some) { all.insert(all.end(), some); };

  static const char *const power = QT_TRANSLATE_NOOP("Symbols", "Batteries and power");
  append({
      symbol<kLipo>(power, "lipo", QT_TRANSLATE_NOOP("Symbols", "Lithium battery"), "analog iot power battery li-ion lipo 18650 cell"),
      symbol<kMax17048>(power, "max17048", QT_TRANSLATE_NOOP("Symbols", "MAX17048 battery gauge"), "analog iot power fuel gauge i2c percent"),
      symbol<kTp4056>(power, "tp4056", QT_TRANSLATE_NOOP("Symbols", "TP4056 battery charger"), "analog iot power charger lithium usb"),
      symbol<kSolarCell>(power, "solar", QT_TRANSLATE_NOOP("Symbols", "Solar cell"), "analog iot power photovoltaic panel sun"),
      symbol<kLm2596>(power, "lm2596", QT_TRANSLATE_NOOP("Symbols", "LM2596 step-down converter"), "analog iot power buck regulator switching"),
      symbol<kMt3608>(power, "mt3608", QT_TRANSLATE_NOOP("Symbols", "MT3608 step-up converter"), "analog iot power boost regulator switching"),
      symbol<kPolyfuse>(power, "polyfuse", QT_TRANSLATE_NOOP("Symbols", "Fuse that recovers (PTC)"), "analog power protection polyfuse resettable"),
      symbol<kTvsDiode>(power, "tvs", QT_TRANSLATE_NOOP("Symbols", "TVS surge suppressor"), "analog power protection transient overvoltage diode"),
      symbol<kSupervisorChip>(power, "supervisor", QT_TRANSLATE_NOOP("Symbols", "Voltage supervisor"), "analog power protection reset brownout monitor"),
  });

  static const char *const air = QT_TRANSLATE_NOOP("Symbols", "Climate and air sensors");
  append({
      symbol<kDht11>(air, "dht11", QT_TRANSLATE_NOOP("Symbols", "DHT11 temperature and humidity"), "analog iot sensor module one wire weather"),
      symbol<kDht22>(air, "dht22", QT_TRANSLATE_NOOP("Symbols", "DHT22 temperature and humidity"), "analog iot sensor module one wire weather am2302"),
      symbol<kDs18b20>(air, "ds18b20", QT_TRANSLATE_NOOP("Symbols", "DS18B20 temperature"), "analog iot sensor 1-wire onewire dallas probe water"),
      symbol<kMax6675>(air, "max6675", QT_TRANSLATE_NOOP("Symbols", "MAX6675 thermocouple"), "analog iot sensor module spi temperature hot oven furnace type k"),
      symbol<kSht31>(air, "sht31", QT_TRANSLATE_NOOP("Symbols", "SHT31 temperature and humidity"), "analog iot sensor module i2c weather sht30"),
      symbol<kAht20>(air, "aht20", QT_TRANSLATE_NOOP("Symbols", "AHT20 temperature and humidity"), "analog iot sensor module i2c weather aht10"),
      symbol<kBmp280>(air, "bmp280", QT_TRANSLATE_NOOP("Symbols", "BMP280 temperature, pressure"), "analog iot sensor module i2c weather bosch altitude"),
      symbol<kBme280>(air, "bme280", QT_TRANSLATE_NOOP("Symbols", "BME280 temperature, humidity, pressure"), "analog iot sensor module i2c weather bosch"),
      symbol<kBme680>(air, "bme680", QT_TRANSLATE_NOOP("Symbols", "BME680 climate and gas"), "analog iot sensor module i2c weather bosch temperature humidity pressure air quality"),
      symbol<kSgp30>(air, "sgp30", QT_TRANSLATE_NOOP("Symbols", "SGP30 gases"), "analog iot sensor module i2c air quality tvoc eco2 co2"),
      symbol<kCcs811>(air, "ccs811", QT_TRANSLATE_NOOP("Symbols", "CCS811 gases"), "analog iot sensor module i2c air quality tvoc eco2 co2"),
      symbol<kScd41>(air, "scd41", QT_TRANSLATE_NOOP("Symbols", "SCD41 carbon dioxide"), "analog iot sensor module i2c air quality co2 scd40 temperature humidity"),
      symbol<kMhz19>(air, "mhz19", QT_TRANSLATE_NOOP("Symbols", "MH-Z19B carbon dioxide"), "analog iot sensor module uart serial air quality co2 pwm"),
      symbol<kPms5003>(air, "pms5003", QT_TRANSLATE_NOOP("Symbols", "PMS5003 dust"), "analog iot sensor module uart serial air quality pm2.5 pm10 particles smoke"),
  });

  static const char *const light = QT_TRANSLATE_NOOP("Symbols", "Light, colour and gestures");
  append({
      symbol<kApds9960>(light, "apds9960", QT_TRANSLATE_NOOP("Symbols", "APDS-9960 gestures"), "analog iot sensor module i2c hand proximity distance colour color light"),
      symbol<kBh1750>(light, "bh1750", QT_TRANSLATE_NOOP("Symbols", "BH1750 light"), "analog iot sensor module i2c lux brightness"),
      symbol<kVeml7700>(light, "veml7700", QT_TRANSLATE_NOOP("Symbols", "VEML7700 light"), "analog iot sensor module i2c lux brightness"),
      symbol<kTsl2561>(light, "tsl2561", QT_TRANSLATE_NOOP("Symbols", "TSL2561 light"), "analog iot sensor module i2c lux brightness infrared"),
      symbol<kTcs34725>(light, "tcs34725", QT_TRANSLATE_NOOP("Symbols", "TCS34725 colour"), "analog iot sensor module i2c color rgb red green blue"),
  });

  static const char *const motion = QT_TRANSLATE_NOOP("Symbols", "Distance, position and motion");
  append({
      symbol<kUltrasonic>(motion, "hcsr04", QT_TRANSLATE_NOOP("Symbols", "HC-SR04 distance"), "analog iot sensor module ultrasonic sound echo robot level"),
      symbol<kVl53l0x>(motion, "vl53l0x", QT_TRANSLATE_NOOP("Symbols", "VL53L0X distance, laser"), "analog iot sensor module i2c tof time of flight millimetre robot"),
      symbol<kSharp>(motion, "sharpir", QT_TRANSLATE_NOOP("Symbols", "GP2Y0A21 distance, infrared"), "analog iot sensor module sharp voltage robot"),
      symbol<kMpu6050>(motion, "mpu6050", QT_TRANSLATE_NOOP("Symbols", "MPU6050 motion"), "analog iot sensor module i2c acceleration gyroscope tilt imu gy-521"),
      symbol<kAdxl345>(motion, "adxl345", QT_TRANSLATE_NOOP("Symbols", "ADXL345 acceleration"), "analog iot sensor module i2c tilt gravity accelerometer gy-291"),
      symbol<kBno055>(motion, "bno055", QT_TRANSLATE_NOOP("Symbols", "BNO055 position in space"), "analog iot sensor module i2c orientation euler angle imu compass quaternion"),
      symbol<kHmc5883l>(motion, "hmc5883l", QT_TRANSLATE_NOOP("Symbols", "HMC5883L compass"), "analog iot sensor module i2c magnetometer north heading gy-271"),
  });

  static const char *const counts = QT_TRANSLATE_NOOP("Symbols", "Weight, turning, flow, wind, rain");
  append({
      loadCellSymbol(counts),
      symbol<kHx711>(counts, "hx711", QT_TRANSLATE_NOOP("Symbols", "HX711 for a load cell"), "analog iot module scale weight kg gram adc 24 bit amplifier"),
      encoderSymbol(counts),
      symbol<kFlow>(counts, "flowsensor", QT_TRANSLATE_NOOP("Symbols", "YF-S201 water flow"), "analog iot sensor pulses litre liter pipe pump hall"),
      anemometerSymbol(counts),
      rainGaugeSymbol(counts),
  });

  static const char *const kept = QT_TRANSLATE_NOOP("Symbols", "Clocks and memory");
  append({
      symbol<kDs1307>(kept, "ds1307", QT_TRANSLATE_NOOP("Symbols", "DS1307 clock"), "analog iot module i2c rtc real time date calendar battery"),
      symbol<kDs3231>(kept, "ds3231", QT_TRANSLATE_NOOP("Symbols", "DS3231 clock with alarms"), "analog iot module i2c rtc real time date calendar battery alarm temperature zs-042"),
      symbol<kAt24c32>(kept, "at24c32", QT_TRANSLATE_NOOP("Symbols", "AT24C32 memory"), "analog iot chip i2c eeprom storage 24c32"),
      symbol<kSdCard>(kept, "sdcard", QT_TRANSLATE_NOOP("Symbols", "SD card"), "analog iot module spi microsd storage files data logger log"),
      symbol<kW25q80>(kept, "w25q80", QT_TRANSLATE_NOOP("Symbols", "W25Q80 flash memory"), "analog iot chip spi storage winbond w25q"),
  });

  static const char *const more = QT_TRANSLATE_NOOP("Symbols", "Converters, meters, more pins");
  append({
      symbol<kAds1115>(more, "ads1115", QT_TRANSLATE_NOOP("Symbols", "ADS1115 voltage inputs"), "analog iot module i2c adc converter analog 16 bit"),
      symbol<kSx1276>(more, "sx1276", QT_TRANSLATE_NOOP("Symbols", "SX1276 LoRa radio"), "analog iot module spi radio lora wireless ra-02 rfm95"),
      symbol<kSx1262>(more, "sx1262", QT_TRANSLATE_NOOP("Symbols", "SX1262 LoRa radio"), "analog iot module spi radio lora wireless sx126x heltec"),
      symbol<kMfrc522>(more, "mfrc522", QT_TRANSLATE_NOOP("Symbols", "MFRC522 RFID reader"), "analog iot module spi card tag nfc rc522"),
      symbol<kNeo6m>(more, "neo6m", QT_TRANSLATE_NOOP("Symbols", "NEO-6M GPS receiver"), "analog iot module uart serial gnss position satellite location"),
      symbol<kIrReceiver>(more, "irreceiver", QT_TRANSLATE_NOOP("Symbols", "Infrared receiver and remote"), "analog iot sensor ir remote control vs1838b nec"),
      symbol<kMax485>(more, "max485", QT_TRANSLATE_NOOP("Symbols", "MAX485 driver for RS-485"), "analog iot module uart serial rs485 modbus differential"),
      symbol<kModbusSensor>(more, "modbussensor", QT_TRANSLATE_NOOP("Symbols", "Temperature sensor with Modbus"), "analog iot sensor rs485 rtu industrial humidity"),
      symbol<kMcp2515>(more, "mcp2515", QT_TRANSLATE_NOOP("Symbols", "MCP2515 CAN controller"), "analog iot module spi can bus car tja1050"),
      symbol<kW5500>(more, "w5500", QT_TRANSLATE_NOOP("Symbols", "W5500 Ethernet"), "analog iot module spi network cable lan wired"),
      symbol<kSn65hvd230>(more, "sn65hvd230", QT_TRANSLATE_NOOP("Symbols", "SN65HVD230 CAN transceiver"), "analog iot module can bus twai car"),
      symbol<kMcp3008>(more, "mcp3008", QT_TRANSLATE_NOOP("Symbols", "MCP3008 voltage inputs"), "analog iot chip spi adc converter analog 10 bit"),
      symbol<kMcp4725>(more, "mcp4725", QT_TRANSLATE_NOOP("Symbols", "MCP4725 voltage output"), "analog iot module i2c dac converter analog 12 bit"),
      symbol<kIna219>(more, "ina219", QT_TRANSLATE_NOOP("Symbols", "INA219 current and voltage"), "analog iot sensor module i2c power battery"),
      symbol<kIna226>(more, "ina226", QT_TRANSLATE_NOOP("Symbols", "INA226 current and voltage"), "analog iot sensor module i2c power battery"),
      symbol<kAcs712>(more, "acs712", QT_TRANSLATE_NOOP("Symbols", "ACS712 current"), "analog iot sensor module hall ampere power"),
      symbol<kPcf8574>(more, "pcf8574", QT_TRANSLATE_NOOP("Symbols", "PCF8574 eight pins"), "analog iot chip i2c expander gpio inputs outputs"),
      symbol<kMcp23017>(more, "mcp23017", QT_TRANSLATE_NOOP("Symbols", "MCP23017 sixteen pins"), "analog iot chip i2c expander gpio inputs outputs"),
      symbol<kPca9685>(more, "pca9685", QT_TRANSLATE_NOOP("Symbols", "PCA9685 sixteen servos"), "analog iot chip i2c pwm servo motor driver led outputs robot arm"),
      symbol<kTca9548a>(more, "tca9548a", QT_TRANSLATE_NOOP("Symbols", "TCA9548A bus switch"), "analog iot chip i2c multiplexer same address"),
      {"mpr121", QT_TRANSLATE_NOOP("Symbols", "MPR121 touch keys"), more, "analog iot sensor module i2c capacitive finger keyboard", false, pins<kMpr121>, body<kMpr121>, drawTouchKeys, icon<kMpr121>, touchAt},
  });
}

} // namespace app
