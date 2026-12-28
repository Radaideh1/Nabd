// SPDX-License-Identifier: GPL-3.0-or-later
#include "curve_log.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace app {
namespace {

constexpr std::size_t kMaxRows = 200'000;
constexpr std::size_t kRowsPerSpan = 4; // fewer are kept as they are

} // namespace

void CurveLog::setProbes(const std::vector<Probe> &probes) {
  if (probes == probes_) return;
  std::vector<std::vector<double>> columns;
  for (const Probe &probe : probes) {
    const auto it = std::find(probes_.begin(), probes_.end(), probe);
    if (it != probes_.end()) columns.push_back(std::move(columns_[static_cast<std::size_t>(it - probes_.begin())]));
    else columns.emplace_back(times_.size(), std::numeric_limits<double>::quiet_NaN());
  }
  probes_ = probes;
  columns_ = std::move(columns);
}

void CurveLog::clear() {
  times_.clear();
  dense_.clear();
  for (auto &column : columns_) column.clear();
  spanStart_ = 0;
}

void CurveLog::add(double time, const std::vector<double> &values) {
  if (probes_.empty()) return;
  if (!times_.empty() && time - times_[spanStart_] >= span_) {
    thinOut();
    spanStart_ = times_.size();
  }
  if (times_.size() >= kMaxRows) { // forgets the older half
    const auto cut = static_cast<std::ptrdiff_t>(spanStart_ / 2);
    times_.erase(times_.begin(), times_.begin() + cut);
    dense_.erase(dense_.begin(), dense_.begin() + cut);
    for (auto &column : columns_) column.erase(column.begin(), column.begin() + cut);
    spanStart_ -= static_cast<std::size_t>(cut);
  }
  times_.push_back(time);
  dense_.push_back(0);
  for (std::size_t i = 0; i < columns_.size(); ++i) columns_[i].push_back(values[i]);
}

void CurveLog::thinOut() {
  const std::size_t rows = times_.size() - spanStart_;
  if (rows <= kRowsPerSpan) return;
  const auto first = static_cast<std::ptrdiff_t>(spanStart_);
  for (auto &column : columns_) {
    const auto begin = column.begin() + first;
    // A gap of unknown values stays one: NaN compares false with everything.
    const bool gap = std::any_of(begin, column.end(), [](double v) { return std::isnan(v); });
    const auto [low, high] = std::minmax_element(begin, column.end());
    const double lowest = gap ? std::numeric_limits<double>::quiet_NaN() : *low, highest = gap ? lowest : *high;
    column[spanStart_] = lowest;
    column[spanStart_ + 1] = highest;
    column.resize(spanStart_ + 2);
  }
  times_[spanStart_ + 1] = times_.back();
  times_.resize(spanStart_ + 2);
  dense_.resize(spanStart_ + 2);
  dense_[spanStart_] = dense_[spanStart_ + 1] = 1;
}

std::size_t CurveLog::rowAfter(double time) const {
  return static_cast<std::size_t>(std::upper_bound(times_.begin(), times_.end(), time) - times_.begin());
}

} // namespace app
