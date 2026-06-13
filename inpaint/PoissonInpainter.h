#ifndef POISSON_INPAINTER_H
#define POISSON_INPAINTER_H

#include "../image/Image.h"
#include "../mask/Mask.h"

class PoissonInpainter {
public:
  static Image inpaint(const Image &image, const Mask &mask, double eps = 1e-5,
                       long long iter_max = 3000, int num_threads = 4);
};

#endif