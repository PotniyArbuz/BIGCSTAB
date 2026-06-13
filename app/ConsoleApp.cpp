#include "../cartoon/CartoonEffect.h"
#include "../color/ImageColorCorrector.h"
#include "../image/ImageIO.h"
#include "../inpaint/PoissonInpainter.h"
#include "../mask/MaskLoader.h"
#include "../pixelate/ImagePixelator.h"
#include "../poisson/PoissonBlender.h"
#include "../simple/SimpleBlender.h"
#include "../swirl/ImageSwirler.h"
#include "../transform/ImageTransformer.h"
#include "../watermark/ImageWatermarker.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

template <typename Func> double measure_ms(Func func) {
  auto start = std::chrono::high_resolution_clock::now();

  func();

  auto finish = std::chrono::high_resolution_clock::now();

  std::chrono::duration<double, std::milli> elapsed = finish - start;

  return elapsed.count();
}

void ensure_parent_directory(const std::string &path) {
  std::filesystem::path p(path);
  std::filesystem::path parent = p.parent_path();

  if (!parent.empty()) {
    std::filesystem::create_directories(parent);
  }
}

double max_pixel_difference(const Image &a, const Image &b) {
  if (a.get_width() != b.get_width() || a.get_height() != b.get_height()) {
    return std::numeric_limits<double>::infinity();
  }

  const std::vector<Pixel> &pa = a.pixels();
  const std::vector<Pixel> &pb = b.pixels();

  if (pa.size() != pb.size()) {
    return std::numeric_limits<double>::infinity();
  }

  double max_diff = 0.0;

  for (size_t i = 0; i < pa.size(); ++i) {
    double dr = std::fabs(pa[i].r - pb[i].r);
    double dg = std::fabs(pa[i].g - pb[i].g);
    double db = std::fabs(pa[i].b - pb[i].b);

    if (dr > max_diff) {
      max_diff = dr;
    }

    if (dg > max_diff) {
      max_diff = dg;
    }

    if (db > max_diff) {
      max_diff = db;
    }
  }

  return max_diff;
}

