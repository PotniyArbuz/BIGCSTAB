#include "InpaintingSystemBuilder.h"

#include <stdexcept>
#include <vector>

namespace {

const int DX[4] = {1, -1, 0, 0};
const int DY[4] = {0, 0, 1, -1};

void add_boundary_pixel(std::vector<double> &br, std::vector<double> &bg,
                        std::vector<double> &bb, int row, const Pixel &p) {
  br[row] += p.r;
  bg[row] += p.g;
  bb[row] += p.b;
}

} // namespace

InpaintingSystem::InpaintingSystem(const SparseMatrixCSR<double> &A_,
                                   const std::vector<double> &br_,
                                   const std::vector<double> &bg_,
                                   const std::vector<double> &bb_,
                                   const std::vector<int> &x_coords_,
                                   const std::vector<int> &y_coords_)
    : A(A_), br(br_), bg(bg_), bb(bb_), x_coords(x_coords_),
      y_coords(y_coords_) {}

int InpaintingSystem::size() const { return static_cast<int>(br.size()); }

InpaintingSystem InpaintingSystemBuilder::build(const Image &image,
                                                const Mask &mask) {
  if (image.get_width() != mask.get_width() ||
      image.get_height() != mask.get_height()) {
    throw std::logic_error("Размер image должен совпадать с размером mask!");
  }

  int width = image.get_width();
  int height = image.get_height();

  std::vector<int> id(width * height, -1);
  std::vector<int> x_coords;
  std::vector<int> y_coords;

  int counter = 0;

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      if (!mask.contains(x, y)) {
        continue;
      }

      id[y * width + x] = counter++;

      x_coords.push_back(x);
      y_coords.push_back(y);
    }
  }

  int n = counter;

  if (n == 0) {
    throw std::logic_error("В маске нет пикселей для удаления!");
  }

  std::vector<double> val;
  std::vector<int> col_ind;
  std::vector<int> row_ptr;

  val.reserve(n * 5);
  col_ind.reserve(n * 5);
  row_ptr.reserve(n + 1);

  std::vector<double> br(n, 0.0);
  std::vector<double> bg(n, 0.0);
  std::vector<double> bb(n, 0.0);

  row_ptr.push_back(0);

  for (int row = 0; row < n; ++row) {
    int x = x_coords[row];
    int y = y_coords[row];

    int degree = 0;

    for (int k = 0; k < 4; ++k) {
      int nx = x + DX[k];
      int ny = y + DY[k];

      if (!image.inside(nx, ny)) {
        continue;
      }

      ++degree;

      if (mask.contains(nx, ny)) {
        int neighbor_id = id[ny * width + nx];

        if (neighbor_id < 0) {
          throw std::logic_error("Ошибка индексации пикселя внутри маски!");
        }

        val.push_back(-1.0);
        col_ind.push_back(neighbor_id);
      } else {
        Pixel boundary_pixel = image.get(nx, ny);
        add_boundary_pixel(br, bg, bb, row, boundary_pixel);
      }
    }

    val.push_back(static_cast<double>(degree));
    col_ind.push_back(row);

    row_ptr.push_back(static_cast<int>(val.size()));
  }

  SparseMatrixCSR<double> A(n, val, col_ind, row_ptr);

  return InpaintingSystem(A, br, bg, bb, x_coords, y_coords);
}