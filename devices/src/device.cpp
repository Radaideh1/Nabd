// SPDX-License-Identifier: GPL-3.0-or-later
#include "devices/device.h"

#include "kinds.h"

#include <algorithm>
#include <iterator>

namespace devices {
namespace {

constexpr std::uint32_t kNone = DeviceType::kNone;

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
    {"ssd1306", 3.0, 5.5, 0, 1, 3, 2, 0, makeSsd1306},
    {"lcd1602", 3.0, 5.5, 0, 1, 3, 2, 0, makeLcd1602},
    {"lcd2004", 3.0, 5.5, 0, 1, 3, 2, 0, makeLcd2004},
    {"sg90", 4.0, 6.0, 0, 1, kNone, kNone, 1 << 2, makeSg90, true},
    {"mg996r", 4.5, 7.2, 0, 1, kNone, kNone, 1 << 2, makeMg996r, true},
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
