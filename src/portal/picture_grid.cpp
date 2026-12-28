#include "portal/picture_grid.h"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace skylanders::portal {
namespace {

constexpr int kStill = 3;     // up to this, of 255: noise and dither
constexpr int kChanged = 10;  // from this on another look; between the two lie slow changes like drifting clouds

int Difference(const PictureGrid& a, const PictureGrid& b, size_t part) {
  int most = 0;
  for (size_t i = part * 3; i < part * 3 + 3; ++i) most = std::max(most, std::abs(int(a.colours[i]) - int(b.colours[i])));
  return most;
}

}  // namespace

PictureGrid ShrinkPicture(int width, int height, const std::vector<uint8_t>& rgba) {
  PictureGrid grid;
  if (width < PictureGrid::kWidth || height < PictureGrid::kHeight || rgba.size() < size_t(width) * height * 4) return grid;
  constexpr size_t kParts = size_t(PictureGrid::kWidth) * PictureGrid::kHeight;
  std::vector<std::array<uint64_t, 4>> sums(kParts);
  for (int y = 0; y < height; ++y) {
    const size_t row = size_t(int64_t(y) * PictureGrid::kHeight / height) * PictureGrid::kWidth;
    const uint8_t* pixel = rgba.data() + size_t(y) * width * 4;
    for (int x = 0; x < width; ++x, pixel += 4) {
      std::array<uint64_t, 4>& sum = sums[row + size_t(int64_t(x) * PictureGrid::kWidth / width)];
      for (int c = 0; c < 3; ++c) sum[c] += pixel[c];
      ++sum[3];
    }
  }
  grid.colours.reserve(kParts * 3);
  for (const std::array<uint64_t, 4>& sum : sums) {
    for (int c = 0; c < 3; ++c) grid.colours.push_back(uint8_t(sum[c] / sum[3]));
  }
  return grid;
}

PictureChange ComparePictures(const PictureGrid& before1, const PictureGrid& before2, const PictureGrid& after1,
                              const PictureGrid& after2) {
  PictureChange change;
  for (const PictureGrid* grid : {&before1, &before2, &after1, &after2}) {
    if (grid->colours.empty()) return change;
  }
  change.parts = PictureGrid::kWidth * PictureGrid::kHeight;
  std::vector<bool> near_moved(change.parts);
  for (int part = 0; part < change.parts; ++part) {
    if (Difference(before1, before2, part) <= kStill && Difference(after1, after2, part) <= kStill) continue;
    ++change.moved;
    const int x = part % PictureGrid::kWidth, y = part / PictureGrid::kWidth;
    for (int ny = std::max(y - 1, 0); ny <= std::min(y + 1, PictureGrid::kHeight - 1); ++ny) {
      for (int nx = std::max(x - 1, 0); nx <= std::min(x + 1, PictureGrid::kWidth - 1); ++nx) near_moved[ny * PictureGrid::kWidth + nx] = true;
    }
  }
  for (int part = 0; part < change.parts; ++part) {
    if (near_moved[part]) continue;
    ++change.still;
    if (Difference(before2, after1, part) >= kChanged) ++change.changed;
  }
  return change;
}

std::string PictureChangeText(const PictureChange& change) {
  std::string text = "Picture before and after loading the data again: ";
  if (!change.parts) return text + "not compared, a picture was missing\n";
  const std::string of = " of " + std::to_string(change.still) + " still parts differ";
  text += change.still * 10 < change.parts ? "too much moved to tell (" + std::to_string(change.changed) + of + ")"
          : change.Differs()               ? "NOT the same, " + std::to_string(change.changed) + of
                                           : "the same, " + std::to_string(change.changed) + of;
  return text + ", " + std::to_string(change.moved) + " of " + std::to_string(change.parts) + " moved by themselves\n";
}

}  // namespace skylanders::portal
