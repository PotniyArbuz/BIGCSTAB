#ifndef IMAGE_IO_H
#define IMAGE_IO_H

#include "Image.h"
#include <string>

class ImageIO {
public:
  static Image load(const std::string &filename);
  static void save_png(const std::string &filename, const Image &image);
};

#endif