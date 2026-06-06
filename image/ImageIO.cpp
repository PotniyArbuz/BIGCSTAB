#include "ImageIO.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include "../external/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../external/stb_image_write.h"

namespace {
unsigned char clamp_to_byte(double value) {
  if (value < 0.0) {
    return 0;
  }

  if (value > 255.0) {
    return 255;
  }

  return static_cast<unsigned char>(value + 0.5);
}
} // namespace

Image ImageIO::load(const std::string &filename) {
  int width = 0;
  int height = 0;
  int channels = 0;
  unsigned char *raw_data =
      stbi_load(filename.c_str(), &width, &height, &channels, 3);

  if (!raw_data) {
    throw std::logic_error("Не удалось загрузить изображение: " + filename);
  }

  Image image(width, height);

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      int index = (y * width + x) * 3;

      Pixel p;
      p.r = raw_data[index + 0];
      p.g = raw_data[index + 1];
      p.b = raw_data[index + 2];

      image.set(x, y, p);
    }
  }

  stbi_image_free(raw_data);

  return image;
}

void ImageIO::save_png(const std::string &filename, const Image &image) {
  int width = image.get_width();
  int height = image.get_height();

  std::vector<unsigned char> raw_data(width * height * 3);

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      Pixel p = image.get(x, y);

      int index = (y * width + x) * 3;

      raw_data[index + 0] = clamp_to_byte(p.r);
      raw_data[index + 1] = clamp_to_byte(p.g);
      raw_data[index + 2] = clamp_to_byte(p.b);
    }
  }

  int stride = width * 3;

  int ok = stbi_write_png(filename.c_str(), width, height, 3, raw_data.data(),
                          stride);

  if (ok == 0) {
    throw std::logic_error("Не удалось сохранить изображение: " + filename);
  }
}