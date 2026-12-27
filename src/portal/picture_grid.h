#pragma once

// Whether two pictures of a running game differ by more than the game moves anyway (portal_rex/picture_check.h). Each picture is
// kept as the mean colours of 96 x 54 parts only. Plain C++.

#include <cstdint>
#include <string>
#include <vector>

namespace skylanders::portal {

struct PictureGrid {
  static constexpr int kWidth = 96, kHeight = 54;
  std::vector<uint8_t> colours;  // red, green, blue of each part; empty: no picture
};

// `rgba`: width * height * 4 bytes, rows top to bottom.
PictureGrid ShrinkPicture(int width, int height, const std::vector<uint8_t>& rgba);

struct PictureChange {
  int parts = 0;    // of the picture; 0: a picture was missing
  int moved = 0;    // parts that looked different within a pair
  int still = 0;    // the others, but for the neighbours of a moved one: what moves gets there a moment later
  int changed = 0;  // of the still ones: another look after than before
  // More than what a walk through a level gives by chance.
  bool Differs() const { return changed > 8; }
};

// Two pictures before and two after, the pictures of a pair a moment apart: what moves by itself shows in the pairs and is left out.
PictureChange ComparePictures(const PictureGrid& before1, const PictureGrid& before2, const PictureGrid& after1, const PictureGrid& after2);

// The report's line for it, with the line's end.
std::string PictureChangeText(const PictureChange& change);

}  // namespace skylanders::portal
