#pragma once

#include <string>
#include <vector>

struct ObjectMaskRect {
  int x;
  int y;
  int width;
  int height;
};

struct MaskSeed {
  char type; // 'F' = foreground, 'B' = background
  int x;
  int y;
  int radius;
};

class ObjectMaskGenerator {
public:
  static bool generateMaskFromImage(const std::string &sourcePath,
                                    const std::string &seedsPath,
                                    const std::string &maskOutputPath,
                                    const ObjectMaskRect &outerRect,
                                    int objectBias = 0,
                                    int closeIterations = 3);

private:
  struct RGB {
    int r;
    int g;
    int b;
  };

  struct ColorF {
    double y;
    double cb;
    double cr;
  };

  static std::vector<MaskSeed> loadSeeds(const std::string &path);

  static RGB getPixel(const unsigned char *image, int width, int channels,
                      int x, int y);

  static ColorF rgbToYCbCr(const RGB &p);

  static double colorDistance(const ColorF &a, const ColorF &b);

  static std::vector<ColorF>
  collectSeedSamples(const unsigned char *image, int imageWidth,
                     int imageHeight, int channels,
                     const std::vector<MaskSeed> &seeds, char wantedType);

  static double distanceToSamples(const ColorF &color,
                                  const std::vector<ColorF> &samples);

  static ObjectMaskRect clampRect(ObjectMaskRect rect, int imageWidth,
                                  int imageHeight);

  static void buildCandidateMask(const unsigned char *image, int imageWidth,
                                 int imageHeight, int channels,
                                 const ObjectMaskRect &outerRect,
                                 const std::vector<ColorF> &foregroundSamples,
                                 const std::vector<ColorF> &backgroundSamples,
                                 std::vector<unsigned char> &mask,
                                 int objectBias);

  static void forceSeeds(std::vector<unsigned char> &mask, int width,
                         int height, const std::vector<MaskSeed> &seeds);

  static void
  keepOnlyConnectedToForegroundSeeds(std::vector<unsigned char> &mask,
                                     int width, int height,
                                     const std::vector<MaskSeed> &seeds);

  static void erode(std::vector<unsigned char> &mask, int width, int height);

  static void dilate(std::vector<unsigned char> &mask, int width, int height);

  static void closeMask(std::vector<unsigned char> &mask, int width, int height,
                        int iterations);

  static void openMask(std::vector<unsigned char> &mask, int width, int height,
                       int iterations);

  static void fillSmallHoles(std::vector<unsigned char> &mask, int width,
                             int height, int maxHoleSize);

  static bool isInside(int x, int y, int width, int height);
};