#include "../solver/BiCGSTABSolver.h"
#include "../solver/SparseMatrixCSR.h"
#include "../solver/ThreadPool.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

struct BenchmarkCase {
  std::string name;
  SparseMatrixCSR<double> A;
  std::vector<double> b;

  BenchmarkCase(const std::string &name_, const SparseMatrixCSR<double> &A_,
                const std::vector<double> &b_)
      : name(name_), A(A_), b(b_) {}
};

struct BenchmarkResult {
  std::string matrix_name;
  int size;
  int nonzeros;
  int threads;
  double time_ms;
  double speedup_vs_one_thread;
  double relative_residual;
};

template <typename Func> double measure_ms(Func func) {
  auto start = std::chrono::high_resolution_clock::now();
  func();
  auto finish = std::chrono::high_resolution_clock::now();

  std::chrono::duration<double, std::milli> elapsed = finish - start;
  return elapsed.count();
}

double vector_norm(const std::vector<double> &v) {
  double sum = 0.0;

  for (double value : v) {
    sum += value * value;
  }

  return std::sqrt(sum);
}

std::vector<double> subtract_vectors(const std::vector<double> &a,
                                     const std::vector<double> &b) {
  if (a.size() != b.size()) {
    throw std::logic_error("Vector sizes are different!");
  }

  std::vector<double> result(a.size());

  for (size_t i = 0; i < a.size(); ++i) {
    result[i] = a[i] - b[i];
  }

  return result;
}

double relative_residual(const SparseMatrixCSR<double> &A,
                         const std::vector<double> &x,
                         const std::vector<double> &b) {
  std::vector<double> Ax = A.multiply_sequential(x);
  std::vector<double> r = subtract_vectors(Ax, b);

  double norm_b = vector_norm(b);

  if (norm_b < 1e-30) {
    return vector_norm(r);
  }

  return vector_norm(r) / norm_b;
}

std::vector<double> make_true_solution(int n) {
  std::vector<double> x(n);

  for (int i = 0; i < n; ++i) {
    x[i] = 1.0 + 0.001 * static_cast<double>(i % 100);
  }

  return x;
}

BenchmarkCase make_tridiagonal_case(int n) {
  std::vector<double> val;
  std::vector<int> col_ind;
  std::vector<int> row_ptr;

  val.reserve(n * 3);
  col_ind.reserve(n * 3);
  row_ptr.reserve(n + 1);

  row_ptr.push_back(0);

  for (int i = 0; i < n; ++i) {
    if (i - 1 >= 0) {
      val.push_back(-1.0);
      col_ind.push_back(i - 1);
    }

    val.push_back(2.5);
    col_ind.push_back(i);

    if (i + 1 < n) {
      val.push_back(-1.0);
      col_ind.push_back(i + 1);
    }

    row_ptr.push_back(static_cast<int>(val.size()));
  }

  SparseMatrixCSR<double> A(n, val, col_ind, row_ptr);

  std::vector<double> x_true = make_true_solution(n);
  std::vector<double> b = A.multiply_sequential(x_true);

  return BenchmarkCase("Tridiagonal_" + std::to_string(n), A, b);
}

BenchmarkCase make_poisson_2d_case(int side) {
  int n = side * side;

  std::vector<double> val;
  std::vector<int> col_ind;
  std::vector<int> row_ptr;

  val.reserve(n * 5);
  col_ind.reserve(n * 5);
  row_ptr.reserve(n + 1);

  row_ptr.push_back(0);

  for (int y = 0; y < side; ++y) {
    for (int x = 0; x < side; ++x) {
      int row = y * side + x;

      val.push_back(4.0);
      col_ind.push_back(row);

      if (x > 0) {
        val.push_back(-1.0);
        col_ind.push_back(row - 1);
      }

      if (x + 1 < side) {
        val.push_back(-1.0);
        col_ind.push_back(row + 1);
      }

      if (y > 0) {
        val.push_back(-1.0);
        col_ind.push_back(row - side);
      }

      if (y + 1 < side) {
        val.push_back(-1.0);
        col_ind.push_back(row + side);
      }

      row_ptr.push_back(static_cast<int>(val.size()));
    }
  }

  SparseMatrixCSR<double> A(n, val, col_ind, row_ptr);

  std::vector<double> x_true = make_true_solution(n);
  std::vector<double> b = A.multiply_sequential(x_true);

  return BenchmarkCase(
      "Poisson2D_" + std::to_string(side) + "x" + std::to_string(side), A, b);
}

