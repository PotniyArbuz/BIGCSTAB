#include "ImageColorCorrector.h"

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

Pixel make_pixel(double r, double g, double b) {
  Pixel p;
  p.r = clamp_color(r);
  p.g = clamp_color(g);
  p.b = clamp_color(b);
  return p;
}

Pixel apply_brightness(const Pixel &p, double value) {
  return make_pixel(p.r + value, p.g + value, p.b + value);
}

Pixel apply_contrast(const Pixel &p, double factor) {
  /*
    factor:
      1.0 — без изменений
      >1  — больше контраст
      <1  — меньше контраст
  */
  double r = (p.r - 128.0) * factor + 128.0;
  double g = (p.g - 128.0) * factor + 128.0;
  double b = (p.b - 128.0) * factor + 128.0;

  return make_pixel(r, g, b);
}

Pixel apply_gamma(const Pixel &p, double gamma) {
  /*
    gamma:
      1.0 — без изменений
      <1  — светлее
      >1  — темнее
  */
  if (gamma <= 0.0) {
    throw std::logic_error("gamma должна быть больше 0!");
  }

  double inv_gamma = 1.0 / gamma;

  double r = 255.0 * std::pow(p.r / 255.0, inv_gamma);
  double g = 255.0 * std::pow(p.g / 255.0, inv_gamma);
  double b = 255.0 * std::pow(p.b / 255.0, inv_gamma);

  return make_pixel(r, g, b);
}

Pixel apply_saturation(const Pixel &p, double factor) {
  /*
    factor:
      0.0 — grayscale
      1.0 — без изменений
      >1  — насыщеннее
  */
  double gray = 0.299 * p.r + 0.587 * p.g + 0.114 * p.b;

  double r = gray + (p.r - gray) * factor;
  double g = gray + (p.g - gray) * factor;
  double b = gray + (p.b - gray) * factor;

  return make_pixel(r, g, b);
}

Pixel apply_temperature(const Pixel &p, double value) {
  /*
    value:
      >0 — теплее, больше красного, меньше синего
      <0 — холоднее, больше синего, меньше красного

    Нормальный диапазон примерно -100..100.
  */
  double r = p.r + value;
  double g = p.g;
  double b = p.b - value;

  return make_pixel(r, g, b);
}

Pixel apply_grayscale(const Pixel &p) {
  double gray = 0.299 * p.r + 0.587 * p.g + 0.114 * p.b;

  return make_pixel(gray, gray, gray);
}

Pixel apply_invert(const Pixel &p) {
  return make_pixel(255.0 - p.r, 255.0 - p.g, 255.0 - p.b);
}

Pixel apply_operation(const Pixel &p, const std::string &operation,
                      double value) {
  if (operation == "brightness") {
    return apply_brightness(p, value);
  }

  if (operation == "contrast") {
    return apply_contrast(p, value);
  }

  if (operation == "gamma") {
    return apply_gamma(p, value);
  }

  if (operation == "saturation") {
    return apply_saturation(p, value);
  }

  if (operation == "temperature") {
    return apply_temperature(p, value);
  }

  if (operation == "grayscale") {
    return apply_grayscale(p);
  }

  if (operation == "invert") {
    return apply_invert(p);
  }

  throw std::logic_error(
      "Неизвестная color operation. Используй: brightness, contrast, gamma, "
      "saturation, temperature, grayscale, invert.");
}

} // namespace

Image ImageColorCorrector::apply_single(const Image &image,
                                        const std::string &operation,
                                        double value) {
  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  int total = width * height;

  for (int i = 0; i < total; ++i) {
    dst[i] = apply_operation(src[i], operation, value);
  }

  return result;
}

Image ImageColorCorrector::apply_parallel(const Image &image,
                                          const std::string &operation,
                                          double value, int num_threads) {
  validate_threads(num_threads);

  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  parallel_ranges(height, num_threads, [&](int start_y, int end_y) {
    for (int y = start_y; y < end_y; ++y) {
      int row_start = y * width;

      for (int x = 0; x < width; ++x) {
        int index = row_start + x;
        dst[index] = apply_operation(src[index], operation, value);
      }
    }
  });

  return result;
}

bool ImageColorCorrector::are_equal(const Image &a, const Image &b) {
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