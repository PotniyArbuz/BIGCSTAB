#ifndef BICGSTAB_SOLVER_H
#define BICGSTAB_SOLVER_H

#include "SparseMatrixCSR.h"
#include "ThreadPool.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

template <typename T> class BiCGSTABSolver {
private:
  std::unique_ptr<SparseMatrixCSR<T>> owned_A;
  const SparseMatrixCSR<T> *A;

  int n;
  std::vector<T> b;
  double eps;
  long long iter_max;
  int num_threads;

public:
  BiCGSTABSolver(const std::vector<std::vector<T>> &m, const std::vector<T> &b1,
                 double e, long long i, int threads = 0);

  BiCGSTABSolver(const SparseMatrixCSR<T> &matrix, const std::vector<T> &rhs,
                 double e, long long i, int threads = 0);

  std::vector<T> solve() const;

private:
  int choose_thread_count(int requested_threads) const;

  void parallel_for(ThreadPool &pool, int total_size,
                    const std::function<void(int, int)> &func) const;

  T scal_mul_parallel(const std::vector<T> &v, const std::vector<T> &u,
                      ThreadPool &pool) const;

  double norm_parallel(const std::vector<T> &v, ThreadPool &pool) const;

  T scal_mul_sequential(const std::vector<T> &v, const std::vector<T> &u) const;

  double norm_sequential(const std::vector<T> &v) const;
};

#include "BiCGSTABSolver.tpp"

#endif