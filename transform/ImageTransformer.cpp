#include "ImageTransformer.h"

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

} // namespace

Image ImageTransformer::mirror_horizontal_single(const Image &image) {
  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      int src_index = y * width + x;
      int dst_x = width - 1 - x;
      int dst_index = y * width + dst_x;

      dst[dst_index] = src[src_index];
    }
  }

  return result;
}

Image ImageTransformer::mirror_horizontal_parallel(const Image &image,
                                                   int num_threads) {
  validate_threads(num_threads);

  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  parallel_ranges(height, num_threads, [&](int start_y, int end_y) {
    for (int y = start_y; y < end_y; ++y) {
      for (int x = 0; x < width; ++x) {
        int src_index = y * width + x;
        int dst_x = width - 1 - x;
        int dst_index = y * width + dst_x;

        dst[dst_index] = src[src_index];
      }
    }
  });

  return result;
}

Image ImageTransformer::mirror_vertical_single(const Image &image) {
  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  for (int y = 0; y < height; ++y) {
    int dst_y = height - 1 - y;

    for (int x = 0; x < width; ++x) {
      int src_index = y * width + x;
      int dst_index = dst_y * width + x;

      dst[dst_index] = src[src_index];
    }
  }

  return result;
}

Image ImageTransformer::mirror_vertical_parallel(const Image &image,
                                                 int num_threads) {
  validate_threads(num_threads);

  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  parallel_ranges(height, num_threads, [&](int start_y, int end_y) {
    for (int y = start_y; y < end_y; ++y) {
      int dst_y = height - 1 - y;

      for (int x = 0; x < width; ++x) {
        int src_index = y * width + x;
        int dst_index = dst_y * width + x;

        dst[dst_index] = src[src_index];
      }
    }
  });

  return result;
}

Image ImageTransformer::rotate90_right_single(const Image &image) {
  int src_width = image.get_width();
  int src_height = image.get_height();

  int result_width = src_height;
  int result_height = src_width;

  Image result(result_width, result_height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  for (int y = 0; y < src_height; ++y) {
    for (int x = 0; x < src_width; ++x) {
      int src_index = y * src_width + x;

      int dst_x = src_height - 1 - y;
      int dst_y = x;
      int dst_index = dst_y * result_width + dst_x;

      dst[dst_index] = src[src_index];
    }
  }

  return result;
}

Image ImageTransformer::rotate90_right_parallel(const Image &image,
                                                int num_threads) {
  validate_threads(num_threads);

  int src_width = image.get_width();
  int src_height = image.get_height();

  int result_width = src_height;
  int result_height = src_width;

  Image result(result_width, result_height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  parallel_ranges(src_height, num_threads, [&](int start_y, int end_y) {
    for (int y = start_y; y < end_y; ++y) {
      for (int x = 0; x < src_width; ++x) {
        int src_index = y * src_width + x;

        int dst_x = src_height - 1 - y;
        int dst_y = x;
        int dst_index = dst_y * result_width + dst_x;

        dst[dst_index] = src[src_index];
      }
    }
  });

  return result;
}

Image ImageTransformer::rotate90_left_single(const Image &image) {
  int src_width = image.get_width();
  int src_height = image.get_height();

  int result_width = src_height;
  int result_height = src_width;

  Image result(result_width, result_height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  for (int y = 0; y < src_height; ++y) {
    for (int x = 0; x < src_width; ++x) {
      int src_index = y * src_width + x;

      int dst_x = y;
      int dst_y = src_width - 1 - x;
      int dst_index = dst_y * result_width + dst_x;

      dst[dst_index] = src[src_index];
    }
  }

  return result;
}

Image ImageTransformer::rotate90_left_parallel(const Image &image,
                                               int num_threads) {
  validate_threads(num_threads);

  int src_width = image.get_width();
  int src_height = image.get_height();

  int result_width = src_height;
  int result_height = src_width;

  Image result(result_width, result_height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  parallel_ranges(src_height, num_threads, [&](int start_y, int end_y) {
    for (int y = start_y; y < end_y; ++y) {
      for (int x = 0; x < src_width; ++x) {
        int src_index = y * src_width + x;

        int dst_x = y;
        int dst_y = src_width - 1 - x;
        int dst_index = dst_y * result_width + dst_x;

        dst[dst_index] = src[src_index];
      }
    }
  });

  return result;
}

bool ImageTransformer::are_equal(const Image &a, const Image &b) {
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