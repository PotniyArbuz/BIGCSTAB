#include "ImageSwirler.h"

#include "../solver/ThreadPool.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>
#include <vector>

namespace {

void validate_threads(int num_threads) {
  if (num_threads <= 0) {
    throw std::logic_error("Количество потоков должно быть положительным!");
  }
}

void parallel_ranges(int total, int num_threads,
                     const std::function<void(int, int)> &func) {
  if (total <= 0) {
    return;
  }

  if (num_threads <= 1 || total < 2) {
    func(0, total);
    return;
  }

  num_threads = std::min(num_threads, total);

  ThreadPool pool(num_threads);

  int block = total / num_threads;
  int remainder = total % num_threads;

  int start = 0;

  for (int t = 0; t < num_threads; ++t) {
    int end = start + block + (t < remainder ? 1 : 0);

    if (start < end) {
      int local_start = start;
      int local_end = end;

      pool.push_task(
          [local_start, local_end, &func]() { func(local_start, local_end); });
    }

    start = end;
  }

  pool.wait_all();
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

int clamp_int(int value, int low, int high) {
  if (value < low) {
    return low;
  }

  if (value > high) {
    return high;
  }

  return value;
}

Pixel make_pixel(double r, double g, double b) {
  Pixel p;
  p.r = clamp_color(r);
  p.g = clamp_color(g);
  p.b = clamp_color(b);
  return p;
}

Pixel bilinear_sample(const Image &image, double x, double y) {
  int width = image.get_width();
  int height = image.get_height();

  const std::vector<Pixel> &src = image.pixels();

  if (width == 0 || height == 0) {
    return Pixel(0.0, 0.0, 0.0);
  }

  if (x < 0.0) {
    x = 0.0;
  }

  if (y < 0.0) {
    y = 0.0;
  }

  if (x > static_cast<double>(width - 1)) {
    x = static_cast<double>(width - 1);
  }

  if (y > static_cast<double>(height - 1)) {
    y = static_cast<double>(height - 1);
  }

  int x0 = static_cast<int>(std::floor(x));
  int y0 = static_cast<int>(std::floor(y));

  int x1 = clamp_int(x0 + 1, 0, width - 1);
  int y1 = clamp_int(y0 + 1, 0, height - 1);

  double tx = x - static_cast<double>(x0);
  double ty = y - static_cast<double>(y0);

  const Pixel &p00 = src[y0 * width + x0];
  const Pixel &p10 = src[y0 * width + x1];
  const Pixel &p01 = src[y1 * width + x0];
  const Pixel &p11 = src[y1 * width + x1];

  double r0 = p00.r * (1.0 - tx) + p10.r * tx;
  double g0 = p00.g * (1.0 - tx) + p10.g * tx;
  double b0 = p00.b * (1.0 - tx) + p10.b * tx;

  double r1 = p01.r * (1.0 - tx) + p11.r * tx;
  double g1 = p01.g * (1.0 - tx) + p11.g * tx;
  double b1 = p01.b * (1.0 - tx) + p11.b * tx;

  double r = r0 * (1.0 - ty) + r1 * ty;
  double g = g0 * (1.0 - ty) + g1 * ty;
  double b = b0 * (1.0 - ty) + b1 * ty;

  return make_pixel(r, g, b);
}

Pixel swirl_pixel(const Image &image, int x, int y, double strength) {
  int width = image.get_width();
  int height = image.get_height();

  if (width == 0 || height == 0) {
    return Pixel(0.0, 0.0, 0.0);
  }

  double center_x = (static_cast<double>(width) - 1.0) / 2.0;
  double center_y = (static_cast<double>(height) - 1.0) / 2.0;

  double dx = static_cast<double>(x) - center_x;
  double dy = static_cast<double>(y) - center_y;

  double radius = std::sqrt(dx * dx + dy * dy);

  double max_dx = std::max(center_x, static_cast<double>(width - 1) - center_x);
  double max_dy =
      std::max(center_y, static_cast<double>(height - 1) - center_y);
  double max_radius = std::sqrt(max_dx * max_dx + max_dy * max_dy);

  if (max_radius <= 0.0) {
    return bilinear_sample(image, x, y);
  }

  double normalized = radius / max_radius;

  if (normalized > 1.0) {
    normalized = 1.0;
  }

  double influence = 1.0 - normalized;

  /*
    influence * influence:
      сильное закручивание в центре
      плавное ослабление к краям
  */
  double twist = strength * influence * influence;

  double angle = std::atan2(dy, dx);

  /*
    Обратное отображение:
      для пикселя результата ищем координаты в исходной картинке.
  */
  double source_angle = angle - twist;

  double source_x = center_x + radius * std::cos(source_angle);
  double source_y = center_y + radius * std::sin(source_angle);

  return bilinear_sample(image, source_x, source_y);
}

} // namespace

Image ImageSwirler::apply_single(const Image &image, double strength) {
  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  std::vector<Pixel> &dst = result.pixels();

  for (int y = 0; y < height; ++y) {
    int row_start = y * width;

    for (int x = 0; x < width; ++x) {
      dst[row_start + x] = swirl_pixel(image, x, y, strength);
    }
  }

  return result;
}

Image ImageSwirler::apply_parallel(const Image &image, double strength,
                                   int num_threads) {
  validate_threads(num_threads);

  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  std::vector<Pixel> &dst = result.pixels();

  parallel_ranges(height, num_threads, [&](int start_y, int end_y) {
    for (int y = start_y; y < end_y; ++y) {
      int row_start = y * width;

      for (int x = 0; x < width; ++x) {
        dst[row_start + x] = swirl_pixel(image, x, y, strength);
      }
    }
  });

  return result;
}

bool ImageSwirler::are_equal(const Image &a, const Image &b) {
  if (a.get_width() != b.get_width() || a.get_height() != b.get_height()) {
    return false;
  }

  const std::vector<Pixel> &pa = a.pixels();
  const std::vector<Pixel> &pb = b.pixels();

  if (pa.size() != pb.size()) {
    return false;
  }

  for (size_t i = 0; i < pa.size(); ++i) {
    if (pa[i].r != pb[i].r || pa[i].g != pb[i].g || pa[i].b != pb[i].b) {
      return false;
    }
  }

  return true;
}