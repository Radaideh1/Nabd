// SPDX-License-Identifier: GPL-3.0-or-later
#include "linear.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace analog {

bool LinearSystem::factor(const std::vector<double> &matrix, std::size_t size) {
  size_ = size;
  negative_ = false;
  matrix_ = matrix;
  factors_ = matrix;
  scale_.assign(size, 0);
  row_.resize(size);
  std::iota(row_.begin(), row_.end(), std::size_t{0});
  for (std::size_t r = 0; r < size; ++r) {
    for (std::size_t c = 0; c < size; ++c) scale_[r] = std::max(scale_[r], std::abs(matrix_[r * size + c]));
    if (scale_[r] == 0) return false;
  }
  for (std::size_t k = 0; k < size; ++k) {
    std::size_t best = k;
    double bestSize = 0;
    for (std::size_t r = k; r < size; ++r)
      if (const double s = std::abs(factors_[row_[r] * size + k]) / scale_[row_[r]]; s > bestSize) best = r, bestSize = s;
    if (bestSize == 0) return false;
    std::swap(row_[k], row_[best]);
    const double *pivot = &factors_[row_[k] * size];
    negative_ = negative_ != ((best != k) != (pivot[k] < 0));
    for (std::size_t r = k + 1; r < size; ++r) {
      double *line = &factors_[row_[r] * size];
      if (line[k] == 0) continue; // most entries are 0
      line[k] /= pivot[k];
      for (std::size_t c = k + 1; c < size; ++c) line[c] -= line[k] * pivot[c];
    }
  }
  return true;
}

bool LinearSystem::solve(const std::vector<double> &b, std::vector<double> &x) {
  x.resize(size_);
  work_.resize(size_);
  for (std::size_t k = 0; k < size_; ++k) {
    const double *line = &factors_[row_[k] * size_];
    double sum = b[row_[k]];
    for (std::size_t c = 0; c < k; ++c) sum -= line[c] * work_[c];
    work_[k] = sum;
  }
  double largest = 0;
  for (std::size_t k = size_; k-- > 0;) {
    const double *line = &factors_[row_[k] * size_];
    double sum = work_[k];
    for (std::size_t c = k + 1; c < size_; ++c) sum -= line[c] * x[c];
    x[k] = sum / line[k];
    largest = std::max(largest, std::abs(x[k]));
  }
  // The rows are Kirchhoff's laws, so this is the check that they hold. Where
  // the true sum is 0, only the rounding of the largest numbers is left.
  for (std::size_t r = 0; r < size_; ++r) {
    const double *line = &matrix_[r * size_];
    double sum = -b[r], size = std::abs(b[r]);
    for (std::size_t c = 0; c < size_; ++c) {
      const double term = line[c] * x[c];
      sum += term;
      size += std::abs(term);
    }
    if (!(std::abs(sum) <= 1e-10 * size + 1e-14 * scale_[r] * largest)) return false; // also catches NaN
  }
  return true;
}

} // namespace analog
