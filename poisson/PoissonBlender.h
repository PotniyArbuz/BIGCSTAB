#ifndef POISSON_BLENDER_H
#define POISSON_BLENDER_H

#include "../image/Image.h"
#include "../mask/Mask.h"

class PoissonBlender {
public:
  static Image blend(const Image &source, const Image &target, const Mask &mask,
                     int offset_x = 0, int offset_y = 0, double eps = 1e-6,
                     long long iter_max = 5000, int num_threads = 0);
};

#endif