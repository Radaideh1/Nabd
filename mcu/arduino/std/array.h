// SPDX-License-Identifier: GPL-3.0-or-later
// An array that knows its size and can be copied.

template <typename T, size_t N> struct std::array {
  T __all[N];

  size_t size() const { return N; }
  bool empty() const { return false; }
  T *data() { return &__all[0]; }
  const T *data() const { return &__all[0]; }
  T *begin() { return &__all[0]; }
  const T *begin() const { return &__all[0]; }
  T *end() { return &__all[0] + N; }
  const T *end() const { return &__all[0] + N; }
  T &operator[](int index) {
    __checkIndex(index, N, "array");
    return __all[index];
  }
  const T &operator[](int index) const {
    __checkIndex(index, N, "array");
    return __all[index];
  }
  T &at(int index) {
    __checkIndex(index, N, "array");
    return __all[index];
  }
  const T &at(int index) const {
    __checkIndex(index, N, "array");
    return __all[index];
  }
  T &front() { return __all[0]; }
  const T &front() const { return __all[0]; }
  T &back() { return __all[N - 1]; }
  const T &back() const { return __all[N - 1]; }
  void fill(const T &value) {
    for (size_t i = 0; i < N; i++) __all[i] = value;
  }
  bool operator==(const std::array<T, N> &other) const {
    for (size_t i = 0; i < N; i++)
      if (!(__all[i] == other.__all[i])) return false;
    return true;
  }
};
