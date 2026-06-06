#include "ObjectMaskGenerator.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <queue>
#include <sstream>

#define STB_IMAGE_IMPLEMENTATION
#include "../external/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../external/stb_image_write.h"

using std::vector;

bool ObjectMaskGenerator::generateMaskFromImage(
    const std::string &sourcePath, const std::string &seedsPath,
    const std::string &maskOutputPath, const ObjectMaskRect &outerRectInput,
    int objectBias, int closeIterations) {
  int imageWidth = 0;
  int imageHeight = 0;
  int channels = 0;

  unsigned char *image =
      stbi_load(sourcePath.c_str(), &imageWidth, &imageHeight, &channels, 3);

  if (!image) {
    std::cerr << "Error: cannot load image: " << sourcePath << std::endl;
    return false;
  }

  channels = 3;

  ObjectMaskRect outerRect = clampRect(outerRectInput, imageWidth, imageHeight);

  vector<MaskSeed> seeds = loadSeeds(seedsPath);

  if (seeds.empty()) {
    std::cerr << "Error: seeds.txt is empty or invalid." << std::endl;
    stbi_image_free(image);
    return false;
  }

  vector<ColorF> foregroundSamples =
      collectSeedSamples(image, imageWidth, imageHeight, channels, seeds, 'F');

  vector<ColorF> backgroundSamples =
      collectSeedSamples(image, imageWidth, imageHeight, channels, seeds, 'B');

  if (foregroundSamples.empty()) {
    std::cerr << "Error: no foreground samples. Add F points." << std::endl;
    stbi_image_free(image);
    return false;
  }

  if (backgroundSamples.empty()) {
    std::cerr << "Error: no background samples. Add B points." << std::endl;
    stbi_image_free(image);
    return false;
  }

  vector<unsigned char> mask(imageWidth * imageHeight, 0);

  buildCandidateMask(image, imageWidth, imageHeight, channels, outerRect,
                     foregroundSamples, backgroundSamples, mask, objectBias);

  forceSeeds(mask, imageWidth, imageHeight, seeds);

  closeMask(mask, imageWidth, imageHeight, closeIterations);

  keepOnlyConnectedToForegroundSeeds(mask, imageWidth, imageHeight, seeds);

  fillSmallHoles(mask, imageWidth, imageHeight, 12000);

  openMask(mask, imageWidth, imageHeight, 1);
  closeMask(mask, imageWidth, imageHeight, 1);

  forceSeeds(mask, imageWidth, imageHeight, seeds);

  int ok = stbi_write_png(maskOutputPath.c_str(), imageWidth, imageHeight, 1,
                          mask.data(), imageWidth);

  stbi_image_free(image);

  if (!ok) {
    std::cerr << "Error: cannot save mask: " << maskOutputPath << std::endl;
    return false;
  }

  std::cout << "Mask saved to: " << maskOutputPath << std::endl;
  std::cout << "Foreground samples: " << foregroundSamples.size() << std::endl;
  std::cout << "Background samples: " << backgroundSamples.size() << std::endl;
  std::cout << "objectBias: " << objectBias << std::endl;

  return true;
}

vector<MaskSeed> ObjectMaskGenerator::loadSeeds(const std::string &path) {
  vector<MaskSeed> seeds;

  std::ifstream file(path);

  if (!file.is_open()) {
    std::cerr << "Error: cannot open seeds file: " << path << std::endl;
    return seeds;
  }

  std::string line;

  while (std::getline(file, line)) {
    if (line.empty()) {
      continue;
    }

    std::stringstream ss(line);

    MaskSeed seed;
    ss >> seed.type >> seed.x >> seed.y >> seed.radius;

    if (!ss) {
      continue;
    }

    if (seed.type != 'F' && seed.type != 'B') {
      continue;
    }

    if (seed.radius <= 0) {
      seed.radius = 1;
    }

    seeds.push_back(seed);
  }

  return seeds;
}

ObjectMaskGenerator::RGB
ObjectMaskGenerator::getPixel(const unsigned char *image, int width,
                              int channels, int x, int y) {
  int index = (y * width + x) * channels;

  RGB p;
  p.r = image[index + 0];
  p.g = image[index + 1];
  p.b = image[index + 2];

  return p;
}

ObjectMaskGenerator::ColorF ObjectMaskGenerator::rgbToYCbCr(const RGB &p) {
  ColorF result;

  result.y = 0.299 * p.r + 0.587 * p.g + 0.114 * p.b;
  result.cb = 128.0 - 0.168736 * p.r - 0.331264 * p.g + 0.5 * p.b;
  result.cr = 128.0 + 0.5 * p.r - 0.418688 * p.g - 0.081312 * p.b;

  return result;
}

