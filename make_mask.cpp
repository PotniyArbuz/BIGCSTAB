#include "mask/ObjectMaskGenerator.h"
#include <iostream>


int main() {
  std::string sourcePath = "source.png";
  std::string seedsPath = "seeds.txt";
  std::string maskPath = "mask.png";

  ObjectMaskRect outerRect;

  std::cout << "Enter OUTER rectangle: x y width height" << std::endl;
  std::cout << "> ";
  std::cin >> outerRect.x >> outerRect.y >> outerRect.width >> outerRect.height;

  if (!std::cin) {
    std::cerr << "Error: invalid outer rectangle." << std::endl;
    return 1;
  }

  int objectBias = 0;

  std::cout << "Enter objectBias." << std::endl;
  std::cout << "Recommended: -20 to 30, start with 0" << std::endl;
  std::cout << "> ";
  std::cin >> objectBias;

  if (!std::cin) {
    std::cerr << "Error: invalid objectBias." << std::endl;
    return 1;
  }

  bool ok = ObjectMaskGenerator::generateMaskFromImage(
      sourcePath, seedsPath, maskPath, outerRect, objectBias);

  return ok ? 0 : 1;
}