#ifndef IMAGE_WATERMARKER_H
#define IMAGE_WATERMARKER_H

#include "../image/Image.h"

class ImageWatermarker {
public:
  static Image apply_single(const Image &base, const Image &watermark,
                            int offset_x, int offset_y, double opacity);

  static Image apply_parallel(const Image &base, const Image &watermark,
                              int offset_x, int offset_y, double opacity,
                              int num_threads);

  static bool are_equal(const Image &a, const Image &b);
};

#endif