double ObjectMaskGenerator::colorDistance(const ColorF &a, const ColorF &b) {
  double dy = (a.y - b.y) * 0.55;
  double dcb = a.cb - b.cb;
  double dcr = a.cr - b.cr;

  return std::sqrt(dy * dy + dcb * dcb + dcr * dcr);
}

vector<ObjectMaskGenerator::ColorF> ObjectMaskGenerator::collectSeedSamples(
    const unsigned char *image, int imageWidth, int imageHeight, int channels,
    const vector<MaskSeed> &seeds, char wantedType) {
  vector<ColorF> samples;

  for (const MaskSeed &seed : seeds) {
    if (seed.type != wantedType) {
      continue;
    }

    int r2 = seed.radius * seed.radius;

    for (int y = seed.y - seed.radius; y <= seed.y + seed.radius; ++y) {
      for (int x = seed.x - seed.radius; x <= seed.x + seed.radius; ++x) {
        if (!isInside(x, y, imageWidth, imageHeight)) {
          continue;
        }

        int dx = x - seed.x;
        int dy = y - seed.y;

        if (dx * dx + dy * dy > r2) {
          continue;
        }

        RGB rgb = getPixel(image, imageWidth, channels, x, y);
        samples.push_back(rgbToYCbCr(rgb));
      }
    }
  }

  return samples;
}

double ObjectMaskGenerator::distanceToSamples(const ColorF &color,
                                              const vector<ColorF> &samples) {
  if (samples.empty()) {
    return 1e9;
  }

  int step = std::max(1, static_cast<int>(samples.size()) / 2500);

  double best = 1e9;

  for (int i = 0; i < static_cast<int>(samples.size()); i += step) {
    double d = colorDistance(color, samples[i]);

    if (d < best) {
      best = d;
    }
  }

  return best;
}

ObjectMaskRect ObjectMaskGenerator::clampRect(ObjectMaskRect rect,
                                              int imageWidth, int imageHeight) {
  if (rect.x < 0)
    rect.x = 0;
  if (rect.y < 0)
    rect.y = 0;

  if (rect.x >= imageWidth)
    rect.x = imageWidth - 1;
  if (rect.y >= imageHeight)
    rect.y = imageHeight - 1;

  if (rect.x + rect.width > imageWidth) {
    rect.width = imageWidth - rect.x;
  }

  if (rect.y + rect.height > imageHeight) {
    rect.height = imageHeight - rect.y;
  }

  if (rect.width < 1)
    rect.width = 1;
  if (rect.height < 1)
    rect.height = 1;

  return rect;
}

void ObjectMaskGenerator::buildCandidateMask(
    const unsigned char *image, int imageWidth, int imageHeight, int channels,
    const ObjectMaskRect &outerRect, const vector<ColorF> &foregroundSamples,
    const vector<ColorF> &backgroundSamples, vector<unsigned char> &mask,
    int objectBias) {
  for (int y = outerRect.y; y < outerRect.y + outerRect.height; ++y) {
    for (int x = outerRect.x; x < outerRect.x + outerRect.width; ++x) {
      int index = y * imageWidth + x;

      RGB rgb = getPixel(image, imageWidth, channels, x, y);
      ColorF color = rgbToYCbCr(rgb);

      double distToForeground = distanceToSamples(color, foregroundSamples);

      double distToBackground = distanceToSamples(color, backgroundSamples);

      if (distToForeground <= distToBackground + objectBias) {
        mask[index] = 255;
      } else {
        mask[index] = 0;
      }
    }
  }
}

void ObjectMaskGenerator::forceSeeds(vector<unsigned char> &mask, int width,
                                     int height,
                                     const vector<MaskSeed> &seeds) {
  for (const MaskSeed &seed : seeds) {
    int r2 = seed.radius * seed.radius;

    for (int y = seed.y - seed.radius; y <= seed.y + seed.radius; ++y) {
      for (int x = seed.x - seed.radius; x <= seed.x + seed.radius; ++x) {
        if (!isInside(x, y, width, height)) {
          continue;
        }

        int dx = x - seed.x;
        int dy = y - seed.y;

        if (dx * dx + dy * dy > r2) {
          continue;
        }

        int index = y * width + x;

        if (seed.type == 'F') {
          mask[index] = 255;
        } else {
          mask[index] = 0;
        }
      }
    }
  }
}

