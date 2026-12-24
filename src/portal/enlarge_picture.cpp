#include "portal/enlarge_picture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace skylanders::portal {
namespace {

using Texel = std::array<float, 4>;  // premultiplied, 0 to 1

// How the brightness changes around a texel: the sums of the squared steps to the right and down, and of their product.
struct Slope {
  float xx = 0, yy = 0, xy = 0;
};

float Brightness(const Texel& t) { return t[0] * 0.5f + t[1] + t[2] * 0.5f + t[3] * 0.5f; }

template <typename T>
const T& At(const std::vector<T>& a, int width, int height, int x, int y) {
  return a[size_t(std::clamp(y, 0, height - 1)) * size_t(width) + size_t(std::clamp(x, 0, width - 1))];
}

std::vector<Slope> SlopesOf(const std::vector<Texel>& in, int width, int height) {
  std::vector<Slope> raw(in.size());
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const float gx = (Brightness(At(in, width, height, x + 1, y)) - Brightness(At(in, width, height, x - 1, y))) / 2;
      const float gy = (Brightness(At(in, width, height, x, y + 1)) - Brightness(At(in, width, height, x, y - 1))) / 2;
      raw[size_t(y) * width + x] = {gx * gx, gy * gy, gx * gy};
    }
  }
  // Over the 3x3 texels around (1 2 1), so one direction comes out of a few texels and not of one.
  std::vector<Slope> out(in.size());
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      Slope& s = out[size_t(y) * width + x];
      for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
          const float weight = float((2 - std::abs(i)) * (2 - std::abs(j))) / 16;
          const Slope& r = At(raw, width, height, x + i, y + j);
          s.xx += weight * r.xx;
          s.yy += weight * r.yy;
          s.xy += weight * r.xy;
        }
      }
    }
  }
  return out;
}

}  // namespace

std::vector<uint8_t> EnlargePicture(const std::vector<uint8_t>& rgba, int width, int height, int factor) {
  constexpr int kLargest = 1024;
  if (factor < 2 || factor > 4 || width < 1 || height < 1 || width > kLargest || height > kLargest ||
      rgba.size() != size_t(width) * size_t(height) * 4) {
    return {};
  }
  std::vector<Texel> in(size_t(width) * height);
  for (size_t i = 0; i < in.size(); ++i) {
    const float alpha = float(rgba[i * 4 + 3]) / 255;
    for (int k = 0; k < 3; ++k) in[i][k] = float(rgba[i * 4 + k]) / 255 * alpha;
    in[i][3] = alpha;
  }
  const std::vector<Slope> slopes = SlopesOf(in, width, height);

  std::vector<uint8_t> out(rgba.size() * size_t(factor) * factor);
  for (int oy = 0; oy < height * factor; ++oy) {
    const float y = (float(oy) + 0.5f) / float(factor) - 0.5f;
    const int fy = int(std::floor(y));
    const float ty = y - float(fy);
    for (int ox = 0; ox < width * factor; ++ox) {
      const float x = (float(ox) + 0.5f) / float(factor) - 0.5f;
      const int fx = int(std::floor(x));
      const float tx = x - float(fx);
      Slope s;
      for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
          const float weight = (i ? tx : 1 - tx) * (j ? ty : 1 - ty);
          const Slope& r = At(slopes, width, height, fx + i, fy + j);
          s.xx += weight * r.xx;
          s.yy += weight * r.yy;
          s.xy += weight * r.xy;
        }
      }
      const float root = std::sqrt((s.xx - s.yy) * (s.xx - s.yy) + 4 * s.xy * s.xy);
      const float sum = s.xx + s.yy;
      const float angle = 0.5f * std::atan2(2 * s.xy, s.xx - s.yy);  // across the edge
      const float cx = std::cos(angle), cy = std::sin(angle);
      // An edge is one clear direction, and strong enough to be more than the painting's own grain.
      const float one_way = root / (sum + 1e-6f);
      const float edge = one_way * one_way * std::clamp((sum + root) / 2 * 400, 0.0f, 1.0f);
      const float across = 1 + 0.35f * edge, along = 1 - 0.55f * edge;

      Texel total{}, low{}, high{};
      low.fill(9);
      high.fill(-9);
      float weights = 0;
      for (int j = -2; j < 4; ++j) {
        for (int i = -2; i < 4; ++i) {
          const float dx = float(fx + i) - x, dy = float(fy + j) - y;
          const float u = (dx * cx + dy * cy) * across, v = (dy * cx - dx * cy) * along;
          const float r2 = u * u + v * v;
          const Texel& texel = At(in, width, height, fx + i, fy + j);
          if ((i == 0 || i == 1) && (j == 0 || j == 1)) {
            for (int k = 0; k < 4; ++k) {
              low[k] = std::min(low[k], texel[k]);
              high[k] = std::max(high[k], texel[k]);
            }
          }
          if (r2 >= 4) continue;
          // EASU's own stand-in for a Lanczos kernel two texels wide, without a sine.
          const float window = (r2 / 4 - 1) * (r2 / 4 - 1);
          const float base = 0.4f * r2 - 1;
          const float weight = window * (25.0f / 16 * base * base - 9.0f / 16);
          weights += weight;
          for (int k = 0; k < 4; ++k) total[k] += weight * texel[k];
        }
      }
      Texel result;
      for (int k = 0; k < 4; ++k) result[k] = std::clamp(total[k] / weights, low[k], high[k]);

      uint8_t* to = &out[(size_t(oy) * width * factor + ox) * 4];
      if (result[3] < 1.0f / 512) {
        // Nothing to see here, but the graphics card mixes neighbouring texels: the colour the picture has there.
        const size_t near = (size_t(std::clamp(int(y + 0.5f), 0, height - 1)) * width +
                             size_t(std::clamp(int(x + 0.5f), 0, width - 1))) * 4;
        std::copy_n(&rgba[near], 3, to);
        to[3] = 0;
        continue;
      }
      for (int k = 0; k < 3; ++k) to[k] = uint8_t(std::clamp(result[k] / result[3], 0.0f, 1.0f) * 255 + 0.5f);
      to[3] = uint8_t(result[3] * 255 + 0.5f);
    }
  }
  return out;
}

}  // namespace skylanders::portal
