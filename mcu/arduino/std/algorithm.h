// SPDX-License-Identifier: GPL-3.0-or-later
// For everything between two pointers, such as begin() and end() of a vector.

template <typename T> void std::swap(T &a, T &b) {
  T kept = a;
  a = b;
  b = kept;
}

// Heap sort: no more memory, and never slow.
template <typename T, typename C> void __sink(T *all, int root, int count, C less) {
  for (;;) {
    int child = 2 * root + 1;
    if (child >= count) return;
    if (child + 1 < count && less(all[child], all[child + 1])) child++;
    if (!less(all[root], all[child])) return;
    std::swap(all[root], all[child]);
    root = child;
  }
}
template <typename T, typename C> void std::sort(T *first, T *last, C less) {
  int count = last - first;
  for (int i = count / 2 - 1; i >= 0; i--) __sink(first, i, count, less);
  for (int i = count - 1; i > 0; i--) {
    std::swap(first[0], first[i]);
    __sink(first, 0, i, less);
  }
}
template <typename T> bool __isLess(const T &a, const T &b) { return a < b; }
template <typename T> void std::sort(T *first, T *last) { std::sort(first, last, __isLess<T>); }

template <typename T> void std::reverse(T *first, T *last) {
  while (first < last) {
    --last;
    if (first < last) std::swap(*first, *last);
    ++first;
  }
}
template <typename T, typename V> void std::fill(T *first, T *last, V value) {
  for (; first != last; ++first) *first = value;
}
template <typename T, typename V> T *std::find(T *first, T *last, V value) {
  while (first != last && !(*first == value)) ++first;
  return first;
}
template <typename T, typename V> int std::count(T *first, T *last, V value) {
  int count = 0;
  for (; first != last; ++first)
    if (*first == value) count++;
  return count;
}
template <typename T> T *std::min_element(T *first, T *last) {
  T *best = first;
  for (; first != last; ++first)
    if (*first < *best) best = first;
  return best;
}
template <typename T> T *std::max_element(T *first, T *last) {
  T *best = first;
  for (; first != last; ++first)
    if (*best < *first) best = first;
  return best;
}
