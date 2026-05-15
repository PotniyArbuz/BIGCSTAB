#ifndef BICGSTAB_SOLVER_TPP
#define BICGSTAB_SOLVER_TPP

#include "BiCGSTABSolver.h"

template <typename T>
BiCGSTABSolver<T>::BiCGSTABSolver(const std::vector<std::vector<T>> &m,
                                  const std::vector<T> &b1, double e,
                                  long long i, int threads)
    : owned_A(std::make_unique<SparseMatrixCSR<T>>(m)), A(owned_A.get()),
      n(A->size()), b(b1), eps(e), iter_max(i),
      num_threads(choose_thread_count(threads)) {
  if (b.size() != static_cast<size_t>(n)) {
    throw std::logic_error("Размер b не совпадает с размером матрицы!");
  }

  if (eps <= 0) {
    throw std::logic_error("eps должен быть положительным!");
  }

  if (iter_max <= 0) {
    throw std::logic_error("iter_max должен быть положительным!");
  }
}

template <typename T>
BiCGSTABSolver<T>::BiCGSTABSolver(const SparseMatrixCSR<T> &matrix,
                                  const std::vector<T> &b1, double e,
                                  long long i, int threads)
    : owned_A(nullptr), A(&matrix), n(matrix.size()), b(b1), eps(e),
      iter_max(i), num_threads(choose_thread_count(threads)) {
  if (b.size() != static_cast<size_t>(n)) {
    throw std::logic_error("Размер b не совпадает с размером матрицы!");
  }

  if (eps <= 0) {
    throw std::logic_error("eps должен быть положительным!");
  }

  if (iter_max <= 0) {
    throw std::logic_error("iter_max должен быть положительным!");
  }
}

template <typename T>
int BiCGSTABSolver<T>::choose_thread_count(int requested_threads) const {
  if (requested_threads > 0) {
    return requested_threads;
  }

  unsigned int hc = std::thread::hardware_concurrency();

  if (hc == 0) {
    return 4;
  }

  /*
    Для CSR SpMV максимум потоков часто хуже.
    По твоим тестам 4 потока уже быстрее 8 и быстрее hardware_concurrency - 1.
  */
  if (hc >= 8) {
    return 4;
  }

  if (hc >= 4) {
    return 2;
  }

  return 1;
}

template <typename T>
void BiCGSTABSolver<T>::parallel_for(
    ThreadPool &pool, int total_size,
    const std::function<void(int, int)> &func) const {
  if (total_size <= 0) {
    return;
  }

  if (num_threads <= 1 || total_size < 100000) {
    func(0, total_size);
    return;
  }

  int threads = std::min(num_threads, total_size);
  int block = total_size / threads;
  int remainder = total_size % threads;

  int start = 0;

  for (int t = 0; t < threads; ++t) {
    int end = start + block + (t < remainder ? 1 : 0);

    if (start < end) {
      int local_start = start;
      int local_end = end;

      pool.push_task(
          [local_start, local_end, &func]() { func(local_start, local_end); });
    }

    start = end;
  }

  pool.wait_all();
}

template <typename T>
T BiCGSTABSolver<T>::scal_mul_sequential(const std::vector<T> &v,
                                         const std::vector<T> &u) const {
  if (v.size() != u.size()) {
    throw std::logic_error("Векторы разного размера!");
  }

  T result = T{};

  for (size_t i = 0; i < v.size(); ++i) {
    result += v[i] * u[i];
  }

  return result;
}

template <typename T>
T BiCGSTABSolver<T>::scal_mul_parallel(const std::vector<T> &v,
                                       const std::vector<T> &u,
                                       ThreadPool &pool) const {
  if (v.size() != u.size()) {
    throw std::logic_error("Векторы разного размера!");
  }

  int size = static_cast<int>(v.size());

  if (num_threads <= 1 || size < 100000) {
    return scal_mul_sequential(v, u);
  }

  int threads = std::min(num_threads, size);
  std::vector<T> partial(threads, T{});

  int block = size / threads;
  int remainder = size % threads;

  int start = 0;

  for (int t = 0; t < threads; ++t) {
    int end = start + block + (t < remainder ? 1 : 0);

    int local_start = start;
    int local_end = end;
    int local_t = t;

    pool.push_task([&v, &u, &partial, local_start, local_end, local_t]() {
      T sum = T{};

      for (int i = local_start; i < local_end; ++i) {
        sum += v[i] * u[i];
      }

      partial[local_t] = sum;
    });

    start = end;
  }

  pool.wait_all();

  T result = T{};

  for (int t = 0; t < threads; ++t) {
    result += partial[t];
  }

  return result;
}