void ObjectMaskGenerator::keepOnlyConnectedToForegroundSeeds(
    vector<unsigned char> &mask, int width, int height,
    const vector<MaskSeed> &seeds) {
  vector<unsigned char> visited(width * height, 0);
  std::queue<int> q;

  for (const MaskSeed &seed : seeds) {
    if (seed.type != 'F') {
      continue;
    }

    if (!isInside(seed.x, seed.y, width, height)) {
      continue;
    }

    int index = seed.y * width + seed.x;

    if (mask[index] == 255 && visited[index] == 0) {
      visited[index] = 255;
      q.push(index);
    }
  }

  const int dx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
  const int dy[8] = {0, 0, 1, -1, 1, -1, 1, -1};

  while (!q.empty()) {
    int current = q.front();
    q.pop();

    int x = current % width;
    int y = current / width;

    for (int k = 0; k < 8; ++k) {
      int nx = x + dx[k];
      int ny = y + dy[k];

      if (!isInside(nx, ny, width, height)) {
        continue;
      }

      int nextIndex = ny * width + nx;

      if (mask[nextIndex] == 255 && visited[nextIndex] == 0) {
        visited[nextIndex] = 255;
        q.push(nextIndex);
      }
    }
  }

  for (int i = 0; i < width * height; ++i) {
    mask[i] = visited[i];
  }
}

void ObjectMaskGenerator::erode(vector<unsigned char> &mask, int width,
                                int height) {
  vector<unsigned char> result(mask.size(), 0);

  for (int y = 1; y < height - 1; ++y) {
    for (int x = 1; x < width - 1; ++x) {
      bool allWhite = true;

      for (int dy = -1; dy <= 1 && allWhite; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
          int nx = x + dx;
          int ny = y + dy;

          if (mask[ny * width + nx] == 0) {
            allWhite = false;
            break;
          }
        }
      }

      result[y * width + x] = allWhite ? 255 : 0;
    }
  }

  mask.swap(result);
}

void ObjectMaskGenerator::dilate(vector<unsigned char> &mask, int width,
                                 int height) {
  vector<unsigned char> result(mask.size(), 0);

  for (int y = 1; y < height - 1; ++y) {
    for (int x = 1; x < width - 1; ++x) {
      bool hasWhite = false;

      for (int dy = -1; dy <= 1 && !hasWhite; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
          int nx = x + dx;
          int ny = y + dy;

          if (mask[ny * width + nx] == 255) {
            hasWhite = true;
            break;
          }
        }
      }

      result[y * width + x] = hasWhite ? 255 : 0;
    }
  }

  mask.swap(result);
}

void ObjectMaskGenerator::closeMask(vector<unsigned char> &mask, int width,
                                    int height, int iterations) {
  for (int i = 0; i < iterations; ++i) {
    dilate(mask, width, height);
  }

  for (int i = 0; i < iterations; ++i) {
    erode(mask, width, height);
  }
}

void ObjectMaskGenerator::openMask(vector<unsigned char> &mask, int width,
                                   int height, int iterations) {
  for (int i = 0; i < iterations; ++i) {
    erode(mask, width, height);
  }

  for (int i = 0; i < iterations; ++i) {
    dilate(mask, width, height);
  }
}

void ObjectMaskGenerator::fillSmallHoles(vector<unsigned char> &mask, int width,
                                         int height, int maxHoleSize) {
  vector<int> labels(width * height, -1);

  int currentLabel = 0;

  const int dx[4] = {1, -1, 0, 0};
  const int dy[4] = {0, 0, 1, -1};

  for (int startY = 0; startY < height; ++startY) {
    for (int startX = 0; startX < width; ++startX) {
      int startIndex = startY * width + startX;

      if (mask[startIndex] != 0 || labels[startIndex] != -1) {
        continue;
      }

      std::queue<int> q;
      vector<int> component;

      q.push(startIndex);
      labels[startIndex] = currentLabel;

      bool touchesBorder = false;

      while (!q.empty()) {
        int current = q.front();
        q.pop();

        component.push_back(current);

        int x = current % width;
        int y = current / width;

        if (x == 0 || y == 0 || x == width - 1 || y == height - 1) {
          touchesBorder = true;
        }

        for (int k = 0; k < 4; ++k) {
          int nx = x + dx[k];
          int ny = y + dy[k];

          if (!isInside(nx, ny, width, height)) {
            continue;
          }

          int nextIndex = ny * width + nx;

          if (mask[nextIndex] == 0 && labels[nextIndex] == -1) {
            labels[nextIndex] = currentLabel;
            q.push(nextIndex);
          }
        }
      }

      if (!touchesBorder && static_cast<int>(component.size()) <= maxHoleSize) {
        for (int index : component) {
          mask[index] = 255;
        }
      }

      ++currentLabel;
    }
  }
}

bool ObjectMaskGenerator::isInside(int x, int y, int width, int height) {
  return x >= 0 && y >= 0 && x < width && y < height;
}