void print_usage() {
  std::cout << "Usage:\n";
  std::cout << "\n";

  std::cout << "Blend simple mode:\n";
  std::cout << "  poisson_editor.exe blend simple <threads> <source.png> "
               "<target.png> <mask.png> <output.png> <offset_x> <offset_y>\n";
  std::cout << "\n";

  std::cout << "Blend poisson mode:\n";
  std::cout << "  poisson_editor.exe blend poisson <threads> <source.png> "
               "<target.png> <mask.png> <output.png> <offset_x> <offset_y>\n";
  std::cout << "\n";

  std::cout << "Inpaint mode:\n";
  std::cout << "  poisson_editor.exe inpaint <threads> <input.png> <mask.png> "
               "<output.png>\n";
  std::cout << "\n";

  std::cout << "Transform mode:\n";
  std::cout
      << "  poisson_editor.exe transform <operation> <threads> <input.png> "
         "<output.png>\n";
  std::cout << "\n";

  std::cout << "Transform operations:\n";
  std::cout << "  mirror_h      horizontal mirror\n";
  std::cout << "  mirror_v      vertical mirror\n";
  std::cout << "  rotate_right  rotate 90 degrees clockwise\n";
  std::cout << "  rotate_left   rotate 90 degrees counterclockwise\n";
  std::cout << "\n";

  std::cout << "Color correction mode:\n";
  std::cout << "  poisson_editor.exe color <operation> <threads> <input.png> "
               "<output.png> <value>\n";
  std::cout << "\n";

  std::cout << "Color operations:\n";
  std::cout << "  brightness   value: -255..255, example: 30\n";
  std::cout << "  contrast     value: 1.0 no change, example: 1.25\n";
  std::cout << "  gamma        value: 1.0 no change, example: 0.8 or 1.2\n";
  std::cout << "  saturation   value: 1.0 no change, example: 1.5\n";
  std::cout << "  temperature  value: -100..100, example: 25\n";
  std::cout << "  grayscale    value is ignored, use 0\n";
  std::cout << "  invert       value is ignored, use 0\n";
  std::cout << "\n";

  std::cout << "Cartoon effect mode:\n";
  std::cout
      << "  poisson_editor.exe cartoon <threads> <input.png> <output.png> "
         "<color_levels> <blur_radius> <edge_threshold>\n";
  std::cout << "\n";

  std::cout << "Cartoon parameters:\n";
  std::cout << "  color_levels    example: 4, 8, 16\n";
  std::cout << "  blur_radius     example: 1, 2, 3\n";
  std::cout << "  edge_threshold  example: 40, 80, 120\n";
  std::cout << "\n";

  std::cout << "Pixelate mode:\n";
  std::cout << "  poisson_editor.exe pixelate <threads> <input.png> "
               "<output.png> <block_size>\n";
  std::cout << "\n";

  std::cout << "Pixelate parameters:\n";
  std::cout << "  block_size  example: 4, 8, 16, 32, 64\n";
  std::cout << "\n";

  std::cout << "Swirl mode:\n";
  std::cout << "  poisson_editor.exe swirl <threads> <input.png> "
               "<output.png> <strength>\n";
  std::cout << "\n";

  std::cout << "Swirl parameters:\n";
  std::cout << "  strength  example: 1.0, 2.5, 5.0, -2.5\n";
  std::cout << "\n";

  std::cout << "Watermark mode:\n";
  std::cout << "  poisson_editor.exe watermark <threads> <input.png> "
               "<watermark.png> <output.png> <x> <y> <opacity>\n";
  std::cout << "\n";

  std::cout << "Watermark parameters:\n";
  std::cout << "  x y      top-left position of watermark\n";
  std::cout << "  opacity  0.0..1.0, example: 0.25\n";
  std::cout << "\n";

  std::cout << "Examples:\n";
  std::cout
      << "  poisson_editor.exe blend simple 4 source.png target.png mask.png "
         "output/blend_simple.png 0 0\n";
  std::cout
      << "  poisson_editor.exe blend poisson 4 source.png target.png mask.png "
         "output/blend_poisson.png 0 0\n";

  std::cout << "  poisson_editor.exe inpaint 4 input.png mask.png "
               "output/inpaint_result.png\n";

  std::cout << "  poisson_editor.exe transform mirror_h 4 input.png "
               "output/mirror_h.png\n";
  std::cout << "  poisson_editor.exe transform mirror_v 4 input.png "
               "output/mirror_v.png\n";
  std::cout << "  poisson_editor.exe transform rotate_right 4 input.png "
               "output/rotate_right.png\n";
  std::cout << "  poisson_editor.exe transform rotate_left 4 input.png "
               "output/rotate_left.png\n";

  std::cout << "  poisson_editor.exe color brightness 4 input.png "
               "output/brightness.png 30\n";
  std::cout << "  poisson_editor.exe color contrast 4 input.png "
               "output/contrast.png 1.25\n";
  std::cout << "  poisson_editor.exe color gamma 4 input.png "
               "output/gamma.png 0.8\n";
  std::cout << "  poisson_editor.exe color saturation 4 input.png "
               "output/saturation.png 1.5\n";
  std::cout << "  poisson_editor.exe color temperature 4 input.png "
               "output/temperature.png 25\n";
  std::cout << "  poisson_editor.exe color grayscale 4 input.png "
               "output/grayscale.png 0\n";
  std::cout << "  poisson_editor.exe color invert 4 input.png "
               "output/invert.png 0\n";

  std::cout << "  poisson_editor.exe cartoon 4 input.png "
               "output/cartoon.png 8 2 80\n";

  std::cout << "  poisson_editor.exe pixelate 4 input.png "
               "output/pixelate.png 16\n";

  std::cout << "  poisson_editor.exe swirl 4 input.png "
               "output/swirl.png 2.5\n";

  std::cout << "  poisson_editor.exe watermark 4 input.png logo.png "
               "output/watermark.png 50 50 0.35\n";
}

void validate_threads(int threads) {
  if (threads <= 0) {
    throw std::logic_error("Количество потоков должно быть положительным!");
  }
}

void validate_block_size(int block_size) {
  if (block_size <= 0) {
    throw std::logic_error("block_size должен быть положительным!");
  }
}

void validate_opacity(double opacity) {
  if (opacity < 0.0 || opacity > 1.0) {
    throw std::logic_error("opacity должен быть в диапазоне 0.0..1.0!");
  }
}

} // namespace

