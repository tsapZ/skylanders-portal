#pragma once

// The question mark a Soul Gem shows while it brings a random Skylander (portal_rex/gem_mark.h), the plain part: the
// picture, and the Xbox 360 fetch constant that shows it. No ReXGlue, so it is unit-tested (tests/gem_picture_test.cpp).

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace skylanders::portal {

// Turns the rows of an RGBA picture upside down: the gems' portraits from Giants on are stored that way.
inline void FlipRows(std::vector<uint8_t>& rgba, int width) {
  const size_t row = size_t(width) * 4, rows = row ? rgba.size() / row : 0;
  for (size_t y = 0; y < rows / 2; ++y) {
    std::swap_ranges(rgba.begin() + y * row, rgba.begin() + (y + 1) * row, rgba.begin() + (rows - 1 - y) * row);
  }
}

// Turns an RGBA picture left to right: Swap Force shows its gems' portraits mirrored, on both faces.
inline void FlipColumns(std::vector<uint8_t>& rgba, int width) {
  const size_t row = size_t(width) * 4;
  for (size_t at = 0; row && at + row <= rgba.size(); at += row) {
    for (size_t left = 0, right = size_t(width) - 1; left < right; ++left, --right) {
      std::swap_ranges(rgba.begin() + at + left * 4, rgba.begin() + at + left * 4 + 4, rgba.begin() + at + right * 4);
    }
  }
}

// A shape (its cover, 0 to 255, `width` x `height` of a page `stride` wide, from `x`, `y`) in `ink` on `side` x `side`
// of `background`, `fill` of the side high (or wide, if that is the longer one) and in the middle; only what is visible
// of the shape counts (a font's cell has room around the letter). The shape is averaged over what falls into a pixel, so
// a big letter stays smooth when it gets smaller. RGBA, opaque, top row first.
inline std::vector<uint8_t> ShapePicture(const std::vector<uint8_t>& page, int stride, int x, int y, int width, int height,
                                         int side, float fill, std::array<uint8_t, 3> ink, std::array<uint8_t, 3> background) {
  std::vector<uint8_t> out(size_t(side) * side * 4);
  for (size_t p = 0; p < out.size(); p += 4) {
    for (int c = 0; c < 3; ++c) out[p + c] = background[c];
    out[p + 3] = 255;
  }
  if (width <= 0 || height <= 0 || x < 0 || y < 0 || x + width > stride || size_t(y + height) * stride > page.size()) return out;
  constexpr uint8_t kVisible = 24;
  int x0 = x + width, y0 = y + height, x1 = x, y1 = y;
  for (int row = y; row < y + height; ++row) {
    for (int col = x; col < x + width; ++col) {
      if (page[size_t(row) * stride + size_t(col)] < kVisible) continue;
      x0 = std::min(x0, col), x1 = std::max(x1, col + 1), y0 = std::min(y0, row), y1 = std::max(y1, row + 1);
    }
  }
  if (x1 <= x0) return out;
  x = x0, y = y0, width = x1 - x0, height = y1 - y0;
  constexpr int kSteps = 4;  // looks per pixel and direction
  const float scale = float(std::max(width, height)) / (float(side) * fill);
  const float left = (float(width) - float(side) * scale) / 2, top = (float(height) - float(side) * scale) / 2;
  for (int py = 0; py < side; ++py) {
    for (int px = 0; px < side; ++px) {
      int sum = 0;
      for (int s = 0; s < kSteps * kSteps; ++s) {
        const float sx = left + (float(px) + (float(s % kSteps) + 0.5f) / kSteps) * scale;
        const float sy = top + (float(py) + (float(s / kSteps) + 0.5f) / kSteps) * scale;
        if (sx < 0 || sy < 0 || sx >= float(width) || sy >= float(height)) continue;
        sum += page[size_t(y + int(sy)) * stride + size_t(x + int(sx))];
      }
      const int cover = sum / (kSteps * kSteps);
      uint8_t* at = &out[(size_t(py) * side + px) * 4];
      for (int c = 0; c < 3; ++c) at[c] = uint8_t((ink[c] * cover + background[c] * (255 - cover)) / 255);
    }
  }
  return out;
}

// `rgba`, white on black (ShapePicture's), as a picture of `ink` alone with nothing around it, for the games whose portraits
// are cut out.
inline void CutOut(std::vector<uint8_t>& rgba, std::array<uint8_t, 3> ink) {
  for (size_t p = 0; p + 3 < rgba.size(); p += 4) {
    rgba[p + 3] = rgba[p];
    for (int c = 0; c < 3; ++c) rgba[p + c] = ink[c];
  }
}

// A cut-out picture (`side` x `side`) with an edge of `edge` around it, `wide` pixels: seen on a light ground as on a dark one.
inline void Edged(std::vector<uint8_t>& rgba, int side, int wide, std::array<uint8_t, 3> edge) {
  if (side <= 0 || rgba.size() != size_t(side) * side * 4) return;
  const std::vector<uint8_t> was = rgba;
  for (int y = 0; y < side; ++y) {
    for (int x = 0; x < side; ++x) {
      int cover = 0;
      for (int dy = -wide; dy <= wide; ++dy) {
        for (int dx = -wide; dx <= wide; ++dx) {
          if (dx * dx + dy * dy > wide * wide || x + dx < 0 || y + dy < 0 || x + dx >= side || y + dy >= side) continue;
          cover = std::max<int>(cover, was[(size_t(y + dy) * side + size_t(x + dx)) * 4 + 3]);
        }
      }
      uint8_t* at = &rgba[(size_t(y) * side + size_t(x)) * 4];
      const int ink = at[3];
      for (int c = 0; c < 3; ++c) at[c] = uint8_t((at[c] * ink + edge[c] * (255 - ink)) / 255);
      at[3] = uint8_t(cover);
    }
  }
}

// A picture (RGBA, `width` x `height`, see-through around what it shows) in the middle of a round plate of the colour
// `plate` that fills `side` x `side`, what is visible of it `fill` of the side high (or wide, if that is the longer one).
// The corners are see-through, as SuperChargers' and Imaginators' round portraits. RGBA, top row first.
inline std::vector<uint8_t> PlatePicture(const std::vector<uint8_t>& mark, int width, int height, int side, float fill,
                                         std::array<uint8_t, 3> plate) {
  std::vector<uint8_t> out(size_t(side) * side * 4);
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  if (width > 0 && height > 0 && mark.size() >= size_t(width) * height * 4) {
    constexpr uint8_t kVisible = 24;
    x0 = width, y0 = height;
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        if (mark[(size_t(y) * width + x) * 4 + 3] < kVisible) continue;
        x0 = std::min(x0, x), x1 = std::max(x1, x + 1), y0 = std::min(y0, y), y1 = std::max(y1, y + 1);
      }
    }
  }
  const float w = float(x1 - x0), h = float(y1 - y0), scale = std::max(w, h) / (float(side) * fill);
  const float left = (w - float(side) * scale) / 2, top = (h - float(side) * scale) / 2, middle = float(side) / 2;
  constexpr int kSteps = 4;  // looks per pixel and direction
  for (int py = 0; py < side; ++py) {
    for (int px = 0; px < side; ++px) {
      int sum[3] = {}, inside = 0;
      for (int s = 0; s < kSteps * kSteps; ++s) {
        const float fx = float(px) + (float(s % kSteps) + 0.5f) / kSteps, fy = float(py) + (float(s / kSteps) + 0.5f) / kSteps;
        if ((fx - middle) * (fx - middle) + (fy - middle) * (fy - middle) > (middle - 0.5f) * (middle - 0.5f)) continue;
        ++inside;
        const float sx = left + fx * scale, sy = top + fy * scale;
        const uint8_t* from = sx < 0 || sy < 0 || sx >= w || sy >= h
                                  ? nullptr
                                  : &mark[(size_t(y0 + int(sy)) * width + size_t(x0 + int(sx))) * 4];
        const int cover = from ? from[3] : 0;
        for (int c = 0; c < 3; ++c) sum[c] += ((from ? from[c] : 0) * cover + plate[c] * (255 - cover)) / 255;
      }
      uint8_t* at = &out[(size_t(py) * side + px) * 4];
      for (int c = 0; c < 3; ++c) at[c] = inside ? uint8_t(sum[c] / inside) : plate[c];
      at[3] = uint8_t(255 * inside / (kSteps * kSteps));
    }
  }
  return out;
}

