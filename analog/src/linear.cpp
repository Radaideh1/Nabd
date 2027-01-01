// SPDX-License-Identifier: GPL-3.0-or-later
#include "linear.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <optional>
#include <utility>

namespace analog {
namespace {

constexpr std::size_t kSmall = 8;        // up to here the whole matrix is as fast
constexpr double kLeastShare = 0.1;      // of the largest number in its column, for a pivot
constexpr double kExact = 1e-13;         // what a plan must reach, or the whole matrix is used
constexpr double kExactSum = 1e-16;
constexpr int kMostCorrections = 2;

} // namespace

// Everything is counted in the order of elimination: unknown k is column[k], and it
// comes from equation row[k].
struct SparsePlan {
  std::size_t size = 0;
  std::vector<double> outside = {}; // 1 where the matrix has to be 0, otherwise 0
  std::vector<std::uint32_t> row = {}, column = {};
  bool odd = false; // whether these two orders together change the sign of the determinant
  // For each equation where its numbers are in the matrix, and then the numbers left
  // and right of the pivot after the elimination.
  std::vector<std::uint32_t> entryBegin = {}, entryFrom = {}, entryColumn = {};
  std::vector<std::uint32_t> lowBegin = {}, lowColumn = {}, highBegin = {}, highColumn = {};
};

namespace {

bool isOdd(const std::vector<std::uint32_t> &order) {
  std::vector<bool> seen(order.size());
  bool odd = false;
  for (std::size_t i = 0; i < order.size(); ++i)
    for (std::size_t at = i; !seen[at]; at = order[at]) {
      seen[at] = true;
      if (order[at] != i) odd = !odd;
    }
  return odd;
}

// Eliminates once, and always takes the pivot that makes the fewest new numbers out
// of 0 (Markowitz), among those that are not small in their column. Only the shortest
// equations are looked at, which is nearly as good as all. Null if it gets stuck.
std::shared_ptr<const SparsePlan> makePlan(std::vector<double> matrix, std::size_t size, const SparsePlan *before) {
  auto plan = std::make_shared<SparsePlan>();
  plan->size = size;
  plan->outside.assign(size * size, 1);
  std::vector<std::vector<std::uint32_t>> columns(size), low(size); // for each equation
  std::vector<std::vector<std::uint32_t>> rows(size);               // for each unknown, the equations that are left
  for (std::size_t r = 0; r < size; ++r) {
    double scale = 0;
    for (std::size_t c = 0; c < size; ++c) {
      const std::size_t at = r * size + c;
      if (matrix[at] == 0 && !(before && before->outside[at] == 0)) continue;
      plan->outside[at] = 0;
      columns[r].push_back(static_cast<std::uint32_t>(c));
      rows[c].push_back(static_cast<std::uint32_t>(r));
      scale = std::max(scale, std::abs(matrix[at]));
    }
    if (!(scale > 0)) return nullptr;
    for (const std::uint32_t c : columns[r]) matrix[r * size + c] /= scale;
  }
  const std::vector<std::vector<std::uint32_t>> given = columns;
  std::vector<std::uint32_t> left(size);
  std::iota(left.begin(), left.end(), 0u);
  struct Pivot {
    std::size_t row, column, cost;
    double part; // of the largest number in its column
  };
  for (std::size_t k = 0; k < size; ++k) {
    std::optional<Pivot> best;
    const auto look = [&](std::uint32_t r) {
      for (const std::uint32_t c : columns[r]) {
        const double value = std::abs(matrix[r * size + c]);
        const std::size_t cost = (columns[r].size() - 1) * (rows[c].size() - 1);
        if (!(value > 0) || (best && cost > best->cost)) continue;
        double most = 0;
        for (const std::uint32_t other : rows[c]) most = std::max(most, std::abs(matrix[other * size + c]));
        const double part = value / most;
        if (part < kLeastShare || (best && cost == best->cost && part <= best->part)) continue;
        best = {r, c, cost, part};
      }
    };
    // By their length, and equal ones by their number.
    constexpr std::size_t kLooks = 4;
    std::array<std::uint32_t, kLooks> shortest;
    std::size_t found = 0;
    for (const std::uint32_t r : left) {
      std::size_t at = found;
      while (at > 0 && columns[shortest[at - 1]].size() > columns[r].size()) --at;
      if (at == kLooks) continue;
      if (found < kLooks) ++found;
      for (std::size_t i = found - 1; i > at; --i) shortest[i] = shortest[i - 1];
      shortest[at] = r;
    }
    for (std::size_t i = 0; i < found; ++i) look(shortest[i]);
    if (!best)
      for (const std::uint32_t r : left) look(r);
    if (!best) return nullptr;
    const auto pivotRow = static_cast<std::uint32_t>(best->row), pivotColumn = static_cast<std::uint32_t>(best->column);
    plan->row.push_back(pivotRow);
    plan->column.push_back(pivotColumn);
    std::erase(left, pivotRow);
    std::vector<std::uint32_t> &pivot = columns[pivotRow];
    for (const std::uint32_t c : pivot) std::erase(rows[c], pivotRow);
    std::erase(pivot, pivotColumn);
    for (const std::uint32_t r : rows[pivotColumn]) {
      std::erase(columns[r], pivotColumn);
      low[r].push_back(static_cast<std::uint32_t>(k));
      const double factor = matrix[r * size + pivotColumn] / matrix[pivotRow * size + pivotColumn];
      for (const std::uint32_t c : pivot) {
        matrix[r * size + c] -= factor * matrix[pivotRow * size + c];
        if (std::find(columns[r].begin(), columns[r].end(), c) == columns[r].end()) columns[r].push_back(c), rows[c].push_back(r);
      }
    }
  }
  std::vector<std::uint32_t> place(size); // of each unknown in the order
  for (std::size_t k = 0; k < size; ++k) place[plan->column[k]] = static_cast<std::uint32_t>(k);
  plan->odd = isOdd(plan->row) != isOdd(plan->column);
  plan->entryBegin.push_back(0), plan->lowBegin.push_back(0), plan->highBegin.push_back(0);
  for (const std::uint32_t r : plan->row) {
    for (const std::uint32_t c : given[r]) plan->entryFrom.push_back(static_cast<std::uint32_t>(r * size + c)), plan->entryColumn.push_back(place[c]);
    plan->lowColumn.insert(plan->lowColumn.end(), low[r].begin(), low[r].end());
    for (const std::uint32_t c : columns[r]) plan->highColumn.push_back(place[c]);
    std::sort(plan->highColumn.begin() + plan->highBegin.back(), plan->highColumn.end());
    plan->entryBegin.push_back(static_cast<std::uint32_t>(plan->entryFrom.size()));
    plan->lowBegin.push_back(static_cast<std::uint32_t>(plan->lowColumn.size()));
    plan->highBegin.push_back(static_cast<std::uint32_t>(plan->highColumn.size()));
  }
  return plan;
}

} // namespace

bool LinearSystem::factor(const std::vector<double> &matrix, std::size_t size, std::shared_ptr<const SparsePlan> &plan) {
  if (size <= kSmall) return factor(matrix, size);
  const auto fits = [&] {
    if (!plan || plan->size != size || poorPlan_) return false;
    double sum = 0;
    for (std::size_t i = 0; i < matrix.size(); ++i) sum += std::abs(matrix[i]) * plan->outside[i];
    return sum == 0;
  };
  if (!fits()) {
    plan = makePlan(matrix, size, plan && plan->size == size ? plan.get() : nullptr);
    poorPlan_ = false;
  }
  plan_ = plan;
  size_ = size;
  if (plan_ && followPlan(matrix)) return true;
  poorPlan_ = true;
  return factor(matrix, size);
}

bool LinearSystem::followPlan(const std::vector<double> &matrix) {
  const SparsePlan &plan = *plan_;
  entries_.resize(plan.entryFrom.size());
  low_.resize(plan.lowColumn.size());
  high_.resize(plan.highColumn.size());
  pivots_.resize(size_);
  scale_.assign(size_, 0);
  work_.assign(size_, 0);
  negative_ = plan.odd;
  for (std::size_t k = 0; k < size_; ++k) {
    for (std::size_t i = plan.entryBegin[k]; i < plan.entryBegin[k + 1]; ++i) {
      const double value = entries_[i] = matrix[plan.entryFrom[i]];
      work_[plan.entryColumn[i]] = value;
      scale_[k] = std::max(scale_[k], std::abs(value));
    }
    for (std::size_t i = plan.lowBegin[k]; i < plan.lowBegin[k + 1]; ++i) {
      const std::size_t from = plan.lowColumn[i];
      const double factor = low_[i] = work_[from] / pivots_[from];
      work_[from] = 0;
      if (factor == 0) continue;
      for (std::size_t j = plan.highBegin[from]; j < plan.highBegin[from + 1]; ++j) work_[plan.highColumn[j]] -= factor * high_[j];
    }
    const double pivot = pivots_[k] = work_[k];
    work_[k] = 0;
    for (std::size_t i = plan.highBegin[k]; i < plan.highBegin[k + 1]; ++i) high_[i] = std::exchange(work_[plan.highColumn[i]], 0.0);
    if (!(std::abs(pivot) > 1e-15 * scale_[k])) return false; // nothing but rounding is left, or not a number
    negative_ = negative_ != (pivot < 0);
  }
  return true;
}

// `b` is in the order of the equations, `x` in that of the unknowns.
void LinearSystem::solveAlongPlan(const std::vector<double> &b, std::vector<double> &x) {
  const SparsePlan &plan = *plan_;
  for (std::size_t k = 0; k < size_; ++k) {
    double sum = b[plan.row[k]];
    for (std::size_t i = plan.lowBegin[k]; i < plan.lowBegin[k + 1]; ++i) sum -= low_[i] * work_[plan.lowColumn[i]];
    work_[k] = sum;
  }
  for (std::size_t k = size_; k-- > 0;) {
    double sum = work_[k];
    for (std::size_t i = plan.highBegin[k]; i < plan.highBegin[k + 1]; ++i) sum -= high_[i] * work_[plan.highColumn[i]];
    work_[k] = sum / pivots_[k];
  }
  for (std::size_t k = 0; k < size_; ++k) x[plan.column[k]] = work_[k];
}

bool LinearSystem::solve(const std::vector<double> &b, std::vector<double> &x) {
  if (!plan_) return solveWhole(b, x);
  const SparsePlan &plan = *plan_;
  x.resize(size_);
  rest_.resize(size_);
  solveAlongPlan(b, x);
  for (int corrections = 0;; ++corrections) {
    double largest = 0;
    for (const double value : x) largest = std::max(largest, std::abs(value));
    bool exact = true;
    for (std::size_t k = 0; k < size_; ++k) {
      double sum = -b[plan.row[k]], size = std::abs(sum);
      for (std::size_t i = plan.entryBegin[k]; i < plan.entryBegin[k + 1]; ++i) {
        const double term = entries_[i] * x[plan.column[plan.entryColumn[i]]];
        sum += term;
        size += std::abs(term);
      }
      rest_[plan.row[k]] = sum;
      exact = exact && std::abs(sum) <= kExact * size + kExactSum * scale_[k] * largest; // also false for NaN
    }
    if (exact) return true;
    if (corrections == kMostCorrections) break;
    change_.resize(size_);
    solveAlongPlan(rest_, change_); // what is missing is solved once more
    for (std::size_t i = 0; i < size_; ++i) x[i] -= change_[i];
  }
  // The pivots of this plan are too small for these numbers.
  factors_.assign(size_ * size_, 0);
  for (std::size_t i = 0; i < entries_.size(); ++i) factors_[plan.entryFrom[i]] = entries_[i];
  poorPlan_ = true;
  return factor(std::vector<double>(factors_), size_) && solveWhole(b, x);
}

bool LinearSystem::factor(const std::vector<double> &matrix, std::size_t size) {
  plan_.reset();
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

bool LinearSystem::solveWhole(const std::vector<double> &b, std::vector<double> &x) {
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
