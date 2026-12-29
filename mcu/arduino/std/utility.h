// SPDX-License-Identifier: GPL-3.0-or-later

template <typename A, typename B> struct std::pair {
  A first;
  B second;
  bool operator==(const std::pair<A, B> &other) const { return first == other.first && second == other.second; }
  bool operator<(const std::pair<A, B> &other) const { return first < other.first || (!(other.first < first) && second < other.second); }
};

template <typename A, typename B> std::pair<A, B> std::make_pair(A first, B second) { return {first, second}; }
