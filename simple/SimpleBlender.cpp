#include "SimpleBlender.h"

#include "../solver/ThreadPool.h"

#include <stdexcept>

namespace {

void validate_input(const Image &source, const Image &target, const Mask &mask,
                    int offset_x, int offset_y) {
  if (source.get_width() != mask.get_width() ||
      source.get_height() != mask.get_height()) {
    throw std::logic_error("Размер source должен совпадать с размером mask!");
  }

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
    }
  }
}

} // namespace

Image SimpleBlender::blend(const Image &source, const Image &target,
                           const Mask &mask, int offset_x, int offset_y) {
  validate_input(source, target, mask, offset_x, offset_y);

  Image result = target;

  for (int y = 0; y < mask.get_height(); ++y) {
    for (int x = 0; x < mask.get_width(); ++x) {
      if (!mask.contains(x, y)) {
        continue;
      }

      int tx = x + offset_x;
      int ty = y + offset_y;

      Pixel p = source.get(x, y);
      result.set(tx, ty, p);
    }
  }

  return result;
}

Image SimpleBlender::blend_parallel(const Image &source, const Image &target,
                                    const Mask &mask, int offset_x,
                                    int offset_y, int num_threads) {
  validate_input(source, target, mask, offset_x, offset_y);

  if (num_threads <= 1) {
    return blend(source, target, mask, offset_x, offset_y);
  }

  Image result = target;

  ThreadPool pool(num_threads);

  int height = mask.get_height();

  int rows_per_thread = height / num_threads;
  int remainder = height % num_threads;

  int start_y = 0;

  for (int t = 0; t < num_threads; ++t) {
    int end_y = start_y + rows_per_thread + (t < remainder ? 1 : 0);

    if (start_y < end_y) {
      int local_start_y = start_y;
      int local_end_y = end_y;

      pool.push_task([&source, &mask, &result, offset_x, offset_y,
                      local_start_y, local_end_y]() {
        for (int y = local_start_y; y < local_end_y; ++y) {
          for (int x = 0; x < mask.get_width(); ++x) {
            if (!mask.contains(x, y)) {
              continue;
            }

            int tx = x + offset_x;
            int ty = y + offset_y;

            Pixel p = source.get(x, y);
            result.set(tx, ty, p);
          }
        }
      });
    }

    start_y = end_y;
  }

  pool.wait_all();

  return result;
}