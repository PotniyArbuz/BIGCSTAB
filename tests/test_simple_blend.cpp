#include "../image/ImageIO.h"
#include "../mask/MaskLoader.h"
#include "../simple/SimpleBlender.h"

#include <iostream>

int main() {
  try {
    Image source = ImageIO::load("source.png");
    Image target = ImageIO::load("target.png");
    Image mask_image = ImageIO::load("mask.png");

    Mask mask = MaskLoader::from_image(mask_image, 128.0);

    int offset_x = 0;
    int offset_y = 0;

    Image result =
        SimpleBlender::blend(source, target, mask, offset_x, offset_y);

    ImageIO::save_png("output/simple_result.png", result);

    std::cout << "Simple blending finished successfully.\n";
    std::cout << "Saved: output/simple_result.png\n";
  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }

  return 0;
}