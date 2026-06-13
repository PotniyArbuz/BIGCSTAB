#ifndef IMAGE_COLOR_CORRECTOR_H
#define IMAGE_COLOR_CORRECTOR_H

#include "../image/Image.h"

#include <string>

class ImageColorCorrector {
public:
  static Image apply_single(const Image &image, const std::string &operation,
                            double value);

  static Image apply_parallel(const Image &image, const std::string &operation,
                              double value, int num_threads);

  static bool are_equal(const Image &a, const Image &b);
};

#endif