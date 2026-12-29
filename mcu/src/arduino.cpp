// SPDX-License-Identifier: GPL-3.0-or-later
#include "arduino.h"

#include "arduino_sources.h" // made by the build, see mcu/CMakeLists.txt

#include <algorithm>
#include <iterator>

namespace mcu {

std::optional<std::string_view> arduinoSource(std::string_view header) {
  const auto it = std::find_if(std::begin(kArduinoSources), std::end(kArduinoSources), [header](const auto &s) { return s.name == header; });
  return it == std::end(kArduinoSources) ? std::nullopt : std::optional(it->text);
}

std::string_view headerOf(std::string_view name) {
  if (name == "Wire") return "Wire.h";
  if (name == "SPI") return "SPI.h";
  if (name == "WiFi") return "WiFi.h";
  for (const auto &source : kArduinoSources) {
    constexpr std::string_view kClass = "\nclass ";
    for (std::size_t at = source.text.find(kClass); at != std::string_view::npos; at = source.text.find(kClass, at + 1)) {
      const std::string_view rest = source.text.substr(at + kClass.size());
      if (rest.starts_with(name) && (rest.substr(name.size()).starts_with(" {") || rest.substr(name.size()).starts_with(" : "))) return source.name;
    }
  }
  return {};
}

} // namespace mcu
