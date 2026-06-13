#ifndef IMAGE_H
#define IMAGE_H

#include "Pixel.h"

#include <stdexcept>
#include <vector>

class Image {
private:
  int width;
  int height;
  std::vector<Pixel> data;

public:
  Image();
  Image(int width, int height);

  int get_width() const;
  int get_height() const;

  bool inside(int x, int y) const;

  Pixel get(int x, int y) const;
  void set(int x, int y, const Pixel &pixel);

  const std::vector<Pixel> &pixels() const;
  std::vector<Pixel> &pixels();
};

#endif