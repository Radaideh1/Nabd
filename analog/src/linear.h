// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace analog {

// Most numbers in the equations of a circuit are 0. A plan says in which order the
// unknowns are eliminated so that it stays that way, and which numbers can be there.
// It fits all matrices of one circuit, whatever the slopes of its curves are.
struct SparsePlan;

// Solves m * x = b for one matrix and many right sides, with scaled partial
// pivoting, or along a plan.
class LinearSystem {
public:
  // `matrix` has size * size numbers, row by row. False if there is no single
  // solution.
  bool factor(const std::vector<double> &matrix, std::size_t size);
  // The same, much faster for larger circuits. Keeps the plan in `plan` for the next
  // matrix of this circuit, and makes a new one where the old one does not fit.
  bool factor(const std::vector<double> &matrix, std::size_t size, std::shared_ptr<const SparsePlan> &plan);
  bool negative() const { return negative_; } // the sign of the determinant
  // False if the result does not satisfy the equations.
  bool solve(const std::vector<double> &b, std::vector<double> &x);
  bool followsPlan() const { return plan_ != nullptr; }

private:
  bool followPlan(const std::vector<double> &matrix);
  void solveAlongPlan(const std::vector<double> &b, std::vector<double> &x);
  bool solveWhole(const std::vector<double> &b, std::vector<double> &x);

  std::size_t size_ = 0;
  bool negative_ = false;
  std::vector<double> matrix_, factors_, scale_, work_;
  std::vector<std::size_t> row_; // rows change places here only

  std::shared_ptr<const SparsePlan> plan_; // empty while the whole matrix is used
  bool poorPlan_ = false;                  // it was not exact enough the last time
  std::vector<double> entries_, low_, high_, pivots_, rest_, change_;
};

} // namespace analog
