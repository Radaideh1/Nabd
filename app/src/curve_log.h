// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "io/document.h"

#include <cstddef>
#include <vector>

namespace app {

// What a curve shows: the voltage of a wire, or the voltage or current of a part.
struct Probe {
  enum class Quantity : std::uint8_t { Voltage, Current };
  io::ItemId item = 0;
  Quantity quantity = Quantity::Voltage;
  auto operator<=>(const Probe &) const = default;
};

// Voltages and currents over time. When there are far more values than a screen
// can show, only the lowest and highest of each short span are kept.
class CurveLog {
public:
  const std::vector<Probe> &probes() const { return probes_; }
  void setProbes(const std::vector<Probe> &probes); // curves that stay keep their values
  void setSpan(double seconds) { span_ = seconds; }
  void clear();

  // One value for each probe; NaN where nothing is known. Time never goes back.
  void add(double time, const std::vector<double> &values);

  // The rows in order of time. In a dense row pair the first has the lowest and
  // the second the highest values.
  std::size_t size() const { return times_.size(); }
  double time(std::size_t row) const { return times_[row]; }
  bool dense(std::size_t row) const { return dense_[row] != 0; }
  double value(std::size_t row, std::size_t probe) const { return columns_[probe][row]; }
  // The first row that is later than `time`.
  std::size_t rowAfter(double time) const;

private:
  void thinOut();

  std::vector<Probe> probes_;
  std::vector<double> times_;
  std::vector<char> dense_;
  std::vector<std::vector<double>> columns_; // for each probe
  double span_ = 0;
  std::size_t spanStart_ = 0; // first row of the span that is being filled
};

} // namespace app
