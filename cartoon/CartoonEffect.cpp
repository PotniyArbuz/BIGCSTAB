#include "CartoonEffect.h"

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

void validate_params(int color_levels, int blur_radius, double edge_threshold) {
  if (color_levels < 2) {
    throw std::logic_error("color_levels должен быть >= 2!");
  }

  if (blur_radius < 0) {
    throw std::logic_error("blur_radius не может быть отрицательным!");
  }

  if (edge_threshold < 0.0) {
    throw std::logic_error("edge_threshold не может быть отрицательным!");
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

double gray_value(const Pixel &p) {
  return 0.299 * p.r + 0.587 * p.g + 0.114 * p.b;
}

Pixel make_pixel(double r, double g, double b) {
  Pixel p;
  p.r = clamp_color(r);
  p.g = clamp_color(g);
  p.b = clamp_color(b);
  return p;
}

Image box_blur_single(const Image &image, int radius) {
  if (radius == 0) {
    return image;
  }

  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      double sum_r = 0.0;
      double sum_g = 0.0;
      double sum_b = 0.0;
      int count = 0;

      for (int dy = -radius; dy <= radius; ++dy) {
        int yy = clamp_int(y + dy, 0, height - 1);

        for (int dx = -radius; dx <= radius; ++dx) {
          int xx = clamp_int(x + dx, 0, width - 1);

          const Pixel &p = src[yy * width + xx];

          sum_r += p.r;
          sum_g += p.g;
          sum_b += p.b;
          ++count;
        }
      }

      dst[y * width + x] =
          make_pixel(sum_r / count, sum_g / count, sum_b / count);
    }
  }

  return result;
}

Image box_blur_parallel(const Image &image, int radius, int num_threads) {
  if (radius == 0) {
    return image;
  }

  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  parallel_ranges(height, num_threads, [&](int start_y, int end_y) {
    for (int y = start_y; y < end_y; ++y) {
      for (int x = 0; x < width; ++x) {
        double sum_r = 0.0;
        double sum_g = 0.0;
        double sum_b = 0.0;
        int count = 0;

        for (int dy = -radius; dy <= radius; ++dy) {
          int yy = clamp_int(y + dy, 0, height - 1);

          for (int dx = -radius; dx <= radius; ++dx) {
            int xx = clamp_int(x + dx, 0, width - 1);

            const Pixel &p = src[yy * width + xx];

            sum_r += p.r;
            sum_g += p.g;
            sum_b += p.b;
            ++count;
          }
        }

        dst[y * width + x] =
            make_pixel(sum_r / count, sum_g / count, sum_b / count);
      }
    }
  });

  return result;
}

double quantize_channel(double value, int levels) {
  double step = 255.0 / static_cast<double>(levels - 1);
  double q = std::round(value / step) * step;
  return clamp_color(q);
}

Pixel quantize_pixel(const Pixel &p, int levels) {
  return make_pixel(quantize_channel(p.r, levels),
                    quantize_channel(p.g, levels),
                    quantize_channel(p.b, levels));
}

Image quantize_single(const Image &image, int levels) {
  int width = image.get_width();
  int height = image.get_height();
  int total = width * height;

  Image result(width, height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  for (int i = 0; i < total; ++i) {
    dst[i] = quantize_pixel(src[i], levels);
  }

  return result;
}

Image quantize_parallel(const Image &image, int levels, int num_threads) {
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
        dst[index] = quantize_pixel(src[index], levels);
      }
    }
  });

  return result;
}

std::vector<unsigned char> sobel_edges_single(const Image &image,
                                              double threshold) {
  int width = image.get_width();
  int height = image.get_height();

  const std::vector<Pixel> &src = image.pixels();

  std::vector<unsigned char> edges(width * height, 0);

  if (width < 3 || height < 3) {
    return edges;
  }

  for (int y = 1; y < height - 1; ++y) {
    for (int x = 1; x < width - 1; ++x) {
      double g00 = gray_value(src[(y - 1) * width + (x - 1)]);
      double g01 = gray_value(src[(y - 1) * width + x]);
      double g02 = gray_value(src[(y - 1) * width + (x + 1)]);

      double g10 = gray_value(src[y * width + (x - 1)]);
      double g12 = gray_value(src[y * width + (x + 1)]);

      double g20 = gray_value(src[(y + 1) * width + (x - 1)]);
      double g21 = gray_value(src[(y + 1) * width + x]);
      double g22 = gray_value(src[(y + 1) * width + (x + 1)]);

      double gx = -g00 + g02 - 2.0 * g10 + 2.0 * g12 - g20 + g22;
      double gy = -g00 - 2.0 * g01 - g02 + g20 + 2.0 * g21 + g22;

      double magnitude = std::sqrt(gx * gx + gy * gy);

      if (magnitude >= threshold) {
        edges[y * width + x] = 1;
      }
    }
  }

  return edges;
}

