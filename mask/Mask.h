#ifndef MASK_H
#define MASK_H

#include <stdexcept>
#include <vector>

class Mask {
private:
  int width;
  int height;
  std::vector<bool> data;

public:
  Mask();
  Mask(int width, int height);

  int get_width() const;
  int get_height() const;

  bool inside(int x, int y) const;

  bool contains(int x, int y) const;
  void set(int x, int y, bool value);

  int count_inside_pixels() const;
};

#endif