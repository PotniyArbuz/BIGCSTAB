#ifndef SIMPLE_BLENDER_H
#define SIMPLE_BLENDER_H

#include "../image/Image.h"
#include "../mask/Mask.h"

class SimpleBlender {
public:
  static Image blend(const Image &source, const Image &target, const Mask &mask,
                     int offset_x = 0, int offset_y = 0);

  static Image blend_parallel(const Image &source, const Image &target,
                              const Mask &mask, int offset_x = 0,
                              int offset_y = 0, int num_threads = 4);
};

#endif