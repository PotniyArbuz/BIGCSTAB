#include "SimpleBlender.h"

#include <stdexcept>

Image SimpleBlender::blend(const Image &source, const Image &target,
                           const Mask &mask, int offset_x, int offset_y) {
  if (source.get_width() != mask.get_width() ||
      source.get_height() != mask.get_height()) {
    throw std::logic_error("Размер source должен совпадать с размером mask!");
  }

  Image result = target;

  for (int y = 0; y < mask.get_height(); ++y) {
    for (int x = 0; x < mask.get_width(); ++x) {
      if (!mask.contains(x, y)) {
        continue;
      }

      int tx = x + offset_x;
      int ty = y + offset_y;

      if (!target.inside(tx, ty)) {
        throw std::logic_error("Маска со смещением выходит за границы target!");
      }

      Pixel p = source.get(x, y);
      result.set(tx, ty, p);
    }
  }

  return result;
}