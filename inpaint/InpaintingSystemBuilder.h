#ifndef INPAINTING_SYSTEM_BUILDER_H
#define INPAINTING_SYSTEM_BUILDER_H

#include "../image/Image.h"
#include "../mask/Mask.h"
#include "../solver/SparseMatrixCSR.h"

#include <vector>

struct InpaintingSystem {
  SparseMatrixCSR<double> A;

  std::vector<double> br;
  std::vector<double> bg;
  std::vector<double> bb;

  std::vector<int> x_coords;
  std::vector<int> y_coords;

  InpaintingSystem(const SparseMatrixCSR<double> &A_,
                   const std::vector<double> &br_,
                   const std::vector<double> &bg_,
                   const std::vector<double> &bb_,
                   const std::vector<int> &x_coords_,
                   const std::vector<int> &y_coords_);

  int size() const;
};

class InpaintingSystemBuilder {
public:
  static InpaintingSystem build(const Image &image, const Mask &mask);
};

#endif