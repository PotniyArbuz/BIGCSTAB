#ifndef LINEAR_SYSTEM_BUILDER_H
#define LINEAR_SYSTEM_BUILDER_H

#include "../image/Image.h"
#include "../mask/Mask.h"
#include "../solver/SparseMatrixCSR.h"

#include <vector>

struct LinearSystem {
  SparseMatrixCSR<double> A;

  std::vector<double> br;
  std::vector<double> bg;
  std::vector<double> bb;

  std::vector<int> target_x;
  std::vector<int> target_y;

  LinearSystem(const SparseMatrixCSR<double> &A_,
               const std::vector<double> &br_, const std::vector<double> &bg_,
               const std::vector<double> &bb_,
               const std::vector<int> &target_x_,
               const std::vector<int> &target_y_);

  int size() const;
};

class LinearSystemBuilder {
public:
  static LinearSystem build(const Image &source, const Image &target,
                            const Mask &mask, int offset_x = 0,
                            int offset_y = 0);
};

#endif