// The six words of a 2D texture's fetch constant (Xenos, as Xenia's xe_gpu_texture_fetch_t lays them out).
using FetchWords = std::array<uint32_t, 6>;

inline uint32_t FetchAddress(const FetchWords& w) { return w[1] & 0xFFFFF000u; }
// Whether the words are a 2D texture's of this size.
inline bool IsPicture(const FetchWords& w, uint32_t width, uint32_t height) {
  return (w[0] & 3) == 2 && w[2] == ((width - 1) | ((height - 1) << 13)) && ((w[5] >> 9) & 3) == 1;
}

// `was` showing an RGBA picture of ours at the physical address `address` instead: the format plain 8-8-8-8 in the byte
// order the bytes have (no swap), rows one after the other instead of tiled, one level; how the texture is clamped and
// filtered stays. The width must be a multiple of 64 (a row then has a multiple of 256 bytes, the smallest step).
inline FetchWords WithPicture(const FetchWords& was, uint32_t address, uint32_t width, uint32_t height) {
  FetchWords out = was;
  out[0] = (was[0] & ~((1u << 31) | (0x1FFu << 22))) | ((width / 32) << 22);  // not tiled; the row length in 32 texels
  out[1] = (address & 0xFFFFF000u) | 6u;                                      // k_8_8_8_8, bytes as they are
  out[2] = (width - 1) | ((height - 1) << 13);
  out[3] = (was[3] & ~(0xFFFu << 1)) | (0x688u << 1);  // red, green, blue, alpha in their places
  out[4] = was[4] & ~(0xFFu << 2);                     // no smaller levels,
  out[5] = was[5] & 0x7FFu;                            // no packed ones and no address of them
  return out;
}

}  // namespace skylanders::portal
