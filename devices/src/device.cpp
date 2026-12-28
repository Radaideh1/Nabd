// SPDX-License-Identifier: GPL-3.0-or-later
#include "devices/device.h"

#include "kinds.h"

#include <algorithm>
#include <iterator>

namespace devices {
namespace {

constexpr std::uint32_t kNone = DeviceType::kNone;

constexpr DeviceType kTypes[] = {
    // id, supply, its pins, SDA and SCL, the pin that it listens to
    {"dht11", 3.0, 5.5, 0, 2, kNone, kNone, 1, makeDht11},
    {"dht22", 3.0, 5.5, 0, 2, kNone, kNone, 1, makeDht22},
    {"ds18b20", 3.0, 5.5, 0, 2, kNone, kNone, 1, makeDs18b20},
    {"hcsr04", 4.5, 5.5, 0, 3, kNone, kNone, 1, makeUltrasonic},
    {"bme280", 3.0, 5.5, 0, 1, 3, 2, kNone, makeBme280},
    {"bmp280", 3.0, 5.5, 0, 1, 3, 2, kNone, makeBmp280},
    {"sht31", 3.0, 5.5, 0, 1, 3, 2, kNone, makeSht31},
    {"aht20", 3.0, 5.5, 0, 1, 3, 2, kNone, makeAht20},
    {"bh1750", 3.0, 5.5, 0, 1, 3, 2, kNone, makeBh1750},
    {"mpu6050", 3.0, 5.5, 0, 1, 3, 2, kNone, makeMpu6050},
    {"ads1115", 2.0, 5.5, 0, 1, 3, 2, kNone, makeAds1115},
    {"ina219", 3.0, 5.5, 0, 1, 3, 2, kNone, makeIna219},
    {"ssd1306", 3.0, 5.5, 0, 1, 3, 2, kNone, makeSsd1306},
    {"lcd1602", 3.0, 5.5, 0, 1, 3, 2, kNone, makeLcd1602},
    {"lcd2004", 3.0, 5.5, 0, 1, 3, 2, kNone, makeLcd2004},
};

} // namespace

std::span<const DeviceType> deviceTypes() { return kTypes; }

const DeviceType *findDeviceType(std::string_view id) {
  const auto it = std::find_if(std::begin(kTypes), std::end(kTypes), [id](const DeviceType &t) { return t.id == id; });
  return it == std::end(kTypes) ? nullptr : &*it;
}

} // namespace devices
