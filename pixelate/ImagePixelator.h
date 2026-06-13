#ifndef IMAGE_PIXELATOR_H
#define IMAGE_PIXELATOR_H

#include "../image/Image.h"

class ImagePixelator {
public:
  static Image apply_single(const Image &image, int block_size);

  static Image apply_parallel(const Image &image, int block_size,
                              int num_threads);

  static bool are_equal(const Image &a, const Image &b);
};

#endif