std::vector<int> make_thread_tests() {
  std::vector<int> threads;

  threads.push_back(1);
  threads.push_back(2);
  threads.push_back(4);
  threads.push_back(8);

  unsigned int hc = std::thread::hardware_concurrency();

  if (hc > 1) {
    threads.push_back(static_cast<int>(hc - 1));
  }

  std::sort(threads.begin(), threads.end());
  threads.erase(std::unique(threads.begin(), threads.end()), threads.end());

  return threads;
}

void print_results_table(const std::vector<BenchmarkResult> &results) {
  std::cout << "\n";
  std::cout << "==============================================================="
               "=====================================================\n";
  std::cout << "BENCHMARK RESULTS\n";
  std::cout << "==============================================================="
               "=====================================================\n";

  std::cout << std::left << std::setw(24) << "Matrix" << std::right
            << std::setw(12) << "Size" << std::setw(14) << "Nonzeros"
            << std::setw(10) << "Threads" << std::setw(16) << "Time ms"
            << std::setw(14) << "Speedup" << std::setw(18) << "Residual"
            << "\n";

  std::cout << "---------------------------------------------------------------"
               "-----------------------------------------------------\n";

  for (const BenchmarkResult &r : results) {
    std::cout << std::left << std::setw(24) << r.matrix_name << std::right
              << std::setw(12) << r.size << std::setw(14) << r.nonzeros
              << std::setw(10) << r.threads << std::setw(16) << std::fixed
              << std::setprecision(3) << r.time_ms << std::setw(14)
              << std::fixed << std::setprecision(3) << r.speedup_vs_one_thread
              << std::setw(18) << std::scientific << std::setprecision(3)
              << r.relative_residual << "\n";
  }

  std::cout << "==============================================================="
               "=====================================================\n";
}

void print_best_table(const std::vector<BenchmarkResult> &results) {
  std::cout << "\n";
  std::cout << "==============================================================="
               "=================\n";
  std::cout << "BEST THREAD COUNT BY MATRIX\n";
  std::cout << "==============================================================="
               "=================\n";

  std::cout << std::left << std::setw(24) << "Matrix" << std::right
            << std::setw(12) << "Size" << std::setw(14) << "Nonzeros"
            << std::setw(14) << "Best threads" << std::setw(16)
            << "Best time ms" << std::setw(14) << "Speedup" << "\n";

  std::cout << "---------------------------------------------------------------"
               "-----------------\n";

  std::vector<std::string> seen;

  for (const BenchmarkResult &r : results) {
    if (std::find(seen.begin(), seen.end(), r.matrix_name) != seen.end()) {
      continue;
    }

    seen.push_back(r.matrix_name);

    const BenchmarkResult *best = nullptr;

    for (const BenchmarkResult &candidate : results) {
      if (candidate.matrix_name != r.matrix_name) {
        continue;
      }

      if (best == nullptr || candidate.time_ms < best->time_ms) {
        best = &candidate;
      }
    }

    if (best != nullptr) {
      std::cout << std::left << std::setw(24) << best->matrix_name << std::right
                << std::setw(12) << best->size << std::setw(14)
                << best->nonzeros << std::setw(14) << best->threads
                << std::setw(16) << std::fixed << std::setprecision(3)
                << best->time_ms << std::setw(14) << std::fixed
                << std::setprecision(3) << best->speedup_vs_one_thread << "\n";
    }
  }

  std::cout << "==============================================================="
               "=================\n";
}

void save_csv(const std::string &filename,
              const std::vector<BenchmarkResult> &results) {
  std::ofstream file(filename);

  if (!file) {
    throw std::logic_error("Cannot open CSV file: " + filename);
  }

  file << "matrix_name,size,nonzeros,threads,time_ms,speedup_vs_one_thread,"
          "relative_residual\n";

  for (const BenchmarkResult &r : results) {
    file << r.matrix_name << "," << r.size << "," << r.nonzeros << ","
         << r.threads << "," << std::fixed << std::setprecision(6) << r.time_ms
         << "," << std::fixed << std::setprecision(6) << r.speedup_vs_one_thread
         << "," << std::scientific << std::setprecision(12)
         << r.relative_residual << "\n";
  }
}

