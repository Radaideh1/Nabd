// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "devices/device.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace devices {

std::unique_ptr<Device> makeSx1276(std::uint64_t);
std::unique_ptr<Device> makeSx1262(std::uint64_t);
std::unique_ptr<Device> makeMax485(std::uint64_t);
std::unique_ptr<Device> makeModbusSensor(std::uint64_t);
std::unique_ptr<Device> makeMcp2515(std::uint64_t);
std::unique_ptr<Device> makeW5500(std::uint64_t);
std::unique_ptr<Device> makeSn65hvd230(std::uint64_t);
std::unique_ptr<Device> makeMfrc522(std::uint64_t);
std::unique_ptr<Device> makeNeo6m(std::uint64_t);
std::unique_ptr<Device> makeIrReceiver(std::uint64_t);
std::unique_ptr<Device> makeBme280(std::uint64_t);
std::unique_ptr<Device> makeBmp280(std::uint64_t);
std::unique_ptr<Device> makeSht31(std::uint64_t);
std::unique_ptr<Device> makeAht20(std::uint64_t);
std::unique_ptr<Device> makeBh1750(std::uint64_t);
std::unique_ptr<Device> makeMpu6050(std::uint64_t);
std::unique_ptr<Device> makeAds1115(std::uint64_t);
std::unique_ptr<Device> makeIna219(std::uint64_t);
std::unique_ptr<Device> makeMax17048(std::uint64_t);
std::unique_ptr<Device> makeIna226(std::uint64_t);
std::unique_ptr<Device> makeBme680(std::uint64_t);
std::unique_ptr<Device> makeSgp30(std::uint64_t);
std::unique_ptr<Device> makeCcs811(std::uint64_t);
std::unique_ptr<Device> makeScd41(std::uint64_t);
std::unique_ptr<Device> makeMhz19(std::uint64_t);
std::unique_ptr<Device> makePms5003(std::uint64_t);
std::unique_ptr<Device> makeVeml7700(std::uint64_t);
std::unique_ptr<Device> makeTsl2561(std::uint64_t);
std::unique_ptr<Device> makeTcs34725(std::uint64_t);
std::unique_ptr<Device> makeApds9960(std::uint64_t);
std::unique_ptr<Device> makeMcp3008(std::uint64_t);
std::unique_ptr<Device> makeMax6675(std::uint64_t);
std::unique_ptr<Device> makeMcp4725(std::uint64_t);
std::unique_ptr<Device> makePcf8574(std::uint64_t);
std::unique_ptr<Device> makeMcp23017(std::uint64_t);
std::unique_ptr<Device> makeTca9548a(std::uint64_t);
std::unique_ptr<Device> makeMpr121(std::uint64_t);
std::unique_ptr<Device> makeDht11(std::uint64_t);
std::unique_ptr<Device> makeDht22(std::uint64_t);
std::unique_ptr<Device> makeDs18b20(std::uint64_t);
std::unique_ptr<Device> makeUltrasonic(std::uint64_t);
std::unique_ptr<Device> makeVl53l0x(std::uint64_t);
std::unique_ptr<Device> makeAdxl345(std::uint64_t);
std::unique_ptr<Device> makeBno055(std::uint64_t);
std::unique_ptr<Device> makeHmc5883l(std::uint64_t);
std::unique_ptr<Device> makeHx711(std::uint64_t);
std::unique_ptr<Device> makeEncoder(std::uint64_t);
std::unique_ptr<Device> makeFlow(std::uint64_t);
std::unique_ptr<Device> makeAnemometer(std::uint64_t);
std::unique_ptr<Device> makeRainGauge(std::uint64_t);
std::unique_ptr<Device> makeDs1307(std::uint64_t);
std::unique_ptr<Device> makeDs3231(std::uint64_t);
std::unique_ptr<Device> makeAt24c32(std::uint64_t);
std::unique_ptr<Device> makeSdCard(std::uint64_t);
std::unique_ptr<Device> makeW25q80(std::uint64_t);
std::unique_ptr<Device> makeSsd1306(std::uint64_t);
std::unique_ptr<Device> makeLcd1602(std::uint64_t);
std::unique_ptr<Device> makeLcd2004(std::uint64_t);
std::unique_ptr<Device> makeWired1602(std::uint64_t);
std::unique_ptr<Device> makeWired2004(std::uint64_t);
std::unique_ptr<Device> makeSh1106(std::uint64_t);
std::unique_ptr<Device> makeSt7735(std::uint64_t);
std::unique_ptr<Device> makeSt7789(std::uint64_t);
std::unique_ptr<Device> makeIli9341(std::uint64_t);
std::unique_ptr<Device> makeTm1637(std::uint64_t);
std::unique_ptr<Device> makeMatrix(std::uint64_t);
std::unique_ptr<Device> makeFourMatrices(std::uint64_t);
std::unique_ptr<Device> makeEightDigits(std::uint64_t);
std::unique_ptr<Device> makeStrip(std::uint64_t);
std::unique_ptr<Device> makeRing(std::uint64_t);
std::unique_ptr<Device> makeSg90(std::uint64_t);
std::unique_ptr<Device> makeMg996r(std::uint64_t);
std::unique_ptr<Device> makeEndless(std::uint64_t);
std::unique_ptr<Device> makeBrushless(std::uint64_t);
std::unique_ptr<Device> makePca9685(std::uint64_t);
std::unique_ptr<Device> makeGeared(std::uint64_t);
std::unique_ptr<Device> makeBipolar(std::uint64_t);
std::unique_ptr<Device> makeL298n(std::uint64_t);
std::unique_ptr<Device> makeL293d(std::uint64_t);
std::unique_ptr<Device> makeTb6612(std::uint64_t);
std::unique_ptr<Device> makeDrv8833(std::uint64_t);
std::unique_ptr<Device> makeA4988(std::uint64_t);
std::unique_ptr<Device> makeDrv8825(std::uint64_t);

using Vector = std::array<double, 3>; // x, y and z

// The number for which a function that always rises comes closest to a value.
template <typename Function> std::int32_t inverse(double wanted, std::int32_t low, std::int32_t high, Function of) {
  while (low < high) {
    const std::int32_t middle = low + (high - low) / 2;
    if (of(middle) < wanted) low = middle + 1;
    else high = middle;
  }
  return low > 0 && std::abs(of(low - 1) - wanted) < std::abs(of(low) - wanted) ? low - 1 : low;
}
// The nearest number that fits.
inline std::int32_t rounded(double v, double low, double high) { return static_cast<std::int32_t>(std::lround(std::clamp(v, low, high))); }
inline std::uint8_t byteOf(std::int32_t v, int shift) { return static_cast<std::uint8_t>(static_cast<std::uint32_t>(v) >> shift & 0xFF); }
inline double voltsAt(const World &w, std::size_t pin) { return pin < w.volts.size() ? w.volts[pin].value_or(0) : 0; }
// With which the sensors of Sensirion and some others check a message.
inline std::uint8_t checksum(std::span<const std::uint8_t> bytes) {
  std::uint8_t crc = 0xFF;
  for (const std::uint8_t b : bytes) {
    crc = static_cast<std::uint8_t>(crc ^ b);
    for (int i = 0; i < 8; ++i) crc = static_cast<std::uint8_t>((crc & 0x80) != 0 ? crc << 1 ^ 0x31 : crc << 1);
  }
  return crc;
}
// Which of several addresses is chosen: its number is the first parameter.
inline int choice(const World &w, int count) { return w.values.empty() ? 0 : rounded(w.values[0], 0, count - 1); }

} // namespace devices
