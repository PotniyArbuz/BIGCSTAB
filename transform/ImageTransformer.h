#ifndef IMAGE_TRANSFORMER_H
#define IMAGE_TRANSFORMER_H

#include "../image/Image.h"

class ImageTransformer {
public:
  static Image mirror_horizontal_single(const Image &image);
  static Image mirror_horizontal_parallel(const Image &image, int num_threads);

  static Image mirror_vertical_single(const Image &image);
  static Image mirror_vertical_parallel(const Image &image, int num_threads);

  static Image rotate90_right_single(const Image &image);
  static Image rotate90_right_parallel(const Image &image, int num_threads);

  static Image rotate90_left_single(const Image &image);
  static Image rotate90_left_parallel(const Image &image, int num_threads);

  static bool are_equal(const Image &a, const Image &b);
};

#endif