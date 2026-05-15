#include "Image.h"

Image::Image() : width(0), height(0) {}

Image::Image(int width_, int height_)
    : width(width_), height(height_), data(width_ * height_) {
  if (width_ <= 0 || height_ <= 0) {
    throw std::logic_error("Размеры изображения должны быть положительными!");
  }
}

int Image::get_width() const { return width; }

int Image::get_height() const { return height; }

bool Image::inside(int x, int y) const {
  return x >= 0 && x < width && y >= 0 && y < height;
}

Pixel Image::get(int x, int y) const {
  if (!inside(x, y)) {
    throw std::out_of_range("Координаты пикселя вне изображения!");
  }

  return data[y * width + x];
}

void Image::set(int x, int y, const Pixel &pixel) {
  if (!inside(x, y)) {
    throw std::out_of_range("Координаты пикселя вне изображения!");
  }

  data[y * width + x] = pixel;
}