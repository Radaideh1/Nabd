// SPDX-License-Identifier: GPL-3.0-or-later
#include "devices/files.h"

#include <algorithm>
#include <utility>

namespace devices {
namespace {

constexpr std::size_t kHead = 7; // kind, length of the name (2), length of the data (4)

const Files::Entry kRoot{true};

// "/a/b/" is "/a/b", and "a" is no name.
std::string tidy(std::string_view name) {
  while (name.size() > 1 && name.back() == '/') name.remove_suffix(1);
  return std::string(name);
}
bool isGood(std::string_view name) {
  if (name.size() < 2 || name.size() > Files::kLongestName || name[0] != '/' || name.find("//") != std::string_view::npos) return false;
  return std::all_of(name.begin(), name.end(), [](char c) { return static_cast<unsigned char>(c) >= ' ' && std::string_view("\\:*?\"<>|\x7F").find(c) == std::string_view::npos; });
}
std::string folderOf(const std::string &name) {
  const std::size_t end = name.rfind('/');
  return end == 0 ? "/" : name.substr(0, end);
}
char small(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
bool isSame(std::string_view a, std::string_view b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) { return small(x) == small(y); });
}

} // namespace

bool Files::Less::operator()(const std::string &a, const std::string &b) const {
  return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) { return static_cast<unsigned char>(small(x)) < static_cast<unsigned char>(small(y)); });
}

std::size_t Files::used() const {
  std::size_t all = 0;
  for (const auto &[name, entry] : all_) all += kHead + name.size() + entry.data.size();
  return all;
}

const Files::Entry *Files::find(std::string_view name) const {
  const std::string full = tidy(name);
  if (full == "/") return &kRoot;
  const auto it = all_.find(full);
  return it == all_.end() ? nullptr : &it->second;
}

Files::Result Files::mayBegin(const std::string &name) const {
  if (!isGood(name)) return Result::BadName;
  const Entry *folder = find(folderOf(name));
  if (!folder || !folder->isFolder) return Result::Missing;
  return Result::Done;
}

Files::Result Files::write(std::string_view name, std::size_t at, std::span<const std::uint8_t> data) {
  const auto it = all_.find(tidy(name));
  if (it == all_.end()) return Result::Missing;
  if (it->second.isFolder) return Result::WrongKind;
  std::vector<std::uint8_t> &old = it->second.data;
  at = std::min(at, old.size());
  const std::size_t end = at + data.size();
  if (end > old.size()) {
    if (used() + end - old.size() > kCapacity) return Result::Full;
    old.resize(end);
  }
  std::copy(data.begin(), data.end(), old.begin() + static_cast<std::ptrdiff_t>(at));
  return Result::Done;
}

Files::Result Files::create(std::string_view name) {
  const std::string full = tidy(name);
  if (const auto it = all_.find(full); it != all_.end()) {
    if (it->second.isFolder) return Result::WrongKind;
    it->second.data.clear();
    return Result::Done;
  }
  if (const Result r = mayBegin(full); r != Result::Done) return r;
  if (used() + kHead + full.size() > kCapacity) return Result::Full;
  all_[full] = {};
  return Result::Done;
}

Files::Result Files::makeFolder(std::string_view name) {
  const std::string full = tidy(name);
  if (find(full)) return Result::Exists;
  if (const Result r = mayBegin(full); r != Result::Done) return r;
  if (used() + kHead + full.size() > kCapacity) return Result::Full;
  all_[full] = {true};
  return Result::Done;
}

Files::Result Files::remove(std::string_view name, bool folder) {
  const auto it = all_.find(tidy(name));
  if (it == all_.end()) return Result::Missing;
  if (it->second.isFolder != folder) return Result::WrongKind;
  if (folder && !in(name).empty()) return Result::NotEmpty;
  all_.erase(it);
  return Result::Done;
}

Files::Result Files::rename(std::string_view from, std::string_view to) {
  const std::string old = tidy(from), next = tidy(to);
  const auto it = all_.find(old);
  if (it == all_.end()) return Result::Missing;
  if (find(next) && !isSame(old, next)) return Result::Exists;
  if (const Result r = mayBegin(next); r != Result::Done) return r;
  const std::string inside = old + "/";
  const auto isIn = [&inside](std::string_view name) { return name.size() > inside.size() && isSame(name.substr(0, inside.size()), inside); };
  if (isIn(next)) return Result::BadName;
  All left, moved;
  for (const auto &[name, entry] : all_) {
    const bool moves = isSame(name, old) || isIn(name);
    const std::string now = moves ? next + name.substr(old.size()) : name;
    if (now.size() > kLongestName) return Result::BadName;
    (moves ? moved : left)[now] = entry;
  }
  left.merge(moved);
  std::swap(all_, left);
  if (used() <= kCapacity) return Result::Done;
  std::swap(all_, left);
  return Result::Full;
}

std::vector<std::string> Files::in(std::string_view folder) const {
  const std::string full = tidy(folder);
  std::vector<std::string> names;
  for (const auto &[name, entry] : all_)
    if (isSame(folderOf(name), full)) names.push_back(name);
  return names;
}

std::vector<std::uint8_t> Files::bytes() const {
  std::vector<std::uint8_t> out;
  out.reserve(used());
  const auto put = [&out](std::size_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) out.push_back(static_cast<std::uint8_t>(v >> 8 * i & 0xFF));
  };
  for (const auto &[name, entry] : all_) {
    put(entry.isFolder ? 1 : 0, 1), put(name.size(), 2), put(entry.data.size(), 4);
    out.insert(out.end(), name.begin(), name.end());
    out.insert(out.end(), entry.data.begin(), entry.data.end());
  }
  return out;
}

Files Files::from(std::span<const std::uint8_t> in) {
  Files files;
  std::size_t at = 0;
  const auto take = [&](int bytes) {
    std::size_t v = 0;
    for (int i = 0; i < bytes; ++i) v |= static_cast<std::size_t>(in[at++]) << 8 * i;
    return v;
  };
  while (in.size() - at >= kHead) {
    const bool isFolder = take(1) != 0;
    const std::size_t length = take(2), size = take(4);
    if (length > in.size() - at || size > in.size() - at - length) break;
    const std::string name(in.begin() + static_cast<std::ptrdiff_t>(at), in.begin() + static_cast<std::ptrdiff_t>(at + length));
    at += length;
    // Folders come before what is in them, because the names are in order.
    if ((isFolder ? files.makeFolder(name) : files.create(name)) == Result::Done && !isFolder) files.write(name, 0, in.subspan(at, size));
    at += size;
  }
  return files;
}

} // namespace devices