int main(int argc, char **argv) {
  try {
    if (argc < 2) {
      print_usage();
      return 0;
    }

    std::string mode = argv[1];

    double eps = 1e-5;
    long long iter_max = 3000;

    if (mode == "blend") {
      if (argc < 3) {
        print_usage();
        return 1;
      }

      std::string blend_mode = argv[2];

      if (blend_mode == "simple") {
        if (argc < 10) {
          print_usage();
          return 1;
        }

        int threads = std::stoi(argv[3]);

        std::string source_path = argv[4];
        std::string target_path = argv[5];
        std::string mask_path = argv[6];
        std::string output_path = argv[7];

        int offset_x = std::stoi(argv[8]);
        int offset_y = std::stoi(argv[9]);

        validate_threads(threads);
        ensure_parent_directory(output_path);

        std::cout << "Mode: blend simple\n";
        std::cout << "Threads: " << threads << "\n";
        std::cout << "Source: " << source_path << "\n";
        std::cout << "Target: " << target_path << "\n";
        std::cout << "Mask: " << mask_path << "\n";
        std::cout << "Output: " << output_path << "\n";
        std::cout << "Offset: " << offset_x << ", " << offset_y << "\n";

        Image source = ImageIO::load(source_path);
        Image target = ImageIO::load(target_path);
        Image mask_image = ImageIO::load(mask_path);

        Mask mask = MaskLoader::from_image(mask_image, 128.0);

        std::cout << "Source size: " << source.get_width() << " x "
                  << source.get_height() << "\n";
        std::cout << "Target size: " << target.get_width() << " x "
                  << target.get_height() << "\n";
        std::cout << "Mask pixels: " << mask.count_inside_pixels() << "\n";

        Image simple_result;

        double simple_ms = measure_ms([&]() {
          simple_result = SimpleBlender::blend_parallel(
              source, target, mask, offset_x, offset_y, threads);
        });

        ImageIO::save_png(output_path, simple_result);

        std::cout << "Saved: " << output_path << "\n";
        std::cout << "Simple time: " << simple_ms << " ms\n";

      } else if (blend_mode == "poisson") {
        if (argc < 10) {
          print_usage();
          return 1;
        }

        int threads = std::stoi(argv[3]);

        std::string source_path = argv[4];
        std::string target_path = argv[5];
        std::string mask_path = argv[6];
        std::string output_path = argv[7];

        int offset_x = std::stoi(argv[8]);
        int offset_y = std::stoi(argv[9]);

        validate_threads(threads);
        ensure_parent_directory(output_path);

        std::cout << "Mode: blend poisson\n";
        std::cout << "Threads: " << threads << "\n";
        std::cout << "Source: " << source_path << "\n";
        std::cout << "Target: " << target_path << "\n";
        std::cout << "Mask: " << mask_path << "\n";
        std::cout << "Output: " << output_path << "\n";
        std::cout << "Offset: " << offset_x << ", " << offset_y << "\n";

        Image source = ImageIO::load(source_path);
        Image target = ImageIO::load(target_path);
        Image mask_image = ImageIO::load(mask_path);

        Mask mask = MaskLoader::from_image(mask_image, 128.0);

        std::cout << "Source size: " << source.get_width() << " x "
                  << source.get_height() << "\n";
        std::cout << "Target size: " << target.get_width() << " x "
                  << target.get_height() << "\n";
        std::cout << "Mask pixels: " << mask.count_inside_pixels() << "\n";

        Image poisson_single_result;
        Image poisson_parallel_result;

        double poisson_single_ms = measure_ms([&]() {
          poisson_single_result = PoissonBlender::blend(
              source, target, mask, offset_x, offset_y, eps, iter_max, 1);
        });

        double poisson_parallel_ms = measure_ms([&]() {
          poisson_parallel_result = PoissonBlender::blend(
              source, target, mask, offset_x, offset_y, eps, iter_max, threads);
        });

        double max_diff = max_pixel_difference(poisson_single_result,
                                               poisson_parallel_result);

        ImageIO::save_png(output_path, poisson_parallel_result);

        std::cout << "Saved: " << output_path << "\n";
        std::cout << "Max pixel difference: " << max_diff << "\n";
        std::cout << "Poisson single-thread time: " << poisson_single_ms
                  << " ms\n";
        std::cout << "Poisson parallel time: " << poisson_parallel_ms
                  << " ms\n";

        if (poisson_parallel_ms > 0.0) {
          std::cout << "Poisson speedup: "
                    << poisson_single_ms / poisson_parallel_ms << "x\n";
        }

      } else {
        throw std::logic_error(
            "Неизвестный blend mode. Используй: simple или poisson.");
      }

    } else if (mode == "inpaint") {
      if (argc < 6) {
        print_usage();
        return 1;
      }

      int threads = std::stoi(argv[2]);

      std::string input_path = argv[3];
      std::string mask_path = argv[4];
      std::string output_path = argv[5];

      validate_threads(threads);
      ensure_parent_directory(output_path);

      std::cout << "Mode: inpaint\n";
      std::cout << "Threads: " << threads << "\n";
      std::cout << "Input: " << input_path << "\n";
      std::cout << "Mask: " << mask_path << "\n";
      std::cout << "Output: " << output_path << "\n";

      Image image = ImageIO::load(input_path);
      Image mask_image = ImageIO::load(mask_path);

      Mask mask = MaskLoader::from_image(mask_image, 128.0);

      std::cout << "Input size: " << image.get_width() << " x "
                << image.get_height() << "\n";
      std::cout << "Mask pixels: " << mask.count_inside_pixels() << "\n";

      Image result;

      double inpaint_ms = measure_ms([&]() {
        result = PoissonInpainter::inpaint(image, mask, eps, iter_max, threads);
      });

      ImageIO::save_png(output_path, result);

      std::cout << "Saved: " << output_path << "\n";
      std::cout << "Inpaint time: " << inpaint_ms << " ms\n";

    } else if (mode == "transform") {
      if (argc < 6) {
        print_usage();
        return 1;
      }

      std::string operation = argv[2];
      int threads = std::stoi(argv[3]);
      std::string input_path = argv[4];
      std::string output_path = argv[5];

      validate_threads(threads);
      ensure_parent_directory(output_path);

      std::cout << "Mode: transform\n";
      std::cout << "Operation: " << operation << "\n";
      std::cout << "Threads: " << threads << "\n";
      std::cout << "Input: " << input_path << "\n";
      std::cout << "Output: " << output_path << "\n";

      Image input = ImageIO::load(input_path);

      std::cout << "Input size: " << input.get_width() << " x "
                << input.get_height() << "\n";

      Image single_result;
      Image parallel_result;

      double single_ms = 0.0;
      double parallel_ms = 0.0;

      if (operation == "mirror_h") {
        single_ms = measure_ms([&]() {
          single_result = ImageTransformer::mirror_horizontal_single(input);
        });

        parallel_ms = measure_ms([&]() {
          parallel_result =
              ImageTransformer::mirror_horizontal_parallel(input, threads);
        });

      } else if (operation == "mirror_v") {
        single_ms = measure_ms([&]() {
          single_result = ImageTransformer::mirror_vertical_single(input);
        });

        parallel_ms = measure_ms([&]() {
          parallel_result =
              ImageTransformer::mirror_vertical_parallel(input, threads);
        });

      } else if (operation == "rotate_right") {
        single_ms = measure_ms([&]() {
          single_result = ImageTransformer::rotate90_right_single(input);
        });

        parallel_ms = measure_ms([&]() {
          parallel_result =
              ImageTransformer::rotate90_right_parallel(input, threads);
        });

      } else if (operation == "rotate_left") {
        single_ms = measure_ms([&]() {
          single_result = ImageTransformer::rotate90_left_single(input);
        });

        parallel_ms = measure_ms([&]() {
          parallel_result =
              ImageTransformer::rotate90_left_parallel(input, threads);
        });

      } else {
        throw std::logic_error(
            "Неизвестная transform operation. Используй: mirror_h, mirror_v, "
            "rotate_right, rotate_left.");
      }

      bool correct =
          ImageTransformer::are_equal(single_result, parallel_result);

      if (!correct) {
        throw std::logic_error(
            "Ошибка: однопоточный и многопоточный результаты отличаются!");
      }

      ImageIO::save_png(output_path, parallel_result);

      std::cout << "Saved: " << output_path << "\n";
      std::cout << "Correctness: OK, single result == parallel result\n";
      std::cout << "Single-thread time: " << single_ms << " ms\n";
      std::cout << "Parallel time: " << parallel_ms << " ms\n";

      if (parallel_ms > 0.0) {
        std::cout << "Speedup: " << single_ms / parallel_ms << "x\n";
      }

    } else if (mode == "color") {
      if (argc < 7) {
        print_usage();
        return 1;
      }

      std::string operation = argv[2];
      int threads = std::stoi(argv[3]);
      std::string input_path = argv[4];
      std::string output_path = argv[5];
      double value = std::stod(argv[6]);

      validate_threads(threads);
      ensure_parent_directory(output_path);

      std::cout << "Mode: color\n";
      std::cout << "Operation: " << operation << "\n";
      std::cout << "Threads: " << threads << "\n";
      std::cout << "Input: " << input_path << "\n";
      std::cout << "Output: " << output_path << "\n";
      std::cout << "Value: " << value << "\n";

      Image input = ImageIO::load(input_path);

      std::cout << "Input size: " << input.get_width() << " x "
                << input.get_height() << "\n";

      Image single_result;
      Image parallel_result;

      double single_ms = measure_ms([&]() {
        single_result =
            ImageColorCorrector::apply_single(input, operation, value);
      });

      double parallel_ms = measure_ms([&]() {
        parallel_result = ImageColorCorrector::apply_parallel(input, operation,
                                                              value, threads);
      });

      bool correct =
          ImageColorCorrector::are_equal(single_result, parallel_result);

      if (!correct) {
        throw std::logic_error(
            "Ошибка: однопоточный и многопоточный результаты отличаются!");
      }

      ImageIO::save_png(output_path, parallel_result);

      std::cout << "Saved: " << output_path << "\n";
      std::cout << "Correctness: OK, single result == parallel result\n";
      std::cout << "Single-thread time: " << single_ms << " ms\n";
      std::cout << "Parallel time: " << parallel_ms << " ms\n";

      if (parallel_ms > 0.0) {
        std::cout << "Speedup: " << single_ms / parallel_ms << "x\n";
      }

    } else if (mode == "cartoon") {
      if (argc < 8) {
        print_usage();
        return 1;
      }

      int threads = std::stoi(argv[2]);
      std::string input_path = argv[3];
      std::string output_path = argv[4];
      int color_levels = std::stoi(argv[5]);
      int blur_radius = std::stoi(argv[6]);
      double edge_threshold = std::stod(argv[7]);

      validate_threads(threads);
      ensure_parent_directory(output_path);

      std::cout << "Mode: cartoon\n";
      std::cout << "Threads: " << threads << "\n";
      std::cout << "Input: " << input_path << "\n";
      std::cout << "Output: " << output_path << "\n";
      std::cout << "Color levels: " << color_levels << "\n";
      std::cout << "Blur radius: " << blur_radius << "\n";
      std::cout << "Edge threshold: " << edge_threshold << "\n";

      Image input = ImageIO::load(input_path);

      std::cout << "Input size: " << input.get_width() << " x "
                << input.get_height() << "\n";

      Image single_result;
      Image parallel_result;

      double single_ms = measure_ms([&]() {
        single_result = CartoonEffect::apply_single(
            input, color_levels, blur_radius, edge_threshold);
      });

      double parallel_ms = measure_ms([&]() {
        parallel_result = CartoonEffect::apply_parallel(
            input, color_levels, blur_radius, edge_threshold, threads);
      });

      bool correct = CartoonEffect::are_equal(single_result, parallel_result);

      if (!correct) {
        throw std::logic_error(
            "Ошибка: однопоточный и многопоточный результаты отличаются!");
      }

      ImageIO::save_png(output_path, parallel_result);

      std::cout << "Saved: " << output_path << "\n";
      std::cout << "Correctness: OK, single result == parallel result\n";
      std::cout << "Single-thread time: " << single_ms << " ms\n";
      std::cout << "Parallel time: " << parallel_ms << " ms\n";

      if (parallel_ms > 0.0) {
        std::cout << "Speedup: " << single_ms / parallel_ms << "x\n";
      }

    } else if (mode == "pixelate") {
      if (argc < 6) {
        print_usage();
        return 1;
      }

      int threads = std::stoi(argv[2]);
      std::string input_path = argv[3];
      std::string output_path = argv[4];
      int block_size = std::stoi(argv[5]);

      validate_threads(threads);
      validate_block_size(block_size);
      ensure_parent_directory(output_path);

      std::cout << "Mode: pixelate\n";
      std::cout << "Threads: " << threads << "\n";
      std::cout << "Input: " << input_path << "\n";
      std::cout << "Output: " << output_path << "\n";
      std::cout << "Block size: " << block_size << "\n";

      Image input = ImageIO::load(input_path);

      std::cout << "Input size: " << input.get_width() << " x "
                << input.get_height() << "\n";

      Image single_result;
      Image parallel_result;

      double single_ms = measure_ms([&]() {
        single_result = ImagePixelator::apply_single(input, block_size);
      });

      double parallel_ms = measure_ms([&]() {
        parallel_result =
            ImagePixelator::apply_parallel(input, block_size, threads);
      });

      bool correct = ImagePixelator::are_equal(single_result, parallel_result);

      if (!correct) {
        throw std::logic_error(
            "Ошибка: однопоточный и многопоточный результаты отличаются!");
      }

      ImageIO::save_png(output_path, parallel_result);

      std::cout << "Saved: " << output_path << "\n";
      std::cout << "Correctness: OK, single result == parallel result\n";
      std::cout << "Single-thread time: " << single_ms << " ms\n";
      std::cout << "Parallel time: " << parallel_ms << " ms\n";

      if (parallel_ms > 0.0) {
        std::cout << "Speedup: " << single_ms / parallel_ms << "x\n";
      }

    } else if (mode == "swirl") {
      if (argc < 6) {
        print_usage();
        return 1;
      }

      int threads = std::stoi(argv[2]);
      std::string input_path = argv[3];
      std::string output_path = argv[4];
      double strength = std::stod(argv[5]);

      validate_threads(threads);
      ensure_parent_directory(output_path);

      std::cout << "Mode: swirl\n";
      std::cout << "Threads: " << threads << "\n";
      std::cout << "Input: " << input_path << "\n";
      std::cout << "Output: " << output_path << "\n";
      std::cout << "Strength: " << strength << "\n";

      Image input = ImageIO::load(input_path);

      std::cout << "Input size: " << input.get_width() << " x "
                << input.get_height() << "\n";

      Image single_result;
      Image parallel_result;

      double single_ms = measure_ms([&]() {
        single_result = ImageSwirler::apply_single(input, strength);
      });

      double parallel_ms = measure_ms([&]() {
        parallel_result =
            ImageSwirler::apply_parallel(input, strength, threads);
      });

      bool correct = ImageSwirler::are_equal(single_result, parallel_result);

      if (!correct) {
        throw std::logic_error(
            "Ошибка: однопоточный и многопоточный результаты отличаются!");
      }

      ImageIO::save_png(output_path, parallel_result);

      std::cout << "Saved: " << output_path << "\n";
      std::cout << "Correctness: OK, single result == parallel result\n";
      std::cout << "Single-thread time: " << single_ms << " ms\n";
      std::cout << "Parallel time: " << parallel_ms << " ms\n";

      if (parallel_ms > 0.0) {
        std::cout << "Speedup: " << single_ms / parallel_ms << "x\n";
      }

    } else if (mode == "watermark") {
      if (argc < 9) {
        print_usage();
        return 1;
      }

      int threads = std::stoi(argv[2]);
      std::string input_path = argv[3];
      std::string watermark_path = argv[4];
      std::string output_path = argv[5];
      int offset_x = std::stoi(argv[6]);
      int offset_y = std::stoi(argv[7]);
      double opacity = std::stod(argv[8]);

      validate_threads(threads);
      validate_opacity(opacity);
      ensure_parent_directory(output_path);

      std::cout << "Mode: watermark\n";
      std::cout << "Threads: " << threads << "\n";
      std::cout << "Input: " << input_path << "\n";
      std::cout << "Watermark: " << watermark_path << "\n";
      std::cout << "Output: " << output_path << "\n";
      std::cout << "Offset: " << offset_x << ", " << offset_y << "\n";
      std::cout << "Opacity: " << opacity << "\n";

      Image input = ImageIO::load(input_path);
      Image watermark = ImageIO::load(watermark_path);

      std::cout << "Input size: " << input.get_width() << " x "
                << input.get_height() << "\n";
      std::cout << "Watermark size: " << watermark.get_width() << " x "
                << watermark.get_height() << "\n";

      Image single_result;
      Image parallel_result;

      double single_ms = measure_ms([&]() {
        single_result = ImageWatermarker::apply_single(
            input, watermark, offset_x, offset_y, opacity);
      });

      double parallel_ms = measure_ms([&]() {
        parallel_result = ImageWatermarker::apply_parallel(
            input, watermark, offset_x, offset_y, opacity, threads);
      });

      bool correct =
          ImageWatermarker::are_equal(single_result, parallel_result);

      if (!correct) {
        throw std::logic_error(
            "Ошибка: однопоточный и многопоточный результаты отличаются!");
      }

      ImageIO::save_png(output_path, parallel_result);

      std::cout << "Saved: " << output_path << "\n";
      std::cout << "Correctness: OK, single result == parallel result\n";
      std::cout << "Single-thread time: " << single_ms << " ms\n";
      std::cout << "Parallel time: " << parallel_ms << " ms\n";

      if (parallel_ms > 0.0) {
        std::cout << "Speedup: " << single_ms / parallel_ms << "x\n";
      }

    } else {
      throw std::logic_error("Неизвестный режим: " + mode);
    }

  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }

  return 0;
}