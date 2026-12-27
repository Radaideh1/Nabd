// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/component_type.h"

#include <vector>

namespace core {

// Binary heap of (time, slot) with at most one entry per slot. All memory is
// reserved up front, so scheduling and cancelling never allocate. The order of
// entries with equal times is unspecified.
class EventQueue {
public:
  explicit EventQueue(std::size_t slots);

  bool empty() const noexcept { return heap_.empty(); }
  bool contains(std::uint32_t slot) const noexcept { return position_[slot] != kAbsent; }
  Tick nextTime() const noexcept { return heap_.front().time; }

  void clear() noexcept;
  // Adds the slot, or moves it if it is already queued.
  void schedule(std::uint32_t slot, Tick time) noexcept;
  void cancel(std::uint32_t slot) noexcept;
  std::uint32_t pop() noexcept;

private:
  static constexpr std::uint32_t kAbsent = 0xFFFFFFFFu;
  struct Entry {
    Tick time;
    std::uint32_t slot;
  };

  void place(std::size_t i, Entry e) noexcept;
  void siftUp(std::size_t i, Entry e) noexcept;
  void siftDown(std::size_t i, Entry e) noexcept;

  std::vector<Entry> heap_;
  std::vector<std::uint32_t> position_;
};

} // namespace core
