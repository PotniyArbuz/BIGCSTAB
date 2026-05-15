#ifndef SPARSEMATRIXCSR_H
#define SPARSEMATRIXCSR_H

#include "ThreadPool.h"
#include <stdexcept>
#include <vector>

template <typename T> class SparseMatrixCSR {
private:
  int n;
  std::vector<T> val;
  std::vector<int> col_ind;
  std::vector<int> row_ptr;

  void validateCSR() const;

public:
  SparseMatrixCSR(const std::vector<std::vector<T>> &m);

  SparseMatrixCSR(int n_, const std::vector<T> &val_,
                  const std::vector<int> &col_ind_,
                  const std::vector<int> &row_ptr_);

  void transformCSR(const std::vector<std::vector<T>> &m);

  std::vector<T> multiply(const std::vector<T> &v, ThreadPool &pool) const;
  std::vector<T> multiply_sequential(const std::vector<T> &v) const;

  int size() const;
  int nonzeros() const;

  const std::vector<T> &get_val() const;
  const std::vector<int> &get_col_ind() const;
  const std::vector<int> &get_row_ptr() const;
};

#include "SparseMatrixCSR.tpp"

#endif