// SPDX-License-Identifier: GPL-3.0-or-later
#include "mcu/talk.h"

#include <algorithm>

namespace mcu {

bool join(Talk &talk, const Talk &next) {
  constexpr std::size_t kMost = 64;
  if (talk.bus != Talk::Bus::Uart || next.bus != talk.bus || next.port != talk.port || talk.good != next.good) return false;
  if (talk.out.empty() != next.out.empty() || talk.out.size() + talk.in.size() >= kMost) return false;
  const auto count = static_cast<std::int64_t>(talk.out.size() + talk.in.size());
  if (next.start > talk.end + 2 * (talk.end - talk.start) / std::max<std::int64_t>(count, 1)) return false;
  talk.end = std::max(talk.end, next.end);
  talk.out.insert(talk.out.end(), next.out.begin(), next.out.end());
  talk.in.insert(talk.in.end(), next.in.begin(), next.in.end());
  return true;
}

} // namespace mcu
