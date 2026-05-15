#ifndef PIXEL_H
#define PIXEL_H

struct Pixel {
  double r = 0.0;
  double g = 0.0;
  double b = 0.0;

  Pixel() = default;

  Pixel(double r_, double g_, double b_) : r(r_), g(g_), b(b_) {}
};

#endif