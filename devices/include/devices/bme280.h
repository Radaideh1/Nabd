// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

// The equations of the data sheet of Bosch, which turn the numbers of a BME280 or
// BMP280 into values, for one sensor with typical calibration numbers.
namespace devices::bme280 {

double fine(double raw); // of the temperature: the other two need it
double celsius(double raw);
double pascal(double raw, double fine);
double humidity(double raw, double fine); // percent

// The numbers that such a sensor gives for these values.
std::int32_t rawTemperature(double celsius);
std::int32_t rawPressure(double pascal, double fine);
std::int32_t rawHumidity(double percent, double fine);

} // namespace devices::bme280
