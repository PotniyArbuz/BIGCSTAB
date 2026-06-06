#include "../image/ImageIO.h"
#include "../mask/MaskLoader.h"
#include "../poisson/PoissonBlender.h"
#include "../postprocess/FeatherBlender.h"
#include "../simple/SimpleBlender.h"

#include <chrono>
#include <iostream>

namespace {

template <typename Func> double measure_ms(Func func) {
  auto start = std::chrono::high_resolution_clock::now();

  func();

  auto finish = std::chrono::high_resolution_clock::now();

  std::chrono::duration<double, std::milli> elapsed = finish - start;

  return elapsed.count();
}

} // namespace

int main() {
  try {
    Image source = ImageIO::load("source.png");
    Image target = ImageIO::load("target.png");
    Image mask_image = ImageIO::load("mask.png");

    Mask mask = MaskLoader::from_image(mask_image, 2.0);

    int offset_x = 0;
    int offset_y = 0;

    int feather_radius = 40;
    int num_threads = 4;

    double eps = 1e-5;
    long long iter_max = 3000;

    std::cout << "Running simple copy-paste...\n";

    Image simple_result =
        SimpleBlender::blend(source, target, mask, offset_x, offset_y);

    ImageIO::save_png("output/simple_result.png", simple_result);

    std::cout << "Saved: output/simple_result.png\n";

    std::cout << "\nRunning Poisson blending...\n";

    Image poisson_result = PoissonBlender::blend(
        source, target, mask, offset_x, offset_y, eps, iter_max, num_threads);

    ImageIO::save_png("output/poisson_raw.png", poisson_result);

    std::cout << "Saved: output/poisson_raw.png\n";

    Image feather_seq;
    Image feather_parallel;

    std::cout << "\nRunning sequential feathering...\n";

    double seq_ms = measure_ms([&]() {
      feather_seq = FeatherBlender::apply_sequential(
          target, poisson_result, mask, offset_x, offset_y, feather_radius);
    });

    ImageIO::save_png("output/poisson_feather_seq.png", feather_seq);

    std::cout << "Saved: output/poisson_feather_seq.png\n";
    std::cout << "Sequential feathering time: " << seq_ms << " ms\n";

    std::cout << "\nRunning parallel feathering...\n";

    double parallel_ms = measure_ms([&]() {
      feather_parallel =
          FeatherBlender::apply_parallel(target, poisson_result, mask, offset_x,
                                         offset_y, feather_radius, num_threads);
    });

    ImageIO::save_png("output/poisson_feather_parallel.png", feather_parallel);

    std::cout << "Saved: output/poisson_feather_parallel.png\n";
    std::cout << "Parallel feathering time: " << parallel_ms << " ms\n";

    std::cout << "\nComparison:\n";

    if (parallel_ms < seq_ms) {
      std::cout << "Parallel feathering is faster.\n";
      std::cout << "Speedup: " << seq_ms / parallel_ms << "x\n";
    } else {
      std::cout << "Sequential feathering is faster.\n";
      std::cout << "Speedup: " << parallel_ms / seq_ms << "x\n";
    }

    std::cout << "\nResults to compare visually:\n";
    std::cout << "output/simple_result.png\n";
    std::cout << "output/poisson_raw.png\n";
    std::cout << "output/poisson_feather_parallel.png\n";

  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }

  return 0;
}