#ifndef BICGSTAB_SOLVER_SEQUENTIAL_TPP
#define BICGSTAB_SOLVER_SEQUENTIAL_TPP

#include "BiCGSTABSolverSequential.h"

template <typename T>
BiCGSTABSolverSequential<T>::BiCGSTABSolverSequential(
    const SparseMatrixCSR<T> &matrix, const std::vector<T> &b1, double e,
    long long i)
    : n(matrix.size()), A(matrix), b(b1), eps(e), iter_max(i) {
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
std::vector<T> BiCGSTABSolverSequential<T>::solve() const {
  const double tiny = 1e-30;

  double norm_b = norm(b);

  if (norm_b < tiny) {
    return std::vector<T>(n, T{});
  }

  std::vector<T> x(n, T{});

  std::vector<T> Ax = A.multiply_sequential(x);

  std::vector<T> r(n, T{});
  vec_minus_vec(r, b, Ax);

  if (norm(r) / norm_b < eps) {
    return x;
  }

  std::vector<T> r_1 = r;

  double rho = 1.0;
  double alpha = 1.0;
  double w = 1.0;

  std::vector<T> p(n, T{});
  std::vector<T> v(n, T{});

  std::vector<T> wv(n, T{});
  std::vector<T> p_wv(n, T{});
  std::vector<T> bp_wv(n, T{});
  std::vector<T> av(n, T{});
  std::vector<T> s(n, T{});
  std::vector<T> t(n, T{});
  std::vector<T> ws(n, T{});
  std::vector<T> ap(n, T{});
  std::vector<T> wt(n, T{});

  for (long long iter = 0; iter < iter_max; ++iter) {
    double rho_old = rho;
    rho = static_cast<double>(scal_mul(r, r_1));

    if (std::abs(rho) < tiny || std::abs(w) < tiny) {
      break;
    }

    double beta = (rho / rho_old) * (alpha / w);

    vec_mul_num(wv, v, static_cast<T>(w));
    vec_minus_vec(p_wv, p, wv);
    vec_mul_num(bp_wv, p_wv, static_cast<T>(beta));
    vec_plus_vec(p, r, bp_wv);

    v = A.multiply_sequential(p);

    double d = static_cast<double>(scal_mul(r_1, v));

    if (std::abs(d) < tiny) {
      break;
    }

    alpha = rho / d;

    vec_mul_num(av, v, static_cast<T>(alpha));
    vec_minus_vec(s, r, av);

    if (norm(s) / norm_b < eps) {
      vec_mul_num(ap, p, static_cast<T>(alpha));
      vec_plus_vec(x, x, ap);
      break;
    }

    t = A.multiply_sequential(s);

    d = static_cast<double>(scal_mul(t, t));

    if (std::abs(d) < tiny) {
      break;
    }

    w = static_cast<double>(scal_mul(t, s)) / d;

    vec_mul_num(ws, s, static_cast<T>(w));
    vec_mul_num(ap, p, static_cast<T>(alpha));

    vec_plus_vec(x, x, ap);
    vec_plus_vec(x, x, ws);

    vec_mul_num(wt, t, static_cast<T>(w));
    vec_minus_vec(r, s, wt);

    if (norm(r) / norm_b < eps) {
      break;
    }
  }

  return x;
}

template <typename T>
T BiCGSTABSolverSequential<T>::scal_mul(const std::vector<T> &v,
                                        const std::vector<T> &u) const {
  if (v.size() != u.size()) {
    throw std::logic_error("Векторы разного размера!");
  }

  T res = T{};

  for (size_t i = 0; i < v.size(); ++i) {
    res += v[i] * u[i];
  }

  return res;
}

template <typename T>
void BiCGSTABSolverSequential<T>::vec_plus_vec(std::vector<T> &res,
                                               const std::vector<T> &v,
                                               const std::vector<T> &u) const {
  if (v.size() != u.size() || res.size() != v.size()) {
    throw std::logic_error("Векторы разного размера!");
  }

  for (size_t i = 0; i < v.size(); ++i) {
    res[i] = v[i] + u[i];
  }
}

template <typename T>
void BiCGSTABSolverSequential<T>::vec_minus_vec(std::vector<T> &res,
                                                const std::vector<T> &v,
                                                const std::vector<T> &u) const {
  if (v.size() != u.size() || res.size() != v.size()) {
    throw std::logic_error("Векторы разного размера!");
  }

  for (size_t i = 0; i < v.size(); ++i) {
    res[i] = v[i] - u[i];
  }
}

template <typename T>
void BiCGSTABSolverSequential<T>::vec_mul_num(std::vector<T> &res,
                                              const std::vector<T> &v,
                                              const T &num) const {
  if (res.size() != v.size()) {
    throw std::logic_error("Векторы разного размера!");
  }

  for (size_t i = 0; i < v.size(); ++i) {
    res[i] = v[i] * num;
  }
}

template <typename T>
double BiCGSTABSolverSequential<T>::norm(const std::vector<T> &v) const {
  double sum = 0.0;

  for (const T &val : v) {
    double d = static_cast<double>(val);
    sum += d * d;
  }

  return std::sqrt(sum);
}

#endif