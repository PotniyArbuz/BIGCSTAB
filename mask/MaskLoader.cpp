#include "MaskLoader.h"

Mask MaskLoader::from_image(const Image &image, double threshold) {
  Mask mask(image.get_width(), image.get_height());

  for (int y = 0; y < image.get_height(); ++y) {
    for (int x = 0; x < image.get_width(); ++x) {
      Pixel p = image.get(x, y);

      double brightness = (p.r + p.g + p.b) / 3.0;

      mask.set(x, y, brightness >= threshold);
    }
  }

  return mask;
}