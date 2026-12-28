// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "devices/device.h"

#include <algorithm>
#include <cmath>

namespace devices {

std::unique_ptr<Device> makeBme280(std::uint64_t);
std::unique_ptr<Device> makeBmp280(std::uint64_t);
std::unique_ptr<Device> makeSht31(std::uint64_t);
std::unique_ptr<Device> makeAht20(std::uint64_t);
std::unique_ptr<Device> makeBh1750(std::uint64_t);
std::unique_ptr<Device> makeMpu6050(std::uint64_t);
std::unique_ptr<Device> makeAds1115(std::uint64_t);
std::unique_ptr<Device> makeIna219(std::uint64_t);
std::unique_ptr<Device> makeDht11(std::uint64_t);
std::unique_ptr<Device> makeDht22(std::uint64_t);
std::unique_ptr<Device> makeDs18b20(std::uint64_t);
std::unique_ptr<Device> makeUltrasonic(std::uint64_t);
std::unique_ptr<Device> makeSsd1306(std::uint64_t);
std::unique_ptr<Device> makeLcd1602(std::uint64_t);
std::unique_ptr<Device> makeLcd2004(std::uint64_t);
std::unique_ptr<Device> makeSg90(std::uint64_t);
std::unique_ptr<Device> makeMg996r(std::uint64_t);
std::unique_ptr<Device> makeGeared(std::uint64_t);
std::unique_ptr<Device> makeBipolar(std::uint64_t);
std::unique_ptr<Device> makeL298n(std::uint64_t);
std::unique_ptr<Device> makeL293d(std::uint64_t);
std::unique_ptr<Device> makeTb6612(std::uint64_t);
std::unique_ptr<Device> makeDrv8833(std::uint64_t);
std::unique_ptr<Device> makeA4988(std::uint64_t);
std::unique_ptr<Device> makeDrv8825(std::uint64_t);

// The nearest number that fits.
inline std::int32_t rounded(double v, double low, double high) { return static_cast<std::int32_t>(std::lround(std::clamp(v, low, high))); }
inline std::uint8_t byteOf(std::int32_t v, int shift) { return static_cast<std::uint8_t>(static_cast<std::uint32_t>(v) >> shift & 0xFF); }
// Which of several addresses is chosen: its number is the first parameter.
inline int choice(const World &w, int count) { return w.values.empty() ? 0 : rounded(w.values[0], 0, count - 1); }

} // namespace devices
