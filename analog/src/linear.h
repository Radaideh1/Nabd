// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <vector>

namespace analog {

// Solves m * x = b for one matrix and many right sides, with scaled partial
// pivoting.
class LinearSystem {
public:
  // `matrix` has size * size numbers, row by row. False if there is no single
  // solution.
  bool factor(const std::vector<double> &matrix, std::size_t size);
  bool negative() const { return negative_; } // the sign of the determinant
  // False if the result does not satisfy the equations.
  bool solve(const std::vector<double> &b, std::vector<double> &x);

private:
  std::size_t size_ = 0;
  bool negative_ = false;
  std::vector<double> matrix_, factors_, scale_, work_;
  std::vector<std::size_t> row_; // rows change places here only
};

} // namespace analog
