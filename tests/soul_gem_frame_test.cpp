// SoulGemFrame and SoulGemHole (portal/soul_gem_frame.h): a gem out of the middle of its texture, its middle opened.
#include "portal/soul_gem_frame.h"

#include "test_util.h"

namespace {

// As portal_menu.h FigureImage.
struct FigureImage {
  int width = 0, height = 0;
  std::vector<uint8_t> rgba;
};

// A gem of radius `r` round (cx, cy): red up to `gem`, then blue.
FigureImage Gem(int w, int h, double cx, double cy, double r, double gem) {
  FigureImage image{w, h, std::vector<uint8_t>(size_t(w) * h * 4)};
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const double d = std::hypot(x + 0.5 - cx, y + 0.5 - cy);
      if (d >= r) continue;
      uint8_t* px = &image.rgba[(size_t(y) * w + x) * 4];
      px[d < gem ? 0 : 2] = 200;
      px[3] = 255;
    }
  }
  return image;
}

const uint8_t* At(const FigureImage& image, int x, int y) { return &image.rgba[(size_t(y) * image.width + x) * 4]; }
bool Near(double a, double b, double by) { return std::abs(a - b) <= by; }

}  // namespace

int main() {
  using skylanders::portal::SoulGemFrame;
  using skylanders::portal::SoulGemHole;

  // Imaginators' lies off the middle of a larger texture: cut out and four times as large.
  const FigureImage gem = Gem(172, 172, 88, 85, 42, 24);
  auto frame = SoulGemFrame(gem, 0.6f);
  CHECK(frame != nullptr);
  CHECK(frame->width == 84 * 4 && frame->height == 84 * 4);
  CHECK(frame->rgba.size() == size_t(frame->width) * frame->height * 4);
  const int middle = frame->width / 2, half = middle;
  CHECK(At(*frame, middle, middle)[3] == 0);
  for (const double turn : {0.0, 0.7, 1.6, 2.9, 4.2, 5.5}) {
    const auto at = [&](double share) {
      return At(*frame, int(middle + half * share * std::cos(turn)), int(middle + half * share * std::sin(turn)));
    };
    CHECK(at(0.58)[3] == 0);    // open
    CHECK(at(0.63)[3] == 255);  // the rim, all of it there
    CHECK(at(0.63)[2] == 200 && at(0.63)[0] == 0);
    CHECK(at(0.94)[3] == 255);
  }
  CHECK(Near(SoulGemHole(*frame), 0.6, 0.015));
  CHECK(At(gem, 88, 85)[3] == 255);  // the picture it came from stays as it is

  // Higher than wide: in the middle of a square, nothing stretched. Large ones keep their size.
  FigureImage high = Gem(400, 400, 200, 200, 150, 0);
  for (int y = 0; y < 400; ++y) {
    for (int x = 0; x < 400; ++x) {
      if (x < 70 || x >= 330) high.rgba[(size_t(y) * 400 + x) * 4 + 3] = 0;
    }
  }
  auto square = SoulGemFrame(high, 0.5f);
  CHECK(square && square->width == 300 && square->height == 300);
  CHECK(At(*square, 19, 150)[3] == 0 && At(*square, 21, 150)[3] == 255 && At(*square, 150, 1)[3] == 255);
  CHECK(Near(SoulGemHole(*square), 0.5, 0.015));

  // A point at the right side only: the middle stays where the highest and the lowest point are.
  FigureImage uneven = Gem(400, 400, 180, 200, 140, 0);
  for (int y = 190; y < 210; ++y) {
    for (int x = 300; x < 340; ++x) {
      uneven.rgba[(size_t(y) * 400 + x) * 4 + 3] = 255;
    }
  }
  auto turned = SoulGemFrame(uneven, 0.5f);
  CHECK(turned && turned->width == 320 && turned->height == 320);
  CHECK(At(*turned, 160, 100)[3] == 0 && At(*turned, 160, 60)[3] == 255 && At(*turned, 160, 260)[3] == 255);
  CHECK(At(*turned, 60, 160)[3] == 255 && At(*turned, 260, 160)[3] == 255 && At(*turned, 318, 160)[3] == 255);
  CHECK(At(*turned, 2, 160)[3] == 0 && Near(SoulGemHole(*turned), 0.5, 0.015));

  // No frame to use: a gem that isn't open, one that is nothing but open, nothing visible, fewer bytes than its size says.
  CHECK(SoulGemHole(gem) == 0.0f);
  FigureImage blank{40, 40, std::vector<uint8_t>(40 * 40 * 4)};
  CHECK(SoulGemHole(blank) == 0.0f);
  CHECK(SoulGemFrame(blank, 0.6f) == nullptr);
  blank.rgba.resize(9);
  CHECK(SoulGemFrame(blank, 0.6f) == nullptr && SoulGemHole(blank) == 0.0f);
  CHECK(SoulGemHole(FigureImage{}) == 0.0f);
  return Finish("soul gem frame");
}