std::vector<unsigned char>
sobel_edges_parallel(const Image &image, double threshold, int num_threads) {
  int width = image.get_width();
  int height = image.get_height();

  const std::vector<Pixel> &src = image.pixels();

  std::vector<unsigned char> edges(width * height, 0);

  if (width < 3 || height < 3) {
    return edges;
  }

  parallel_ranges(height - 2, num_threads, [&](int start_row, int end_row) {
    for (int local_y = start_row; local_y < end_row; ++local_y) {
      int y = local_y + 1;

      for (int x = 1; x < width - 1; ++x) {
        double g00 = gray_value(src[(y - 1) * width + (x - 1)]);
        double g01 = gray_value(src[(y - 1) * width + x]);
        double g02 = gray_value(src[(y - 1) * width + (x + 1)]);

        double g10 = gray_value(src[y * width + (x - 1)]);
        double g12 = gray_value(src[y * width + (x + 1)]);

        double g20 = gray_value(src[(y + 1) * width + (x - 1)]);
        double g21 = gray_value(src[(y + 1) * width + x]);
        double g22 = gray_value(src[(y + 1) * width + (x + 1)]);

        double gx = -g00 + g02 - 2.0 * g10 + 2.0 * g12 - g20 + g22;
        double gy = -g00 - 2.0 * g01 - g02 + g20 + 2.0 * g21 + g22;

        double magnitude = std::sqrt(gx * gx + gy * gy);

        if (magnitude >= threshold) {
          edges[y * width + x] = 1;
        }
      }
    }
  });

  return edges;
}

Image combine_single(const Image &quantized,
                     const std::vector<unsigned char> &edges) {
  int width = quantized.get_width();
  int height = quantized.get_height();
  int total = width * height;

  Image result(width, height);

  const std::vector<Pixel> &q = quantized.pixels();
  std::vector<Pixel> &dst = result.pixels();

  Pixel black(0.0, 0.0, 0.0);

  for (int i = 0; i < total; ++i) {
    if (edges[i]) {
      dst[i] = black;
    } else {
      dst[i] = q[i];
    }
  }

  return result;
}

Image combine_parallel(const Image &quantized,
                       const std::vector<unsigned char> &edges,
                       int num_threads) {
  int width = quantized.get_width();
  int height = quantized.get_height();

  Image result(width, height);

  const std::vector<Pixel> &q = quantized.pixels();
  std::vector<Pixel> &dst = result.pixels();

  Pixel black(0.0, 0.0, 0.0);

  parallel_ranges(height, num_threads, [&](int start_y, int end_y) {
    for (int y = start_y; y < end_y; ++y) {
      int row_start = y * width;

      for (int x = 0; x < width; ++x) {
        int index = row_start + x;

        if (edges[index]) {
          dst[index] = black;
        } else {
          dst[index] = q[index];
        }
      }
    }
  });

  return result;
}

} // namespace

Image CartoonEffect::apply_single(const Image &image, int color_levels,
                                  int blur_radius, double edge_threshold) {
  validate_params(color_levels, blur_radius, edge_threshold);

  Image smoothed = box_blur_single(image, blur_radius);
  Image quantized = quantize_single(smoothed, color_levels);
  std::vector<unsigned char> edges =
      sobel_edges_single(smoothed, edge_threshold);

  return combine_single(quantized, edges);
}

Image CartoonEffect::apply_parallel(const Image &image, int color_levels,
                                    int blur_radius, double edge_threshold,
                                    int num_threads) {
  validate_threads(num_threads);
  validate_params(color_levels, blur_radius, edge_threshold);

  Image smoothed = box_blur_parallel(image, blur_radius, num_threads);
  Image quantized = quantize_parallel(smoothed, color_levels, num_threads);
  std::vector<unsigned char> edges =
      sobel_edges_parallel(smoothed, edge_threshold, num_threads);

  return combine_parallel(quantized, edges, num_threads);
}

bool CartoonEffect::are_equal(const Image &a, const Image &b) {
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