#ifndef FEATHER_BLENDER_H
#define FEATHER_BLENDER_H

#include "../image/Image.h"
#include "../mask/Mask.h"

class FeatherBlender {
public:
  static Image apply_sequential(const Image &target, const Image &blended,
                                const Mask &mask, int offset_x = 0,
                                int offset_y = 0, int radius = 20);

  static Image apply_parallel(const Image &target, const Image &blended,
                              const Mask &mask, int offset_x = 0,
                              int offset_y = 0, int radius = 20,
                              int num_threads = 4);

private:
  static double compute_alpha(const Mask &mask, int x, int y, int radius);

  static Pixel mix_pixels(const Pixel &target_pixel, const Pixel &blended_pixel,
                          double alpha);

  static double smoothstep(double value);
};

#endif