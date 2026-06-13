#ifndef IMAGE_SWIRLER_H
#define IMAGE_SWIRLER_H

#include "../image/Image.h"

class ImageSwirler {
public:
  static Image apply_single(const Image &image, double strength);

  static Image apply_parallel(const Image &image, double strength,
                              int num_threads);

  static bool are_equal(const Image &a, const Image &b);
};

#endif