std::vector<BenchmarkResult> run_case(const BenchmarkCase &test_case,
                                      const std::vector<int> &thread_tests,
                                      double eps, long long iter_max) {
  std::vector<BenchmarkResult> results;

  std::cout << "\nRunning matrix: " << test_case.name << "\n";
  std::cout << "Size: " << test_case.A.size()
            << ", nonzeros: " << test_case.A.nonzeros() << "\n";

  double one_thread_time = -1.0;

  for (int threads : thread_tests) {
    if (threads <= 0) {
      continue;
    }

    std::vector<double> x;

    double elapsed = measure_ms([&]() {
      BiCGSTABSolver<double> solver(test_case.A, test_case.b, eps, iter_max,
                                    threads);

      x = solver.solve();
    });

    double residual = relative_residual(test_case.A, x, test_case.b);

    if (threads == 1) {
      one_thread_time = elapsed;
    }

    double speedup = 1.0;

    if (one_thread_time > 0.0) {
      speedup = one_thread_time / elapsed;
    }

    BenchmarkResult result;
    result.matrix_name = test_case.name;
    result.size = test_case.A.size();
    result.nonzeros = test_case.A.nonzeros();
    result.threads = threads;
    result.time_ms = elapsed;
    result.speedup_vs_one_thread = speedup;
    result.relative_residual = residual;

    results.push_back(result);

    std::cout << "  threads=" << std::setw(2) << threads
              << "  time=" << std::setw(12) << std::fixed
              << std::setprecision(3) << elapsed << " ms"
              << "  residual=" << std::scientific << std::setprecision(3)
              << residual << "\n";
  }

  return results;
}

int main() {
  try {
    double eps = 1e-6;
    long long iter_max = 5000;

    std::vector<int> thread_tests = make_thread_tests();

    std::cout << "Hardware concurrency: " << std::thread::hardware_concurrency()
              << "\n";

    std::cout << "Thread tests: ";
    for (int t : thread_tests) {
      std::cout << t << " ";
    }
    std::cout << "\n";

    std::vector<BenchmarkCase> cases;

    cases.push_back(make_tridiagonal_case(50000));
    cases.push_back(make_tridiagonal_case(100000));
    cases.push_back(make_tridiagonal_case(200000));
    cases.push_back(make_tridiagonal_case(300000));
    cases.push_back(make_tridiagonal_case(400000));
    cases.push_back(make_tridiagonal_case(500000));

    cases.push_back(make_poisson_2d_case(100));
    cases.push_back(make_poisson_2d_case(200));
    cases.push_back(make_poisson_2d_case(300));
    cases.push_back(make_poisson_2d_case(400));
    cases.push_back(make_poisson_2d_case(500));
    cases.push_back(make_poisson_2d_case(600));
    cases.push_back(make_poisson_2d_case(700));
    cases.push_back(make_poisson_2d_case(800));
    cases.push_back(make_poisson_2d_case(900));
    cases.push_back(make_poisson_2d_case(1000));
    cases.push_back(make_poisson_2d_case(1500));
    cases.push_back(make_poisson_2d_case(2000));
    cases.push_back(make_poisson_2d_case(2500));
    cases.push_back(make_poisson_2d_case(3000));
    cases.push_back(make_poisson_2d_case(3500));
    cases.push_back(make_poisson_2d_case(4000));
    cases.push_back(make_poisson_2d_case(4500));
    cases.push_back(make_poisson_2d_case(5000));

    std::vector<BenchmarkResult> all_results;

    for (const BenchmarkCase &test_case : cases) {
      std::vector<BenchmarkResult> case_results =
          run_case(test_case, thread_tests, eps, iter_max);

      all_results.insert(all_results.end(), case_results.begin(),
                         case_results.end());
    }

    print_results_table(all_results);
    print_best_table(all_results);

    save_csv("output/bicgstab_benchmark.csv", all_results);

    std::cout << "\nCSV saved: output/bicgstab_benchmark.csv\n";

  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }

  return 0;
}