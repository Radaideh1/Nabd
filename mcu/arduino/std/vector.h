// SPDX-License-Identifier: GPL-3.0-or-later
// A list that grows. Its elements lie one after the other in memory that the
// simulator clears away by itself once nothing points to it any more.

template <typename T> class std::initializer_list {
  const T *first_;
  size_t count_;
public:
  size_t size() const { return count_; }
  const T *begin() const { return first_; }
  const T *end() const { return first_ + count_; }
};

template <typename T> class std::vector {
public:
  std::vector() { }
  explicit std::vector(size_t count) { resize(count); }
  std::vector(size_t count, const T &value) { resize(count, value); }
  std::vector(std::initializer_list<T> values) { assign(values.begin(), values.end()); }
  std::vector(const T *first, const T *last) { assign(first, last); }
  std::vector(const std::vector &other) { assign(other.begin(), other.end()); }
  std::vector &operator=(const std::vector &other) {
    if (this != &other) assign(other.begin(), other.end());
    return *this;
  }

  size_t size() const { return count_; }
  size_t capacity() const { return room_; }
  size_t max_size() const { return 250000 / sizeof(T); }
  bool empty() const { return count_ == 0; }
  T *data() { return all_; }
  const T *data() const { return all_; }
  T *begin() { return all_; }
  const T *begin() const { return all_; }
  T *end() { return all_ + count_; }
  const T *end() const { return all_ + count_; }

  T &operator[](int index) {
    __checkIndex(index, count_, "vector");
    return all_[index];
  }
  const T &operator[](int index) const {
    __checkIndex(index, count_, "vector");
    return all_[index];
  }
  T &at(int index) {
    __checkIndex(index, count_, "vector");
    return all_[index];
  }
  const T &at(int index) const {
    __checkIndex(index, count_, "vector");
    return all_[index];
  }
  T &front() {
    __checkIndex(0, count_, "vector");
    return all_[0];
  }
  const T &front() const {
    __checkIndex(0, count_, "vector");
    return all_[0];
  }
  T &back() {
    __checkIndex(count_ - 1, count_, "vector");
    return all_[count_ - 1];
  }
  const T &back() const {
    __checkIndex(count_ - 1, count_, "vector");
    return all_[count_ - 1];
  }

  void reserve(size_t count) {
    if (count <= room_) return;
    T *old = all_;
    all_ = (T *)__storage(count, sizeof(T));
    room_ = count;
    if (count_ > 0) memcpy(all_, old, count_ * sizeof(T));
  }
  void push_back(const T &value) {
    if (count_ == room_) {
      T kept = value; // it can be one of the elements that move now
      reserve(room_ == 0 ? 4 : 2 * room_);
      new (all_ + count_) T(kept);
    } else {
      new (all_ + count_) T(value);
    }
    count_++;
  }
  void emplace_back(const T &value) { push_back(value); }
  void pop_back() {
    if (count_ == 0) __fail("The vector is empty, so pop_back() has nothing to take away.");
    count_--;
  }
  void clear() { count_ = 0; }
  void shrink_to_fit() { }
  void resize(size_t count) {
    if (count > room_) reserve(count);
    for (size_t i = count_; i < count; i++) new (all_ + i) T();
    count_ = count;
  }
  void resize(size_t count, const T &value) {
    if (count > room_) reserve(count);
    for (size_t i = count_; i < count; i++) new (all_ + i) T(value);
    count_ = count;
  }
  void assign(size_t count, const T &value) {
    T kept = value;
    count_ = 0;
    resize(count, kept);
  }
  void assign(const T *first, const T *last) {
    size_t count = last - first;
    T *to = (T *)__storage(count, sizeof(T));
    for (size_t i = 0; i < count; i++) new (to + i) T(first[i]);
    all_ = to;
    count_ = room_ = count;
  }

  T *insert(const T *place, const T &value) {
    int index = __place(place);
    T kept = value;
    push_back(kept);
    memmove(all_ + index + 1, all_ + index, (count_ - 1 - index) * sizeof(T));
    new (all_ + index) T(kept);
    return all_ + index;
  }
  T *erase(const T *place) {
    int index = __place(place);
    __checkIndex(index, count_, "vector");
    return erase(place, place + 1);
  }
  T *erase(const T *first, const T *last) {
    int from = __place(first), to = __place(last);
    if (to > from) {
      memmove(all_ + from, all_ + to, (count_ - to) * sizeof(T));
      count_ -= to - from;
    }
    return all_ + from;
  }
  void swap(std::vector &other) {
    T *all = all_;
    size_t count = count_, room = room_;
    all_ = other.all_, count_ = other.count_, room_ = other.room_;
    other.all_ = all, other.count_ = count, other.room_ = room;
  }
  bool operator==(const std::vector &other) const {
    if (count_ != other.count_) return false;
    for (size_t i = 0; i < count_; i++)
      if (!(all_[i] == other.all_[i])) return false;
    return true;
  }

private:
  int __place(const T *place) const {
    int index = place - all_;
    if (count_ == 0 && place == all_) return 0;
    if (index < 0 || index > (int)count_) __fail("This iterator does not belong to the vector any more. push_back(), insert() and erase() move the elements.");
    return index;
  }
  T *all_ = nullptr;
  size_t count_ = 0, room_ = 0;
};
