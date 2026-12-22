// Where a point of the game's world is in its picture, from the camera's matrices. Row vectors, as Alchemy (and the
// Xbox 360's D3DX) keeps them: the point times the view times the projection. No SDK in here, tests/screen_place_test.cpp.
#pragma once

#include <array>
#include <optional>

namespace skylanders::portal {

using Matrix = std::array<float, 16>;  // four rows of four

inline Matrix Times(const Matrix& a, const Matrix& b) {
  Matrix out{};
  for (int row = 0; row < 4; ++row) {
    for (int column = 0; column < 4; ++column) {
      for (int k = 0; k < 4; ++k) out[row * 4 + column] += a[row * 4 + k] * b[k * 4 + column];
    }
  }
  return out;
}

// 0 .. 1 from the left and from the top of the picture. Nothing when the point is behind the camera or out of view at
// the sides or below; a little over the top counts (a big Skylander's head close to the camera), clamped by the caller.
inline std::optional<std::array<float, 2>> OnScreen(const Matrix& view_projection, float x, float y, float z) {
  const Matrix& m = view_projection;
  const float w = x * m[3] + y * m[7] + z * m[11] + m[15];
  if (!(w > 0.01f)) return std::nullopt;
  const float across = 0.5f + 0.5f * (x * m[0] + y * m[4] + z * m[8] + m[12]) / w;
  const float down = 0.5f - 0.5f * (x * m[1] + y * m[5] + z * m[9] + m[13]) / w;
  if (!(across >= 0 && across <= 1 && down >= -0.5f && down <= 1)) return std::nullopt;  // NaN too
  return std::array<float, 2>{across, down};
}

}  // namespace skylanders::portal
