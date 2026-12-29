// SPDX-License-Identifier: GPL-3.0-or-later
#include "mcu/flash.h"

namespace mcu {
namespace {

constexpr std::size_t kEntry = 32, kMark = 1; // the first byte, to know this kind of bytes

void put(std::vector<std::uint8_t> &to, std::size_t number, int count) {
  for (int i = 0; i < count; ++i) to.push_back(static_cast<std::uint8_t>(number >> (8 * i) & 0xFF));
}
void put(std::vector<std::uint8_t> &to, const std::string &name) {
  put(to, name.size(), 1);
  to.insert(to.end(), name.begin(), name.end());
}

struct Reader {
  std::span<const std::uint8_t> rest;
  bool good = true;
  std::span<const std::uint8_t> take(std::size_t count) {
    if (count > rest.size()) good = false;
    if (!good) return {};
    const auto part = rest.first(count);
    rest = rest.subspan(count);
    return part;
  }
  std::size_t number(std::size_t count) {
    std::size_t value = 0, place = 0;
    for (const std::uint8_t byte : take(count)) value |= static_cast<std::size_t>(byte) << (8 * place++);
    return value;
  }
  std::string name() {
    const auto letters = take(number(1));
    if (letters.empty() || letters.size() > Flash::kLongestName) good = false;
    return {letters.begin(), letters.end()};
  }
};

} // namespace

std::size_t Flash::entriesOf(const Value &value) {
  const std::size_t more = (value.bytes.size() + kEntry - 1) / kEntry;
  return value.kind == Kind::Bytes ? 2 + more : value.kind == Kind::Text ? 1 + value.bytes.size() / kEntry + 1 : 1;
}

std::size_t Flash::used() const {
  std::size_t count = spaces.size();
  for (const auto &[name, space] : spaces)
    for (const auto &[key, value] : space) count += entriesOf(value);
  return count;
}

std::vector<std::uint8_t> Flash::bytes() const {
  std::vector<std::uint8_t> all;
  if (spaces.empty()) return all;
  put(all, kMark, 1);
  for (const auto &[name, space] : spaces) {
    put(all, name);
    put(all, space.size(), 2);
    for (const auto &[key, value] : space) {
      put(all, key);
      put(all, static_cast<std::size_t>(value.kind), 1);
      put(all, value.bytes.size(), 2);
      all.insert(all.end(), value.bytes.begin(), value.bytes.end());
    }
  }
  return all;
}

Flash Flash::from(std::span<const std::uint8_t> bytes) {
  Flash flash;
  if (bytes.empty()) return flash;
  Reader reader{bytes};
  if (reader.number(1) != kMark) return {};
  while (reader.good && !reader.rest.empty()) {
    Space &space = flash.spaces[reader.name()];
    for (std::size_t count = reader.number(2); reader.good && count > 0; --count) {
      Value &value = space[reader.name()];
      const std::size_t kind = reader.number(1);
      if (kind > static_cast<std::size_t>(Kind::Bytes)) return {};
      value.kind = static_cast<Kind>(kind);
      const auto content = reader.take(reader.number(2));
      value.bytes.assign(content.begin(), content.end());
    }
  }
  return reader.good && flash.used() <= kEntries ? flash : Flash{};
}

} // namespace mcu
