#include "portal/picture_grid.h"

#include <cstdint>
#include <vector>

#include "test_util.h"

using namespace skylanders::portal;

namespace {

constexpr int kW = 960, kH = 540;  // 10 x 10 pixels a part

std::vector<uint8_t> Plain(uint8_t grey) {
  std::vector<uint8_t> out(size_t(kW) * kH * 4, 255);
  for (size_t i = 0; i < out.size(); ++i) {
    if (i % 4 != 3) out[i] = grey;
  }
  return out;
}

void Fill(std::vector<uint8_t>& picture, int x0, int y0, int w, int h, uint8_t grey) {
  for (int y = y0; y < y0 + h; ++y) {
    for (int x = x0; x < x0 + w; ++x) {
      for (int c = 0; c < 3; ++c) picture[(size_t(y) * kW + x) * 4 + c] = grey;
    }
  }
}

PictureGrid Shrunk(const std::vector<uint8_t>& picture) { return ShrinkPicture(kW, kH, picture); }

}  // namespace

int main() {
  constexpr int kParts = PictureGrid::kWidth * PictureGrid::kHeight;
  const PictureGrid plain = Shrunk(Plain(100));
  REQUIRE_OR_RETURN(plain.colours.size() == size_t(kParts) * 3);
  CHECK(plain.colours.front() == 100 && plain.colours.back() == 100);

  // Sizes that don't divide evenly, and pictures that are none.
  CHECK(ShrinkPicture(1283, 721, std::vector<uint8_t>(size_t(1283) * 721 * 4, 7)).colours == std::vector<uint8_t>(size_t(kParts) * 3, 7));
  CHECK(ShrinkPicture(0, 0, {}).colours.empty());
  CHECK(ShrinkPicture(kW, kH, std::vector<uint8_t>(12)).colours.empty());
  CHECK(ComparePictures(plain, {}, plain, plain).parts == 0);
  CHECK(PictureChangeText({}).find("a picture was missing") != std::string::npos);

  // Nothing moves, nothing changes; a little noise is nothing.
  PictureChange change = ComparePictures(plain, Shrunk(Plain(102)), plain, plain);
  CHECK(change.still == kParts && change.changed == 0);
  CHECK(PictureChangeText(change).find("the same, 0 of 5184 still parts differ") != std::string::npos);

  // A wrong patch that is right after the reload, and something that moves all the time beside it.
  std::vector<uint8_t> before1 = Plain(100), before2 = Plain(100), after1 = Plain(100), after2 = Plain(100);
  Fill(before1, 200, 100, 50, 30, 250);
  Fill(before2, 200, 100, 50, 30, 250);
  Fill(before1, 600, 300, 20, 20, 0);
  Fill(before2, 640, 300, 20, 20, 0);
  Fill(after1, 680, 300, 20, 20, 0);
  Fill(after2, 720, 300, 20, 20, 0);
  change = ComparePictures(Shrunk(before1), Shrunk(before2), Shrunk(after1), Shrunk(after2));
  CHECK(change.changed == 15);          // the patch
  CHECK(change.moved == 16);            // the four places of the thing that moves
  CHECK(change.still == kParts - 64);   // without them and what is beside them
  CHECK(change.Differs());
  CHECK(PictureChangeText(change).find("NOT the same, 15 of 5120 still parts differ, 16 of 5184 moved") != std::string::npos);

  // The whole picture moves: no verdict.
  change = ComparePictures(plain, Shrunk(Plain(150)), plain, plain);
  CHECK(change.still == 0);
  CHECK(PictureChangeText(change).find("too much moved to tell") != std::string::npos);
  return Finish("picture_grid");
}
