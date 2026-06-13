#ifndef CARTOON_EFFECT_H
#define CARTOON_EFFECT_H

#include "../image/Image.h"

class CartoonEffect {
public:
  static Image apply_single(const Image &image, int color_levels,
                            int blur_radius, double edge_threshold);

  static Image apply_parallel(const Image &image, int color_levels,
                              int blur_radius, double edge_threshold,
                              int num_threads);

  static bool are_equal(const Image &a, const Image &b);
};

#endif