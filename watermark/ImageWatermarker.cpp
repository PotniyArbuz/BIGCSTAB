#include "ImageWatermarker.h"

#include "../solver/ThreadPool.h"

#include <algorithm>
#include <functional>
#include <stdexcept>
#include <vector>

namespace {

void validate_threads(int num_threads) {
  if (num_threads <= 0) {
    throw std::logic_error("Количество потоков должно быть положительным!");
  }
}

void validate_opacity(double opacity) {
  if (opacity < 0.0 || opacity > 1.0) {
    throw std::logic_error("opacity должен быть в диапазоне 0.0..1.0!");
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

Pixel blend_pixel(const Pixel &base, const Pixel &mark, double opacity) {
  double inv = 1.0 - opacity;

  double r = base.r * inv + mark.r * opacity;
  double g = base.g * inv + mark.g * opacity;
  double b = base.b * inv + mark.b * opacity;

  return make_pixel(r, g, b);
}

bool inside_watermark(int x, int y, int offset_x, int offset_y,
                      int watermark_width, int watermark_height) {
  int wx = x - offset_x;
  int wy = y - offset_y;

  return wx >= 0 && wx < watermark_width && wy >= 0 && wy < watermark_height;
}

Pixel process_pixel(const std::vector<Pixel> &base_pixels,
                    const std::vector<Pixel> &watermark_pixels, int base_width,
                    int watermark_width, int watermark_height, int x, int y,
                    int offset_x, int offset_y, double opacity) {
  const Pixel &base_pixel = base_pixels[y * base_width + x];

  if (!inside_watermark(x, y, offset_x, offset_y, watermark_width,
                        watermark_height)) {
    return base_pixel;
  }

  int wx = x - offset_x;
  int wy = y - offset_y;

  const Pixel &watermark_pixel = watermark_pixels[wy * watermark_width + wx];

  return blend_pixel(base_pixel, watermark_pixel, opacity);
}

} // namespace

Image ImageWatermarker::apply_single(const Image &base, const Image &watermark,
                                     int offset_x, int offset_y,
                                     double opacity) {
  validate_opacity(opacity);

  int base_width = base.get_width();
  int base_height = base.get_height();

  int watermark_width = watermark.get_width();
  int watermark_height = watermark.get_height();

  Image result(base_width, base_height);

  const std::vector<Pixel> &base_pixels = base.pixels();
  const std::vector<Pixel> &watermark_pixels = watermark.pixels();
  std::vector<Pixel> &dst = result.pixels();

  for (int y = 0; y < base_height; ++y) {
    int row_start = y * base_width;

    for (int x = 0; x < base_width; ++x) {
      dst[row_start + x] = process_pixel(
          base_pixels, watermark_pixels, base_width, watermark_width,
          watermark_height, x, y, offset_x, offset_y, opacity);
    }
  }

  return result;
}

Image ImageWatermarker::apply_parallel(const Image &base,
                                       const Image &watermark, int offset_x,
                                       int offset_y, double opacity,
                                       int num_threads) {
  validate_threads(num_threads);
  validate_opacity(opacity);

  int base_width = base.get_width();
  int base_height = base.get_height();

  int watermark_width = watermark.get_width();
  int watermark_height = watermark.get_height();

  Image result(base_width, base_height);

  const std::vector<Pixel> &base_pixels = base.pixels();
  const std::vector<Pixel> &watermark_pixels = watermark.pixels();
  std::vector<Pixel> &dst = result.pixels();

  parallel_ranges(base_height, num_threads, [&](int start_y, int end_y) {
    for (int y = start_y; y < end_y; ++y) {
      int row_start = y * base_width;

      for (int x = 0; x < base_width; ++x) {
        dst[row_start + x] = process_pixel(
            base_pixels, watermark_pixels, base_width, watermark_width,
            watermark_height, x, y, offset_x, offset_y, opacity);
      }
    }
  });

  return result;
}

bool ImageWatermarker::are_equal(const Image &a, const Image &b) {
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