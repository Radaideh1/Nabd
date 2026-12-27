// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/event_queue.h"

namespace core {

EventQueue::EventQueue(std::size_t slots) : position_(slots, kAbsent) { heap_.reserve(slots); }

void EventQueue::clear() noexcept {
  for (const Entry &e : heap_) position_[e.slot] = kAbsent;
  heap_.clear();
}

void EventQueue::place(std::size_t i, Entry e) noexcept {
  heap_[i] = e;
  position_[e.slot] = static_cast<std::uint32_t>(i);
}

void EventQueue::siftUp(std::size_t i, Entry e) noexcept {
  while (i > 0) {
    const std::size_t parent = (i - 1) / 2;
    if (heap_[parent].time <= e.time) break;
    place(i, heap_[parent]);
    i = parent;
  }
  place(i, e);
}

void EventQueue::siftDown(std::size_t i, Entry e) noexcept {
  for (;;) {
    std::size_t child = 2 * i + 1;
    if (child >= heap_.size()) break;
    if (child + 1 < heap_.size() && heap_[child + 1].time < heap_[child].time) ++child;
    if (e.time <= heap_[child].time) break;
    place(i, heap_[child]);
    i = child;
  }
  place(i, e);
}

void EventQueue::schedule(std::uint32_t slot, Tick time) noexcept {
  cancel(slot);
  heap_.push_back({time, slot});
  siftUp(heap_.size() - 1, {time, slot});
}

void EventQueue::cancel(std::uint32_t slot) noexcept {
  const std::size_t i = position_[slot];
  if (i == kAbsent) return;
  position_[slot] = kAbsent;
  const Entry last = heap_.back();
  heap_.pop_back();
  if (last.slot == slot) return;
  // The last entry fills the gap and may have to move either way.
  if (i > 0 && last.time < heap_[(i - 1) / 2].time) siftUp(i, last);
  else siftDown(i, last);
}

std::uint32_t EventQueue::pop() noexcept {
  const std::uint32_t slot = heap_.front().slot;
  cancel(slot);
  return slot;
}

} // namespace core
