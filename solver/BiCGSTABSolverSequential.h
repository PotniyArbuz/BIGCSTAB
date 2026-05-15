#ifndef BICGSTAB_SOLVER_SEQUENTIAL_H
#define BICGSTAB_SOLVER_SEQUENTIAL_H

#include "SparseMatrixCSR.h"

#include <cmath>
#include <stdexcept>
#include <vector>

template <typename T> class BiCGSTABSolverSequential {
private:
  int n;
  SparseMatrixCSR<T> A;
  std::vector<T> b;
  double eps;
  long long iter_max;

public:
  BiCGSTABSolverSequential(const SparseMatrixCSR<T> &matrix,
                           const std::vector<T> &rhs, double e, long long i);

  std::vector<T> solve() const;

private:
  T scal_mul(const std::vector<T> &v, const std::vector<T> &u) const;

  void vec_plus_vec(std::vector<T> &res, const std::vector<T> &v,
                    const std::vector<T> &u) const;

  void vec_minus_vec(std::vector<T> &res, const std::vector<T> &v,
                     const std::vector<T> &u) const;

  void vec_mul_num(std::vector<T> &res, const std::vector<T> &v,
                   const T &num) const;

  double norm(const std::vector<T> &v) const;
};

#include "BiCGSTABSolverSequential.tpp"

#endif