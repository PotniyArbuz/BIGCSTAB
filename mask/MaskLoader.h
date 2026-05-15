#ifndef MASK_LOADER_H
#define MASK_LOADER_H

#include "../image/Image.h"
#include "Mask.h"
#include <string>

class MaskLoader {
public:
  static Mask from_image(const Image &image, double threshold = 128.0);
};

#endif