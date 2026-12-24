#pragma once
// Small 2D pictures of a game (a talking character's face is 128 texels wide and drawn at two to three times that) made
// larger once, when they load, so their edges are smooth instead of stairs (Core of Light #282). The idea of FSR 1's
// EASU: a Lanczos kernel turned and stretched along the edge that the brightness around a texel shows, and the result
// never leaves the range of the four texels around it, so there are no rings and no colours the picture doesn't have.
// Works on the player's own disc's picture; nothing is drawn anew. No ReXGlue: tests/enlarge_picture_test.cpp.

#include <cstdint>
#include <vector>

namespace skylanders::portal {

// `rgba` (`width` x `height`, straight alpha) `factor` times as large, rows as they came. Empty on a wrong size, a factor
// other than 2 to 4, or a side over 1024 texels.
std::vector<uint8_t> EnlargePicture(const std::vector<uint8_t>& rgba, int width, int height, int factor);

}  // namespace skylanders::portal
