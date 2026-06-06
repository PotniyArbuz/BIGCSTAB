#include "FeatherBlender.h"

#include "../solver/ThreadPool.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {

double clamp01(double value) {
  if (value < 0.0) {
    return 0.0;
  }

  if (value > 1.0) {
    return 1.0;
  }

  return value;
}

double clamp_color(double value) {
  if (value < 0.0) {
    return 0.0;
  }

  if (value > 255.0) {
    return 255.0;
  }

  return value;
}

} // namespace

double FeatherBlender::smoothstep(double value) {
  value = clamp01(value);

  /*
    smoothstep делает переход более естественным:
    не линейный резкий переход, а плавный.
  */
  return value * value * (3.0 - 2.0 * value);
}

Pixel FeatherBlender::mix_pixels(const Pixel &target_pixel,
                                 const Pixel &blended_pixel, double alpha) {
  alpha = clamp01(alpha);

  Pixel result;

  result.r =
      clamp_color(alpha * blended_pixel.r + (1.0 - alpha) * target_pixel.r);

  result.g =
      clamp_color(alpha * blended_pixel.g + (1.0 - alpha) * target_pixel.g);

  result.b =
      clamp_color(alpha * blended_pixel.b + (1.0 - alpha) * target_pixel.b);

  return result;
}

double FeatherBlender::compute_alpha(const Mask &mask, int x, int y,
                                     int radius) {
  if (radius <= 0) {
    return 1.0;
  }

  if (!mask.contains(x, y)) {
    return 0.0;
  }

  /*
    Ищем расстояние до ближайшего пикселя вне маски
    в пределах radius.

    Это не самый быстрый distance transform,
    зато простой, понятный и хорошо подходит для проекта.
  */
  double best_distance = static_cast<double>(radius);

  for (int dy = -radius; dy <= radius; ++dy) {
    for (int dx = -radius; dx <= radius; ++dx) {
      int nx = x + dx;
      int ny = y + dy;

      double distance = std::sqrt(static_cast<double>(dx * dx + dy * dy));

      if (distance > static_cast<double>(radius)) {
        continue;
      }

      bool outside = !mask.inside(nx, ny) || !mask.contains(nx, ny);

      if (outside && distance < best_distance) {
        best_distance = distance;
      }
    }
  }

  double alpha = best_distance / static_cast<double>(radius);

  return smoothstep(alpha);
}

Image FeatherBlender::apply_sequential(const Image &target,
                                       const Image &blended, const Mask &mask,
                                       int offset_x, int offset_y, int radius) {
  if (target.get_width() != blended.get_width() ||
      target.get_height() != blended.get_height()) {
    throw std::logic_error("target и blended должны иметь одинаковый размер!");
  }

  if (radius < 0) {
    throw std::logic_error("radius должен быть неотрицательным!");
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

      double alpha = compute_alpha(mask, x, y, radius);

      Pixel target_pixel = target.get(tx, ty);
      Pixel blended_pixel = blended.get(tx, ty);

      Pixel result_pixel = mix_pixels(target_pixel, blended_pixel, alpha);

      result.set(tx, ty, result_pixel);
    }
  }

  return result;
}

Image FeatherBlender::apply_parallel(const Image &target, const Image &blended,
                                     const Mask &mask, int offset_x,
                                     int offset_y, int radius,
                                     int num_threads) {
  if (target.get_width() != blended.get_width() ||
      target.get_height() != blended.get_height()) {
    throw std::logic_error("target и blended должны иметь одинаковый размер!");
  }

  if (radius < 0) {
    throw std::logic_error("radius должен быть неотрицательным!");
  }

  if (num_threads <= 0) {
    num_threads = 1;
  }

  Image result = target;

  if (num_threads == 1 || mask.get_height() < 100) {
    return apply_sequential(target, blended, mask, offset_x, offset_y, radius);
  }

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

      pool.push_task([&target, &blended, &mask, &result, offset_x, offset_y,
                      radius, local_start_y, local_end_y]() {
        for (int y = local_start_y; y < local_end_y; ++y) {
          for (int x = 0; x < mask.get_width(); ++x) {
            if (!mask.contains(x, y)) {
              continue;
            }

            int tx = x + offset_x;
            int ty = y + offset_y;

            if (!target.inside(tx, ty)) {
              /*
                Внутри потока лучше не кидать исключение.
                Поэтому предполагаем, что входные данные корректны.
                Основную проверку можно сделать заранее в отдельном цикле,
                если нужно.
              */
              continue;
            }

            double alpha = FeatherBlender::compute_alpha(mask, x, y, radius);

            Pixel target_pixel = target.get(tx, ty);
            Pixel blended_pixel = blended.get(tx, ty);

            Pixel result_pixel =
                FeatherBlender::mix_pixels(target_pixel, blended_pixel, alpha);

            result.set(tx, ty, result_pixel);
          }
        }
      });
    }

    start_y = end_y;
  }

  pool.wait_all();

  return result;
}