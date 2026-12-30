// SPDX-License-Identifier: GPL-3.0-or-later
#include "devices/device.h"

#include "kinds.h"

#include <algorithm>
#include <iterator>

namespace devices {
namespace {

constexpr std::uint32_t kNone = DeviceType::kNone;

// Modules with VCC, GND, SCL and SDA first, as most of them have.
constexpr DeviceType onBus(std::string_view id, std::unique_ptr<Device> (*make)(std::uint64_t), std::uint32_t listens = 0, double lowest = 3.0) {
  return {.id = id, .lowest = lowest, .highest = 5.5, .supply = 0, .ground = 1, .sda = 3, .scl = 2, .listens = listens, .make = make};
}
// VCC, GND, DIN, CS and CLK
constexpr DeviceType onSpi(std::string_view id, std::unique_ptr<Device> (*make)(std::uint64_t)) {
  return {.id = id, .lowest = 4.0, .highest = 5.5, .supply = 0, .ground = 1, .listens = 0b11100, .make = make, .spi = {4, 2, kNone, 3}};
}
// VCC, GND, CS, RST, DC, SDA, SCK and LED
constexpr DeviceType colourful(std::string_view id, std::unique_ptr<Device> (*make)(std::uint64_t)) {
  return {.id = id, .lowest = 3.0, .highest = 5.5, .supply = 0, .ground = 1, .listens = 0b1111100, .make = make, .spi = {6, 5, kNone, 2, 0b1001}};
}
constexpr DeviceType withMemory(DeviceType type, DeviceType::Keeps keeps) {
  type.keeps = keeps;
  return type;
}
constexpr DeviceType withWays(DeviceType type, std::uint32_t first, std::uint32_t count) {
  type.ways = first, type.wayCount = count;
  return type;
}

// Contacts that something moves. They need no supply.
constexpr DeviceType contacts(std::string_view id, std::uint32_t ground, std::unique_ptr<Device> (*make)(std::uint64_t), bool turns = false) {
  return {.id = id, .lowest = 0, .highest = 0, .supply = kNone, .ground = ground, .make = make, .turns = turns};
}

constexpr DeviceType kTypes[] = {
    // id, supply, its pins, SDA and SCL, the pins that it listens to
    {"dht11", 3.0, 5.5, 0, 2, kNone, kNone, 1 << 1, makeDht11},
    {"dht22", 3.0, 5.5, 0, 2, kNone, kNone, 1 << 1, makeDht22},
    {"ds18b20", 3.0, 5.5, 0, 2, kNone, kNone, 1 << 1, makeDs18b20},
    {"hcsr04", 4.5, 5.5, 0, 3, kNone, kNone, 1 << 1, makeUltrasonic},
    {"bme280", 3.0, 5.5, 0, 1, 3, 2, 0, makeBme280},
    {"bmp280", 3.0, 5.5, 0, 1, 3, 2, 0, makeBmp280},
    {"sht31", 3.0, 5.5, 0, 1, 3, 2, 0, makeSht31},
    {"aht20", 3.0, 5.5, 0, 1, 3, 2, 0, makeAht20},
    {"bh1750", 3.0, 5.5, 0, 1, 3, 2, 0, makeBh1750},
    {"mpu6050", 3.0, 5.5, 0, 1, 3, 2, 0, makeMpu6050},
    {"ads1115", 2.0, 5.5, 0, 1, 3, 2, 0, makeAds1115},
    {"ina219", 3.0, 5.5, 0, 1, 3, 2, 0, makeIna219},
    {"max17048", 2.5, 4.5, 0, 1, 3, 2, 0, makeMax17048},
    onBus("ina226", makeIna226),
    onBus("bme680", makeBme680),
    onBus("sgp30", makeSgp30),
    onBus("ccs811", makeCcs811, 1 << 4),
    onBus("scd41", makeScd41),
    onBus("veml7700", makeVeml7700),
    onBus("tsl2561", makeTsl2561),
    onBus("tcs34725", makeTcs34725),
    onBus("apds9960", makeApds9960),
    onBus("mpr121", makeMpr121),
    onBus("vl53l0x", makeVl53l0x, 1 << 4, 2.6),
    onBus("adxl345", makeAdxl345),
    onBus("bno055", makeBno055),
    onBus("hmc5883l", makeHmc5883l),
    onBus("mcp4725", makeMcp4725, 0, 2.7),
    onBus("pcf8574", makePcf8574, 0xFF << 5, 2.5),
    onBus("mcp23017", makeMcp23017, 0xFFFF << 7 | 1 << 4, 1.8),
    onBus("pca9685", makePca9685, 1 << 4, 2.3),
    withWays(onBus("tca9548a", makeTca9548a, 1 << 4, 1.65), 5, 8),
    withMemory(onBus("ds1307", makeDs1307, 0, 4.5), DeviceType::Keeps::UntilReset),
    withMemory(onBus("ds3231", makeDs3231, 0, 2.3), DeviceType::Keeps::UntilReset),
    withMemory(onBus("at24c32", makeAt24c32, 0, 1.8), DeviceType::Keeps::Always),
    {.id = "sdcard", .lowest = 3.0, .highest = 5.5, .supply = 0, .ground = 1, .listens = 0b110100, .make = makeSdCard, .keeps = DeviceType::Keeps::Always, .spi = {2, 4, 3, 5}},
    {.id = "w25q80", .lowest = 2.7, .highest = 3.6, .supply = 0, .ground = 1, .listens = 0b110100, .make = makeW25q80, .keeps = DeviceType::Keeps::Always, .spi = {5, 4, 3, 2}},
    {.id = "sx1276", .lowest = 1.8, .highest = 3.6, .supply = 0, .ground = 1, .listens = 0b1110100, .make = makeSx1276, .spi = {2, 4, 3, 5}},
    {.id = "sx1262", .lowest = 1.8, .highest = 3.6, .supply = 0, .ground = 1, .listens = 0b1110100, .make = makeSx1262, .spi = {2, 4, 3, 5}},
    {.id = "mfrc522", .lowest = 2.5, .highest = 3.6, .supply = 0, .ground = 1, .listens = 0b1101100, .make = makeMfrc522, .keeps = DeviceType::Keeps::Always, .spi = {3, 5, 4, 6}},
    {.id = "neo6m", .lowest = 2.7, .highest = 5.5, .supply = 0, .ground = 1, .listens = 1 << 2, .make = makeNeo6m, .uart = {2, 3}},
    {.id = "irreceiver", .lowest = 2.7, .highest = 5.5, .supply = 0, .ground = 1, .make = makeIrReceiver},
    {.id = "max485", .lowest = 3.0, .highest = 5.5, .supply = 0, .ground = 1, .listens = 0b11100, .make = makeMax485},
    {.id = "modbussensor", .lowest = 4.5, .highest = 30, .supply = 0, .ground = 1, .make = makeModbusSensor},
    {.id = "mcp2515", .lowest = 3.0, .highest = 5.5, .supply = 0, .ground = 1, .listens = 0b110100, .make = makeMcp2515, .spi = {2, 4, 3, 5}, .bus = 7},
    {.id = "w5500", .lowest = 3.0, .highest = 5.5, .supply = 0, .ground = 1, .listens = 0b110100, .make = makeW5500, .spi = {2, 4, 3, 5}},
    {.id = "sn65hvd230", .lowest = 3.0, .highest = 3.6, .supply = 0, .ground = 1, .listens = 0b100, .make = makeSn65hvd230, .uart = {2, 3}, .bus = 4},
    {.id = "hx711", .lowest = 2.6, .highest = 5.5, .supply = 0, .ground = 1, .listens = 1 << 3, .make = makeHx711},
    {.id = "flowsensor", .lowest = 4.5, .highest = 18, .supply = 0, .ground = 2, .make = makeFlow},
    contacts("encoder", 4, makeEncoder, true),
    contacts("anemometer", 1, makeAnemometer),
    contacts("raingauge", 1, makeRainGauge),
    {.id = "mhz19", .lowest = 4.5, .highest = 5.5, .supply = 0, .ground = 1, .listens = 1 << 2, .make = makeMhz19, .uart = {2, 3}},
    {.id = "pms5003", .lowest = 4.5, .highest = 5.5, .supply = 0, .ground = 1, .listens = 0b101100, .make = makePms5003, .uart = {3, 4}},
    {.id = "mcp3008", .lowest = 2.7, .highest = 5.5, .supply = 8, .ground = 15, .listens = 0b1101 << 11, .make = makeMcp3008, .spi = {11, 13, 12, 14}},
    {.id = "max6675", .lowest = 3.0, .highest = 5.5, .supply = 1, .ground = 0, .listens = 0b1100, .make = makeMax6675, .spi = {2, kNone, 4, 3, 0b0011}},
    {"ssd1306", 3.0, 5.5, 0, 1, 3, 2, 0, makeSsd1306},
    {"sh1106", 3.0, 5.5, 0, 1, 3, 2, 0, makeSh1106},
    colourful("st7735", makeSt7735),
    colourful("st7789", makeSt7789),
    colourful("ili9341", makeIli9341),
    {"lcd1602", 3.0, 5.5, 0, 1, 3, 2, 0, makeLcd1602},
    {"lcd2004", 3.0, 5.5, 0, 1, 3, 2, 0, makeLcd2004},
    {.id = "lcd1602p", .lowest = 3.0, .highest = 5.5, .supply = 1, .ground = 0, .listens = 0x3FF8, .make = makeWired1602},
    {.id = "lcd2004p", .lowest = 3.0, .highest = 5.5, .supply = 1, .ground = 0, .listens = 0x3FF8, .make = makeWired2004},
    {.id = "tm1637", .lowest = 3.0, .highest = 5.5, .supply = 2, .ground = 3, .listens = 0b11, .make = makeTm1637},
    onSpi("max7219", makeMatrix),
    onSpi("max7219x4", makeFourMatrices),
    onSpi("max7219digits", makeEightDigits),
    {.id = "ws2812strip", .lowest = 3.0, .highest = 5.5, .supply = 0, .ground = 1, .listens = 0b100, .make = makeStrip, .lights = {2, 3}},
    {.id = "ws2812ring", .lowest = 3.0, .highest = 5.5, .supply = 0, .ground = 1, .listens = 0b100, .make = makeRing, .lights = {2, 3}},
    {"sg90", 4.0, 6.0, 0, 1, kNone, kNone, 1 << 2, makeSg90, true},
    {"mg996r", 4.5, 7.2, 0, 1, kNone, kNone, 1 << 2, makeMg996r, true},
    {"fs90r", 4.0, 6.5, 0, 1, kNone, kNone, 1 << 2, makeEndless},
    {"bldc", 6, 13, 0, 1, kNone, kNone, 1 << 2, makeBrushless},
    {"byj48", 0, 0, kNone, 4, kNone, kNone, 0, makeGeared, true},
    {"nema17", 0, 0, kNone, 0, kNone, kNone, 0, makeBipolar, true},
    {"l298n", 4.5, 35, 0, 1, kNone, kNone, 0x1F8, makeL298n},
    {"l293d", 4.5, 7, 15, 3, kNone, kNone, 0x4343, makeL293d},
    {"tb6612", 2.5, 13.5, 0, 2, kNone, kNone, 0x3F8, makeTb6612},
    {"drv8833", 2.7, 10.8, 0, 1, kNone, kNone, 0x7C, makeDrv8833},
    {"a4988", 8, 35, 8, 9, kNone, kNone, 0xFF, makeA4988},
    {"drv8825", 8.2, 45, 8, 9, kNone, kNone, 0xFF, makeDrv8825},
};

} // namespace

std::span<const DeviceType> deviceTypes() { return kTypes; }

const DeviceType *findDeviceType(std::string_view id) {
  const auto it = std::find_if(std::begin(kTypes), std::end(kTypes), [id](const DeviceType &t) { return t.id == id; });
  return it == std::end(kTypes) ? nullptr : &*it;
}

} // namespace devices
