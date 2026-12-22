#pragma once

#include <cstddef>
#include <cstdint>

namespace skylanders::portal {

// Two kinds of figure pictures come from the games' discs: round ones (Giants, SuperChargers, Imaginators) and
// cut-out heads (Spyro's Adventure) fill a circle as they are; Swap Force's and Trap Team's are squares with
// rounded corners and a light rim, which a circle shows as four white strips. True for such a square: solid at
// all four points an eighth in from the corners, where a round picture is clear.
inline bool IsSquarePicture(const uint8_t* rgba, int w, int h) {
  if (!rgba || w < 16 || h < 16) return false;
  const auto solid = [&](int x, int y) { return rgba[(size_t(y) * size_t(w) + size_t(x)) * 4 + 3] > 200; };
  const int x = w / 8, y = h / 8;
  return solid(x, y) && solid(w - 1 - x, y) && solid(x, h - 1 - y) && solid(w - 1 - x, h - 1 - y);
}

// How much of each side a circle leaves away from a square picture, so that the rim is outside it.
inline constexpr float kSquarePictureInset = 0.085f;

}  // namespace skylanders::portal
