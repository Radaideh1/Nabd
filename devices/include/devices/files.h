// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace devices {

// The files on an SD card. Names are complete ("/data/log.txt") and, as on every card
// of this kind, "/LOG.TXT" is the same file as "/log.txt".
class Files {
public:
  struct Entry {
    bool isFolder = false;
    std::vector<std::uint8_t> data = {};
    bool operator==(const Entry &) const = default;
  };
  struct Less {
    bool operator()(const std::string &a, const std::string &b) const;
  };
  using All = std::map<std::string, Entry, Less>;
  static constexpr std::size_t kCapacity = 1024 * 1024; // with the names
  static constexpr std::size_t kLongestName = 255;

  enum class Result : std::uint8_t { Done, Missing, Full, Exists, WrongKind, BadName, NotEmpty };

  const All &all() const { return all_; }
  std::size_t used() const;
  const Entry *find(std::string_view name) const; // null if there is none; "/" is a folder
  // At `at` or, if that is behind the end, at the end. Makes no new file.
  Result write(std::string_view name, std::size_t at, std::span<const std::uint8_t> data);
  Result create(std::string_view name); // an empty file, also instead of an old one
  Result makeFolder(std::string_view name);
  Result remove(std::string_view name, bool folder);
  Result rename(std::string_view from, std::string_view to);
  // The entries directly in a folder, by their names.
  std::vector<std::string> in(std::string_view folder) const;

  // For a project file. What is damaged is left out.
  std::vector<std::uint8_t> bytes() const;
  static Files from(std::span<const std::uint8_t> bytes);

private:
  Result mayBegin(const std::string &name) const; // its folder is there, and nothing else has the name
  All all_;
};

} // namespace devices
