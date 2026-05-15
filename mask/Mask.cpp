#include "Mask.h"

Mask::Mask() : width(0), height(0) {}

Mask::Mask(int width_, int height_)
    : width(width_), height(height_), data(width_ * height_, false) {
  if (width_ <= 0 || height_ <= 0) {
    throw std::logic_error("Размеры маски должны быть положительными!");
  }
}

int Mask::get_width() const { return width; }

int Mask::get_height() const { return height; }

bool Mask::inside(int x, int y) const {
  return x >= 0 && x < width && y >= 0 && y < height;
}

bool Mask::contains(int x, int y) const {
  if (!inside(x, y)) {
    return false;
  }

  return data[y * width + x];
}

void Mask::set(int x, int y, bool value) {
  if (!inside(x, y)) {
    throw std::out_of_range("Координаты маски вне диапазона!");
  }

  data[y * width + x] = value;
}

int Mask::count_inside_pixels() const {
  int count = 0;

  for (bool value : data) {
    if (value) {
      ++count;
    }
  }

  return count;
}