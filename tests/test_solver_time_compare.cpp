#include "../image/ImageIO.h"
#include "../mask/MaskLoader.h"
#include "../poisson/LinearSystemBuilder.h"
#include "../solver/BiCGSTABSolver.h"
#include "../solver/BiCGSTABSolverSequential.h"

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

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

  int n = system.size();

  for (int i = 0; i < n; ++i) {
    Pixel p;

    p.r = clamp_color(xr[i]);
    p.g = clamp_color(xg[i]);
    p.b = clamp_color(xb[i]);

    result.set(system.target_x[i], system.target_y[i], p);
  }

  return result;
}

template <typename Func> double measure_ms(Func func) {
  auto start = std::chrono::high_resolution_clock::now();

  func();

  auto finish = std::chrono::high_resolution_clock::now();

  std::chrono::duration<double, std::milli> elapsed = finish - start;

  return elapsed.count();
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

    std::vector<double> parallel_r;
    std::vector<double> parallel_g;
    std::vector<double> parallel_b;

    std::vector<double> sequential_r;
    std::vector<double> sequential_g;
    std::vector<double> sequential_b;

    std::cout << "\nRunning parallel BiCGSTAB...\n";

    double parallel_ms = measure_ms([&]() {
      BiCGSTABSolver<double> solver_r(system.A, system.br, eps, iter_max);
      BiCGSTABSolver<double> solver_g(system.A, system.bg, eps, iter_max);
      BiCGSTABSolver<double> solver_b(system.A, system.bb, eps, iter_max);

      parallel_r = solver_r.solve();
      parallel_g = solver_g.solve();
      parallel_b = solver_b.solve();
    });

    std::cout << "Parallel time: " << parallel_ms << " ms\n";

    Image parallel_result = build_result_from_solution(
        target, system, parallel_r, parallel_g, parallel_b);

    ImageIO::save_png("output/poisson_parallel_result.png", parallel_result);

    std::cout << "\nRunning sequential BiCGSTAB...\n";

    double sequential_ms = measure_ms([&]() {
      BiCGSTABSolverSequential<double> solver_r(system.A, system.br, eps,
                                                iter_max);
      BiCGSTABSolverSequential<double> solver_g(system.A, system.bg, eps,
                                                iter_max);
      BiCGSTABSolverSequential<double> solver_b(system.A, system.bb, eps,
                                                iter_max);

      sequential_r = solver_r.solve();
      sequential_g = solver_g.solve();
      sequential_b = solver_b.solve();
    });

    std::cout << "Sequential time: " << sequential_ms << " ms\n";

    Image sequential_result = build_result_from_solution(
        target, system, sequential_r, sequential_g, sequential_b);

    ImageIO::save_png("output/poisson_sequential_result.png",
                      sequential_result);

    std::cout << "\nResults saved:\n";
    std::cout << "output/poisson_parallel_result.png\n";
    std::cout << "output/poisson_sequential_result.png\n";

    std::cout << "\nSpeed comparison:\n";

    if (parallel_ms < sequential_ms) {
      double speedup = sequential_ms / parallel_ms;

      std::cout << "Parallel is faster.\n";
      std::cout << "Speedup: " << speedup << "x\n";
      std::cout << "Parallel saved: " << sequential_ms - parallel_ms << " ms\n";
    } else if (sequential_ms < parallel_ms) {
      double speedup = parallel_ms / sequential_ms;

      std::cout << "Sequential is faster.\n";
      std::cout << "Speedup: " << speedup << "x\n";
      std::cout << "Sequential saved: " << parallel_ms - sequential_ms
                << " ms\n";
    } else {
      std::cout << "Times are equal.\n";
    }

  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }

  return 0;
}