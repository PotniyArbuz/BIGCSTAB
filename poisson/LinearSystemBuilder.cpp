#include "LinearSystemBuilder.h"

#include <stdexcept>
#include <string>

namespace {

const int DX[4] = {1, -1, 0, 0};
const int DY[4] = {0, 0, 1, -1};

double channel_value(const Pixel &p, int channel) {
  if (channel == 0) {
    return p.r;
  }

  if (channel == 1) {
    return p.g;
  }

  return p.b;
}

void add_rhs_value(std::vector<double> &br, std::vector<double> &bg,
                   std::vector<double> &bb, int row, const Pixel &p) {
  br[row] += p.r;
  bg[row] += p.g;
  bb[row] += p.b;
}

void add_gradient_value(std::vector<double> &br, std::vector<double> &bg,
                        std::vector<double> &bb, int row, const Pixel &center,
                        const Pixel &neighbor) {
  br[row] += center.r - neighbor.r;
  bg[row] += center.g - neighbor.g;
  bb[row] += center.b - neighbor.b;
}

} // namespace

LinearSystem::LinearSystem(const SparseMatrixCSR<double> &A_,
                           const std::vector<double> &br_,
                           const std::vector<double> &bg_,
                           const std::vector<double> &bb_,
                           const std::vector<int> &target_x_,
                           const std::vector<int> &target_y_)
    : A(A_), br(br_), bg(bg_), bb(bb_), target_x(target_x_),
      target_y(target_y_) {}

int LinearSystem::size() const { return static_cast<int>(br.size()); }

LinearSystem LinearSystemBuilder::build(const Image &source,
                                        const Image &target, const Mask &mask,
                                        int offset_x, int offset_y) {
  if (source.get_width() != mask.get_width() ||
      source.get_height() != mask.get_height()) {
    throw std::logic_error("Размер source должен совпадать с размером mask!");
  }

  int width = mask.get_width();
  int height = mask.get_height();

  std::vector<int> id(width * height, -1);
  std::vector<int> source_x;
  std::vector<int> source_y;
  std::vector<int> target_x;
  std::vector<int> target_y;

  int counter = 0;

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      if (!mask.contains(x, y)) {
        continue;
      }

      int tx = x + offset_x;
      int ty = y + offset_y;

      if (!target.inside(tx, ty)) {
        throw std::logic_error("Маска со смещением выходит за границы target!");
      }

      id[y * width + x] = counter++;

      source_x.push_back(x);
      source_y.push_back(y);
      target_x.push_back(tx);
      target_y.push_back(ty);
    }
  }

  int n = counter;

  if (n == 0) {
    throw std::logic_error("В маске нет ни одного пикселя!");
  }

  std::vector<double> val;
  std::vector<int> col_ind;
  std::vector<int> row_ptr;

  std::vector<double> br(n, 0.0);
  std::vector<double> bg(n, 0.0);
  std::vector<double> bb(n, 0.0);

  row_ptr.push_back(0);

  for (int row = 0; row < n; ++row) {
    int sx = source_x[row];
    int sy = source_y[row];

    int tx = target_x[row];
    int ty = target_y[row];

    Pixel source_center = source.get(sx, sy);

    int degree = 0;

    for (int k = 0; k < 4; ++k) {
      int nsx = sx + DX[k];
      int nsy = sy + DY[k];

      int ntx = tx + DX[k];
      int nty = ty + DY[k];

      if (!source.inside(nsx, nsy)) {
        continue;
      }

      ++degree;

      Pixel source_neighbor = source.get(nsx, nsy);

      add_gradient_value(br, bg, bb, row, source_center, source_neighbor);

      if (mask.contains(nsx, nsy)) {
        int neighbor_id = id[nsy * width + nsx];

        if (neighbor_id < 0) {
          throw std::logic_error("Ошибка индексации пикселя внутри маски!");
        }

        val.push_back(-1.0);
        col_ind.push_back(neighbor_id);
      } else {
        if (target.inside(ntx, nty)) {
          Pixel target_boundary = target.get(ntx, nty);
          add_rhs_value(br, bg, bb, row, target_boundary);
        }
      }
    }

    val.push_back(static_cast<double>(degree));
    col_ind.push_back(row);

    row_ptr.push_back(static_cast<int>(val.size()));
  }

  SparseMatrixCSR<double> A(n, val, col_ind, row_ptr);

  return LinearSystem(A, br, bg, bb, target_x, target_y);
}