template <typename T>
double BiCGSTABSolver<T>::norm_sequential(const std::vector<T> &v) const {
  double sum = 0.0;

  for (const T &value : v) {
    double d = static_cast<double>(value);
    sum += d * d;
  }

  return std::sqrt(sum);
}

template <typename T>
double BiCGSTABSolver<T>::norm_parallel(const std::vector<T> &v,
                                        ThreadPool &pool) const {
  return std::sqrt(static_cast<double>(scal_mul_parallel(v, v, pool)));
}

template <typename T> std::vector<T> BiCGSTABSolver<T>::solve() const {
  const double tiny = 1e-30;

  ThreadPool pool(num_threads);

  double norm_b = norm_parallel(b, pool);

  if (norm_b < tiny) {
    return std::vector<T>(n, T{});
  }

  std::vector<T> x(n, T{});

  std::vector<T> Ax = A->multiply(x, pool);

  std::vector<T> r(n, T{});

  parallel_for(pool, n, [&](int start, int end) {
    for (int i = start; i < end; ++i) {
      r[i] = b[i] - Ax[i];
    }
  });

  if (norm_parallel(r, pool) / norm_b < eps) {
    return x;
  }

  std::vector<T> r_1 = r;

  double rho = 1.0;
  double alpha = 1.0;
  double w = 1.0;

  std::vector<T> p(n, T{});
  std::vector<T> v(n, T{});
  std::vector<T> s(n, T{});
  std::vector<T> t(n, T{});

  for (long long iter = 0; iter < iter_max; ++iter) {
    double rho_old = rho;
    rho = static_cast<double>(scal_mul_parallel(r, r_1, pool));

    if (std::abs(rho) < tiny || std::abs(w) < tiny) {
      break;
    }

    double beta = (rho / rho_old) * (alpha / w);

    /*
      Старый вариант делал 4 прохода:

      wv = w * v
      p_wv = p - wv
      bp_wv = beta * p_wv
      p = r + bp_wv

      Новый вариант делает 1 проход:
      p = r + beta * (p - w * v)
    */
    parallel_for(pool, n, [&](int start, int end) {
      for (int i = start; i < end; ++i) {
        p[i] = r[i] + static_cast<T>(beta) * (p[i] - static_cast<T>(w) * v[i]);
      }
    });

    v = A->multiply(p, pool);

    double d = static_cast<double>(scal_mul_parallel(r_1, v, pool));

    if (std::abs(d) < tiny) {
      break;
    }

    alpha = rho / d;

    /*
      s = r - alpha * v
    */
    parallel_for(pool, n, [&](int start, int end) {
      for (int i = start; i < end; ++i) {
        s[i] = r[i] - static_cast<T>(alpha) * v[i];
      }
    });

    if (norm_parallel(s, pool) / norm_b < eps) {
      /*
        x = x + alpha * p
      */
      parallel_for(pool, n, [&](int start, int end) {
        for (int i = start; i < end; ++i) {
          x[i] += static_cast<T>(alpha) * p[i];
        }
      });

      break;
    }

    t = A->multiply(s, pool);

    d = static_cast<double>(scal_mul_parallel(t, t, pool));

    if (std::abs(d) < tiny) {
      break;
    }

    w = static_cast<double>(scal_mul_parallel(t, s, pool)) / d;

    /*
      Старый вариант делал несколько проходов:

      ws = w * s
      ap = alpha * p
      x = x + ap
      x = x + ws
      wt = w * t
      r = s - wt

      Новый вариант делает 1 проход:
      x = x + alpha * p + w * s
      r = s - w * t
    */
    parallel_for(pool, n, [&](int start, int end) {
      for (int i = start; i < end; ++i) {
        x[i] += static_cast<T>(alpha) * p[i] + static_cast<T>(w) * s[i];

        r[i] = s[i] - static_cast<T>(w) * t[i];
      }
    });

    if (norm_parallel(r, pool) / norm_b < eps) {
      break;
    }
  }

  return x;
}

#endif