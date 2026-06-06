#ifndef SPARSEMATRIXCSR_TPP
#define SPARSEMATRIXCSR_TPP

#include "SparseMatrixCSR.h"

template <typename T>
SparseMatrixCSR<T>::SparseMatrixCSR(const std::vector<std::vector<T>> &m)
    : n(static_cast<int>(m.size())) {
  if (m.empty() || m[0].empty()) {
    throw std::logic_error("Пустая матрица!");
  }

  if (m.size() != m[0].size()) {
    throw std::logic_error("Матрица не квадратная!");
  }

  for (const auto &row : m) {
    if (row.size() != m.size()) {
      throw std::logic_error("Матрица должна быть квадратной!");
    }
  }

  transformCSR(m);
}

template <typename T>
SparseMatrixCSR<T>::SparseMatrixCSR(int n_, const std::vector<T> &val_,
                                    const std::vector<int> &col_ind_,
                                    const std::vector<int> &row_ptr_)
    : n(n_), val(val_), col_ind(col_ind_), row_ptr(row_ptr_) {
  validateCSR();
}

template <typename T> void SparseMatrixCSR<T>::validateCSR() const {
  if (n <= 0) {
    throw std::logic_error("Размер матрицы должен быть положительным!");
  }

  if (val.size() != col_ind.size()) {
    throw std::logic_error("val и col_ind должны иметь одинаковый размер!");
  }

  if (row_ptr.size() != static_cast<size_t>(n + 1)) {
    throw std::logic_error("row_ptr должен иметь размер n + 1!");
  }

  if (row_ptr[0] != 0) {
    throw std::logic_error("row_ptr[0] должен быть равен 0!");
  }

  if (row_ptr[n] != static_cast<int>(val.size())) {
    throw std::logic_error(
        "row_ptr[n] должен быть равен количеству ненулевых элементов!");
  }

  for (int i = 0; i < n; ++i) {
    if (row_ptr[i] > row_ptr[i + 1]) {
      throw std::logic_error("row_ptr должен быть неубывающим!");
    }
  }

  for (int col : col_ind) {
    if (col < 0 || col >= n) {
      throw std::logic_error("Индекс столбца выходит за границы матрицы!");
    }
  }
}

template <typename T>
void SparseMatrixCSR<T>::transformCSR(const std::vector<std::vector<T>> &m) {
  val.clear();
  col_ind.clear();
  row_ptr.clear();

  row_ptr.push_back(0);

  for (int i = 0; i < n; ++i) {
    for (int j = 0; j < n; ++j) {
      if (m[i][j] != T{}) {
        val.push_back(m[i][j]);
        col_ind.push_back(j);
      }
    }

    row_ptr.push_back(static_cast<int>(val.size()));
  }

  validateCSR();
}

template <typename T>
std::vector<T>
SparseMatrixCSR<T>::multiply_sequential(const std::vector<T> &v) const {
  if (v.size() != static_cast<size_t>(n)) {
    throw std::logic_error("Несовместимый размер вектора!");
  }

  std::vector<T> y(n, T{});

  for (int i = 0; i < n; ++i) {
    T sum = T{};

    for (int j = row_ptr[i]; j < row_ptr[i + 1]; ++j) {
      sum += val[j] * v[col_ind[j]];
    }

    y[i] = sum;
  }

  return y;
}

template <typename T>
std::vector<T> SparseMatrixCSR<T>::multiply(const std::vector<T> &v,
                                            ThreadPool &pool) const {
  if (v.size() != static_cast<size_t>(n)) {
    throw std::logic_error("Несовместимый размер вектора!");
  }

  /*
    Для маленьких систем параллелизм часто медленнее.
    Для твоего проекта n обычно большой, но порог всё равно полезен.
  */
  /*if (n < 100000 || pool.get_num() <= 1) {
    return multiply_sequential(v);
  }*/

  std::vector<T> y(n, T{});

  int num_threads = pool.get_num();

  if (num_threads <= 0) {
    num_threads = 1;
  }

  num_threads = std::min(num_threads, n);

  int rows_per_thread = n / num_threads;
  int remainder = n % num_threads;

  int start = 0;

  for (int t = 0; t < num_threads; ++t) {
    int end = start + rows_per_thread + (t < remainder ? 1 : 0);

    if (start < end) {
      int local_start = start;
      int local_end = end;

      pool.push_task([this, &y, &v, local_start, local_end]() {
        for (int i = local_start; i < local_end; ++i) {
          T sum = T{};

          for (int j = row_ptr[i]; j < row_ptr[i + 1]; ++j) {
            sum += val[j] * v[col_ind[j]];
          }

          y[i] = sum;
        }
      });
    }

    start = end;
  }

  pool.wait_all();

  return y;
}

template <typename T> int SparseMatrixCSR<T>::size() const { return n; }

template <typename T> int SparseMatrixCSR<T>::nonzeros() const {
  return static_cast<int>(val.size());
}

template <typename T>
const std::vector<T> &SparseMatrixCSR<T>::get_val() const {
  return val;
}

template <typename T>
const std::vector<int> &SparseMatrixCSR<T>::get_col_ind() const {
  return col_ind;
}

template <typename T>
const std::vector<int> &SparseMatrixCSR<T>::get_row_ptr() const {
  return row_ptr;
}

#endif