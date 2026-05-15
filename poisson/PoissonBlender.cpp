#include "PoissonBlender.h"

#include "../solver/BiCGSTABSolver.h"
#include "LinearSystemBuilder.h"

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

} // namespace

Image PoissonBlender::blend(const Image &source, const Image &target,
                            const Mask &mask, int offset_x, int offset_y,
                            double eps, long long iter_max, int num_threads) {
  LinearSystem system =
      LinearSystemBuilder::build(source, target, mask, offset_x, offset_y);

  BiCGSTABSolver<double> solver_r(system.A, system.br, eps, iter_max,
                                  num_threads);

  BiCGSTABSolver<double> solver_g(system.A, system.bg, eps, iter_max,
                                  num_threads);

  BiCGSTABSolver<double> solver_b(system.A, system.bb, eps, iter_max,
                                  num_threads);

  std::vector<double> xr = solver_r.solve();
  std::vector<double> xg = solver_g.solve();
  std::vector<double> xb = solver_b.solve();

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