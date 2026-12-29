// SPDX-License-Identifier: GPL-3.0-or-later

template <typename I, typename T> T std::accumulate(I first, I last, T sum) {
  for (; first != last; ++first) sum = sum + *first;
  return sum;
}
