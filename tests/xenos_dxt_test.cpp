// xenos_dxt: DXT5 the way the Xbox 360 GPU reads it, there (EncodeXenosDxt5) and back (DecodeXenosDxt), on made-up
// pictures.

#include <cstdint>
#include <cstdlib>

#include "alchemy/xenos_dxt.h"
#include "test_util.h"

using namespace skylanders::alchemy;

namespace {

// A picture with something different in every corner, so a block in the wrong place shows: a soft round spot of
// one colour (alpha falls off), a white bar near the top, a dark square in the bottom right.
RgbaImage MadeUp(int w, int h) {
  RgbaImage img;
  img.width = w;
  img.height = h;
  img.pixels.assign(size_t(w) * h * 4, 0);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      uint8_t* p = &img.pixels[(size_t(y) * w + x) * 4];
      const int dx = x - w / 3, dy = y - h / 2;
      const int d2 = dx * dx + dy * dy, r2 = (w / 4) * (w / 4);
      p[0] = 60, p[1] = 140, p[2] = 255;
      p[3] = d2 < r2 ? uint8_t(200 - 200 * d2 / r2) : 0;
      if (y >= 8 && y < 12 && x >= 8 && x < w - 8) p[0] = p[1] = p[2] = 255, p[3] = 153;
      if (x >= w - 16 && y >= h - 16) p[0] = 20, p[1] = 10, p[2] = 5, p[3] = 255;
    }
  }
  return img;
}

// The largest per-channel difference over the picture, and the mean.
void Compare(const RgbaImage& a, const RgbaImage& b, int& max_diff, double& mean_diff) {
  max_diff = 0;
  long long sum = 0;
  for (size_t i = 0; i < a.pixels.size(); ++i) {
    // Colour where nothing shows doesn't matter.
    if (i % 4 != 3 && a.pixels[i - i % 4 + 3] == 0) continue;
    const int d = std::abs(int(a.pixels[i]) - int(b.pixels[i]));
    max_diff = d > max_diff ? d : max_diff;
    sum += d;
  }
  mean_diff = double(sum) / double(a.pixels.size());
}

}  // namespace

int main() {
  for (const bool tiled : {true, false}) {
    for (const int size : {128, 64, 32}) {
      const RgbaImage src = MadeUp(size, size);
      const std::vector<uint8_t> data = EncodeXenosDxt5(src, tiled);
      // Rows padded to 32 blocks; a tiled picture's height too.
      const size_t blocks = size_t(size / 4);
      CHECK(data.size() == 32 * (tiled ? 32 : blocks) * 16);
      const auto back = DecodeXenosDxt(data.data(), data.size(), size, size, Dxt::kDxt5, tiled);
      CHECK(back.has_value());
      if (!back) continue;
      int max_diff = 0;
      double mean_diff = 0;
      Compare(src, *back, max_diff, mean_diff);
      CHECK(mean_diff < 3.0);
      CHECK(max_diff < 40);
      // The flat corners come back exactly (one colour per block: no fit error but 565's).
      const uint8_t* dark = &back->pixels[(size_t(size - 4) * size + size - 4) * 4];
      CHECK(dark[3] == 255);
      CHECK(std::abs(dark[0] - 20) <= 4 && std::abs(dark[1] - 10) <= 2 && std::abs(dark[2] - 5) <= 4);
      const uint8_t* bar = &back->pixels[(size_t(9) * size + size / 2) * 4];
      CHECK(bar[0] == 255 && bar[1] == 255 && bar[2] == 255 && bar[3] == 153);
    }
  }

  // 128 x 128 tiled and linear hold the same blocks in another order.
  const RgbaImage big = MadeUp(128, 128);
  CHECK(EncodeXenosDxt5(big, true) != EncodeXenosDxt5(big, false));

  // Not for sizes that aren't whole blocks, an empty picture or too few pixels.
  CHECK(EncodeXenosDxt5(MadeUp(130, 128), true).empty());
  CHECK(EncodeXenosDxt5(RgbaImage{}, true).empty());
  RgbaImage short_one = big;
  short_one.pixels.resize(100);
  CHECK(EncodeXenosDxt5(short_one, false).empty());

  return Finish("xenos_dxt");
}
