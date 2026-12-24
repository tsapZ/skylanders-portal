#include "portal/enlarge_picture.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "test_util.h"

using skylanders::portal::EnlargePicture;

namespace {

std::vector<uint8_t> Plain(int width, int height, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  std::vector<uint8_t> out;
  for (int i = 0; i < width * height; ++i) out.insert(out.end(), {r, g, b, a});
  return out;
}

const uint8_t* TexelOf(const std::vector<uint8_t>& p, int width, int x, int y) { return &p[(size_t(y) * width + x) * 4]; }

}  // namespace

int main() {
  // Wrong sizes and factors give nothing.
  CHECK(EnlargePicture({}, 0, 0, 4).empty());
  CHECK(EnlargePicture(Plain(4, 4, 1, 2, 3, 4), 4, 5, 4).empty());
  CHECK(EnlargePicture(Plain(4, 4, 1, 2, 3, 4), 4, 4, 1).empty());
  CHECK(EnlargePicture(Plain(4, 4, 1, 2, 3, 4), 4, 4, 5).empty());

  // One colour stays that colour, half see-through too.
  const std::vector<uint8_t> flat = EnlargePicture(Plain(8, 4, 200, 100, 40, 128), 8, 4, 4);
  REQUIRE_OR_RETURN(flat.size() == size_t(32 * 16 * 4));
  bool same = true;
  for (size_t i = 0; i < flat.size(); i += 4) {
    same &= std::abs(flat[i] - 200) <= 1 && std::abs(flat[i + 1] - 100) <= 1 && std::abs(flat[i + 2] - 40) <= 1 &&
            flat[i + 3] == 128;
  }
  CHECK(same);

  // A slanted edge, black to white: along it the enlarged picture has fewer stairs than plain mixing of the four texels.
  constexpr int kSide = 32, kFactor = 4, kBig = kSide * kFactor;
  std::vector<uint8_t> slant = Plain(kSide, kSide, 0, 0, 0, 255);
  const auto white = [](float x, float y) { return y > 0.45f * x + 6; };
  for (int y = 0; y < kSide; ++y) {
    for (int x = 0; x < kSide; ++x) {
      if (white(float(x), float(y))) std::fill_n(&slant[(size_t(y) * kSide + x) * 4], 3, uint8_t(255));
    }
  }
  const std::vector<uint8_t> big = EnlargePicture(slant, kSide, kSide, kFactor);
  REQUIRE_OR_RETURN(big.size() == size_t(kBig * kBig * 4));
  double ours = 0, mixed = 0;
  for (int y = 16; y < kBig - 16; ++y) {
    for (int x = 16; x < kBig - 16; ++x) {
      const float sx = (float(x) + 0.5f) / kFactor - 0.5f, sy = (float(y) + 0.5f) / kFactor - 0.5f;
      const int ix = int(sx), iy = int(sy);
      const float tx = sx - float(ix), ty = sy - float(iy);
      const auto at = [&](int i, int j) { return float(TexelOf(slant, kSide, ix + i, iy + j)[0]); };
      const float plain = (at(0, 0) * (1 - tx) + at(1, 0) * tx) * (1 - ty) + (at(0, 1) * (1 - tx) + at(1, 1) * tx) * ty;
      const float want = white(sx, sy) ? 255.0f : 0.0f;
      ours += std::abs(float(TexelOf(big, kBig, x, y)[0]) - want);
      mixed += std::abs(plain - want);
    }
  }
  CHECK(ours < mixed * 0.85);

  // Never a value the four texels around don't have: black and white give no colour, a picture with 60 and 180 stays in between.
  std::vector<uint8_t> two = Plain(16, 16, 60, 60, 60, 255);
  for (int y = 0; y < 16; ++y) {
    for (int x = 0; x < 16; ++x) {
      if ((x * 7 + y * 3) % 5 < 2) std::fill_n(&two[(size_t(y) * 16 + x) * 4], 3, uint8_t(180));
    }
  }
  const std::vector<uint8_t> held = EnlargePicture(two, 16, 16, 3);
  bool inside = held.size() == size_t(48 * 48 * 4);
  for (size_t i = 0; i < held.size(); i += 4) inside &= held[i] >= 59 && held[i] <= 181 && held[i + 3] == 255;
  CHECK(inside);

  // Next to nothing the colour stays the picture's own: red against see-through blue gives no purple or dark rim.
  std::vector<uint8_t> cut = Plain(16, 16, 0, 0, 255, 0);
  for (int y = 0; y < 16; ++y) {
    for (int x = 8; x < 16; ++x) {
      uint8_t* t = &cut[(size_t(y) * 16 + x) * 4];
      t[0] = 255, t[2] = 0, t[3] = 255;
    }
  }
  const std::vector<uint8_t> rim = EnlargePicture(cut, 16, 16, 4);
  bool clean = rim.size() == size_t(64 * 64 * 4);
  for (size_t i = 0; i < rim.size(); i += 4) clean &= rim[i + 3] == 0 || (rim[i] >= 253 && rim[i + 2] <= 2);
  CHECK(clean);
  return Finish("enlarge_picture");
}
