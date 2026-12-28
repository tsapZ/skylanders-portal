// Our JPEG writer against a reader that isn't ours (stb_image).

#include "portal/jpeg_file.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include "test_util.h"

using namespace skylanders::portal;

namespace {

// Soft colours, a hard edge, and fine noise in one corner: long runs of nothing and every size of value.
std::vector<uint8_t> Sample(int width, int height) {
  std::vector<uint8_t> out(size_t(width) * size_t(height) * 4);
  uint32_t noise = 1;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      uint8_t* p = out.data() + (size_t(y) * size_t(width) + size_t(x)) * 4;
      p[0] = uint8_t(x * 255 / width);
      p[1] = uint8_t(y * 255 / height);
      p[2] = x > width / 2 ? 200 : 40;
      p[3] = 0;
      if (x < width / 8 && y < height / 8) {
        noise = noise * 1103515245u + 12345u;
        p[0] = p[1] = p[2] = uint8_t(noise >> 16);
      }
    }
  }
  return out;
}

// The average difference of a colour value after writing and reading again; 999 when it can't be read or has another size.
double Off(int width, int height, int quality, const std::vector<uint8_t>& from) {
  const std::string jpeg = EncodeJpeg(width, height, from, quality);
  int w = 0, h = 0, parts = 0;
  stbi_uc* read = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(jpeg.data()), int(jpeg.size()), &w, &h, &parts, 4);
  double sum = 999;
  if (read && w == width && h == height && parts == 3) {
    sum = 0;
    for (size_t i = 0; i < from.size(); ++i) {
      if (i % 4 != 3) sum += std::abs(int(read[i]) - int(from[i]));
    }
    sum /= double(from.size()) * 0.75;
  }
  stbi_image_free(read);
  return sum;
}

}  // namespace

int main() {
  // Sizes that are whole blocks and ones that aren't, with small colours and full ones. In a tiny one all colours lie within a few
  // pixels, and half the colours' size costs much: Windows' own encoder is off by 14.4 at 8x8 and 8.8 at 17x9 at quality 70.
  for (const auto& [width, height] : {std::pair{640, 360}, {641, 359}, {17, 9}, {8, 8}, {1, 1}}) {
    const std::vector<uint8_t> sample = Sample(width, height);
    const double usual = Off(width, height, 70, sample), fine = Off(width, height, 95, sample);
    std::printf("%dx%d: off by %.2f at 70, %.2f at 95\n", width, height, usual, fine);
    CHECK(usual < (width < 100 ? 14.4 : 1.5));
    CHECK(fine < (width < 100 ? 3.0 : 0.6));
  }
  // The hardest there is: every pixel black or white, at the finest and the coarsest.
  std::vector<uint8_t> hard(size_t(64) * 64 * 4);
  for (size_t i = 0; i < hard.size(); ++i) hard[i] = ((i / 4) % 64 + (i / 4) / 64) % 2 ? 255 : 0;
  CHECK(Off(64, 64, 100, hard) < 6.0);
  CHECK(Off(64, 64, 1, hard) < 999.0);

  const std::vector<uint8_t> small = Sample(640, 360);
  const size_t bytes = EncodeJpeg(640, 360, small, 70).size();
  std::printf("640x360 at 70: %zu bytes\n", bytes);
  CHECK(bytes > 3000 && bytes < 60000);

  CHECK(EncodeJpeg(0, 5, small, 70).empty());
  CHECK(EncodeJpeg(641, 360, small, 70).empty());  // fewer pixels than it says

  // Smaller by averaging, the shape kept.
  int width = 4, height = 2;
  std::vector<uint8_t> picture;
  for (const int grey : {0, 100, 10, 20, 100, 200, 30, 40}) picture.insert(picture.end(), 4, uint8_t(grey));
  ShrinkToWidth(width, height, picture, 8);
  CHECK(width == 4 && height == 2);  // never larger
  ShrinkToWidth(width, height, picture, 2);
  CHECK(width == 2 && height == 1);
  CHECK((picture == std::vector<uint8_t>{100, 100, 100, 100, 25, 25, 25, 25}));
  width = 3840, height = 2160;
  picture = Sample(width, height);
  ShrinkToWidth(width, height, picture, 1280);
  CHECK(width == 1280 && height == 720 && picture.size() == size_t(1280) * 720 * 4);
  return Finish("jpeg_file");
}
