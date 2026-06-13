#include "PoissonInpainter.h"

#include "../solver/BiCGSTABSolver.h"
#include "InpaintingSystemBuilder.h"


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

Image PoissonInpainter::inpaint(const Image &image, const Mask &mask,
                                double eps, long long iter_max,
                                int num_threads) {
  InpaintingSystem system = InpaintingSystemBuilder::build(image, mask);

  BiCGSTABSolver<double> solver_r(system.A, system.br, eps, iter_max,
                                  num_threads);

  BiCGSTABSolver<double> solver_g(system.A, system.bg, eps, iter_max,
                                  num_threads);

  BiCGSTABSolver<double> solver_b(system.A, system.bb, eps, iter_max,
                                  num_threads);

  std::vector<double> xr = solver_r.solve();
  std::vector<double> xg = solver_g.solve();
  std::vector<double> xb = solver_b.solve();

  Image result = image;

  int n = system.size();

  for (int i = 0; i < n; ++i) {
    Pixel p;

    p.r = clamp_color(xr[i]);
    p.g = clamp_color(xg[i]);
    p.b = clamp_color(xb[i]);

    result.set(system.x_coords[i], system.y_coords[i], p);
  }

  return result;
}