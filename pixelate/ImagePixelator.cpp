#include "ImagePixelator.h"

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

void validate_block_size(int block_size) {
  if (block_size <= 0) {
    throw std::logic_error("block_size должен быть положительным!");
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

Pixel calculate_block_average(const std::vector<Pixel> &src, int width,
                              int start_x, int start_y, int end_x, int end_y) {
  double sum_r = 0.0;
  double sum_g = 0.0;
  double sum_b = 0.0;

  int count = 0;

  for (int y = start_y; y < end_y; ++y) {
    int row_start = y * width;

    for (int x = start_x; x < end_x; ++x) {
      const Pixel &p = src[row_start + x];

      sum_r += p.r;
      sum_g += p.g;
      sum_b += p.b;

      ++count;
    }
  }

  if (count == 0) {
    return Pixel(0.0, 0.0, 0.0);
  }

  return Pixel(sum_r / count, sum_g / count, sum_b / count);
}

void fill_block(std::vector<Pixel> &dst, int width, int start_x, int start_y,
                int end_x, int end_y, const Pixel &color) {
  for (int y = start_y; y < end_y; ++y) {
    int row_start = y * width;

    for (int x = start_x; x < end_x; ++x) {
      dst[row_start + x] = color;
    }
  }
}

void process_block(const std::vector<Pixel> &src, std::vector<Pixel> &dst,
                   int width, int height, int block_size, int blocks_x,
                   int block_id) {
  int block_y = block_id / blocks_x;
  int block_x = block_id % blocks_x;

  int start_x = block_x * block_size;
  int start_y = block_y * block_size;

  int end_x = std::min(start_x + block_size, width);
  int end_y = std::min(start_y + block_size, height);

  Pixel average =
      calculate_block_average(src, width, start_x, start_y, end_x, end_y);

  fill_block(dst, width, start_x, start_y, end_x, end_y, average);
}

} // namespace

Image ImagePixelator::apply_single(const Image &image, int block_size) {
  validate_block_size(block_size);

  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  int blocks_x = (width + block_size - 1) / block_size;
  int blocks_y = (height + block_size - 1) / block_size;
  int total_blocks = blocks_x * blocks_y;

  for (int block_id = 0; block_id < total_blocks; ++block_id) {
    process_block(src, dst, width, height, block_size, blocks_x, block_id);
  }

  return result;
}

Image ImagePixelator::apply_parallel(const Image &image, int block_size,
                                     int num_threads) {
  validate_threads(num_threads);
  validate_block_size(block_size);

  int width = image.get_width();
  int height = image.get_height();

  Image result(width, height);

  const std::vector<Pixel> &src = image.pixels();
  std::vector<Pixel> &dst = result.pixels();

  int blocks_x = (width + block_size - 1) / block_size;
  int blocks_y = (height + block_size - 1) / block_size;
  int total_blocks = blocks_x * blocks_y;

  parallel_ranges(
      total_blocks, num_threads, [&](int start_block, int end_block) {
        for (int block_id = start_block; block_id < end_block; ++block_id) {
          process_block(src, dst, width, height, block_size, blocks_x,
                        block_id);
        }
      });

  return result;
}

bool ImagePixelator::are_equal(const Image &a, const Image &b) {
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