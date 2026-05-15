#include "../image/ImageIO.h"
#include "../mask/MaskLoader.h"
#include "../poisson/LinearSystemBuilder.h"
#include "../solver/BiCGSTABSolver.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

namespace {

template <typename Func> double measure_ms(Func func) {
  auto start = std::chrono::high_resolution_clock::now();

  func();

  auto finish = std::chrono::high_resolution_clock::now();

  std::chrono::duration<double, std::milli> elapsed = finish - start;

  return elapsed.count();
}

double clamp_color(double value) {
  if (value < 0.0) {
    return 0.0;
  }

  if (value > 255.0) {
    return 255.0;
  }

  return value;
}

Image build_result_from_solution(const Image &target,
                                 const LinearSystem &system,
                                 const std::vector<double> &xr,
                                 const std::vector<double> &xg,
                                 const std::vector<double> &xb) {
  Image result = target;

  for (int i = 0; i < system.size(); ++i) {
    Pixel p;

    p.r = clamp_color(xr[i]);
    p.g = clamp_color(xg[i]);
    p.b = clamp_color(xb[i]);

    result.set(system.target_x[i], system.target_y[i], p);
  }

  return result;
}

} // namespace

int main() {
  try {
    Image source = ImageIO::load("source.png");
    Image target = ImageIO::load("target.png");
    Image mask_image = ImageIO::load("mask.png");

    Mask mask = MaskLoader::from_image(mask_image, 128.0);

    int offset_x = 0;
    int offset_y = 0;

    double eps = 1e-6;
    long long iter_max = 5000;

    std::cout << "Building linear system...\n";

    LinearSystem system =
        LinearSystemBuilder::build(source, target, mask, offset_x, offset_y);

    std::cout << "Unknowns: " << system.size() << "\n";
    std::cout << "Non-zero matrix elements: " << system.A.nonzeros() << "\n";

    unsigned int hc = std::thread::hardware_concurrency();

    std::vector<int> thread_tests;

    thread_tests.push_back(1);
    thread_tests.push_back(2);
    thread_tests.push_back(4);
    thread_tests.push_back(8);

    if (hc > 1) {
      thread_tests.push_back(static_cast<int>(hc - 1));
    }

    std::sort(thread_tests.begin(), thread_tests.end());
    thread_tests.erase(std::unique(thread_tests.begin(), thread_tests.end()),
                       thread_tests.end());

    double best_time = 1e100;
    int best_threads = 1;

    std::vector<double> best_r;
    std::vector<double> best_g;
    std::vector<double> best_b;

    std::cout << "\nTesting thread counts...\n";

    for (int threads : thread_tests) {
      if (threads <= 0) {
        continue;
      }

      std::vector<double> xr;
      std::vector<double> xg;
      std::vector<double> xb;

      std::cout << "\nThreads: " << threads << "\n";

      double elapsed = measure_ms([&]() {
        BiCGSTABSolver<double> solver_r(system.A, system.br, eps, iter_max,
                                        threads);

        BiCGSTABSolver<double> solver_g(system.A, system.bg, eps, iter_max,
                                        threads);

        BiCGSTABSolver<double> solver_b(system.A, system.bb, eps, iter_max,
                                        threads);

        xr = solver_r.solve();
        xg = solver_g.solve();
        xb = solver_b.solve();
      });

      std::cout << "Time: " << elapsed << " ms\n";

      if (elapsed < best_time) {
        best_time = elapsed;
        best_threads = threads;
        best_r = xr;
        best_g = xg;
        best_b = xb;
      }
    }

    std::cout << "\nBest result:\n";
    std::cout << "Threads: " << best_threads << "\n";
    std::cout << "Time: " << best_time << " ms\n";

    Image result =
        build_result_from_solution(target, system, best_r, best_g, best_b);

    ImageIO::save_png("output/poisson_best_thread_result.png", result);

    std::cout << "\nSaved:\n";
    std::cout << "output/poisson_best_thread_result.png\n";

  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }

  return 0;
}