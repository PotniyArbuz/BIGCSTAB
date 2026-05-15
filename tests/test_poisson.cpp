#include "../image/ImageIO.h"
#include "../mask/MaskLoader.h"
#include "../poisson/PoissonBlender.h"

#include <iostream>

int main() {
  try {
    Image source = ImageIO::load("source.png");
    Image target = ImageIO::load("target.png");
    Image mask_image = ImageIO::load("mask.png");

    Mask mask = MaskLoader::from_image(mask_image, 128.0);

    int offset_x = 50;
    int offset_y = 50;

    Image result =
        PoissonBlender::blend(source, target, mask, offset_x, offset_y);

    ImageIO::save_png("output/poisson_result.png", result);

    std::cout << "Poisson blending finished successfully.\n";
    std::cout << "Saved: output/poisson_result.png\n";
  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }

  return 0;
}