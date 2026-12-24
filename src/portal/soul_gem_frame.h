#pragma once

// The frame of a game's Soul Gem for the run's shop page (portal_rex/run_shop_look.h, Core of Light #284). Giants and Trap
// Team have the frame alone, with an open middle. Swap Force, SuperChargers and Imaginators only have a picture of a whole gem:
// its middle is opened here, when it is read from the player's own disc, and the rest stays as the game has it.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>

#include "portal/enlarge_picture.h"

namespace skylanders::portal {

// The rim of a picture of a whole gem: cut to what is visible, in the middle of a square, everything nearer to the middle than
// `hole` (of the half width) see-through. The middle is between the highest and the lowest point: a gem's box is not even, its
// points at the sides are painted wider on one side. A small picture is made larger first (enlarge_picture.h), so that the
// hole's edge is round. nullptr when nothing is visible. Image: width, height and rgba (portal_menu.h FigureImage).
template <class Image>
std::shared_ptr<Image> SoulGemFrame(const Image& picture, float hole) {
  constexpr int kVisible = 24;     // softer than this is a texture's fringe, not the picture
  constexpr int kLargeEnough = 256;  // about as large as a card's gem at 1080p
  if (picture.width <= 0 || picture.height <= 0 || picture.rgba.size() < size_t(picture.width) * picture.height * 4) return nullptr;
  int left = picture.width, right = -1, top = picture.height, bottom = -1;
  for (int y = 0; y < picture.height; ++y) {
    for (int x = 0; x < picture.width; ++x) {
      if (picture.rgba[(size_t(y) * picture.width + x) * 4 + 3] < kVisible) continue;
      left = std::min(left, x), right = std::max(right, x);
      top = std::min(top, y), bottom = std::max(bottom, y);
    }
  }
  if (right < 0) return nullptr;
  const auto middle_of_row = [&](int y) {
    double sum = 0, weight = 0;
    for (int x = left; x <= right; ++x) {
      const int alpha = picture.rgba[(size_t(y) * picture.width + x) * 4 + 3];
      if (alpha < kVisible) continue;
      sum += alpha * (x + 0.5), weight += alpha;
    }
    return sum / weight;
  };
  const double axis = (middle_of_row(top) + middle_of_row(bottom)) / 2;
  const int w = right - left + 1, h = bottom - top + 1;
  const int side = std::max({h, int(std::ceil(2 * (axis - left))), int(std::ceil(2 * (right + 1 - axis)))});
  auto out = std::make_shared<Image>();
  out->width = out->height = side;
  out->rgba.assign(size_t(side) * side * 4, 0);
  const int x0 = std::clamp(int(std::lround(side / 2.0 - (axis - left))), 0, side - w), y0 = (side - h) / 2;
  for (int y = 0; y < h; ++y) {
    const uint8_t* from = &picture.rgba[(size_t(top + y) * picture.width + left) * 4];
    std::copy(from, from + size_t(w) * 4, &out->rgba[(size_t(y0 + y) * side + x0) * 4]);
  }
  double cx = x0 + axis - left, cy = y0 + h / 2.0;
  if (const int factor = std::min(4, (kLargeEnough + side - 1) / side); factor > 1) {
    if (auto larger = EnlargePicture(out->rgba, side, side, factor); !larger.empty()) {
      out->rgba = std::move(larger);
      out->width = out->height = side * factor;
      cx *= factor, cy *= factor;
    }
  }
  const double radius = hole * out->width / 2.0;
  for (int y = 0; y < out->height; ++y) {
    for (int x = 0; x < out->width; ++x) {
      const double inside = radius - std::hypot(x + 0.5 - cx, y + 0.5 - cy);
      if (inside <= -0.5) continue;
      uint8_t& alpha = out->rgba[(size_t(y) * out->width + x) * 4 + 3];
      alpha = uint8_t(std::lround(alpha * std::clamp(0.5 - inside, 0.0, 1.0)));
    }
  }
  return out;
}

// How far a frame is open, from its middle, as a share of the half width: up to where it is as good as solid all round. 0 when
// its middle isn't open (then it would hide what is in it) or nothing solid follows.
template <class Image>
float SoulGemHole(const Image& frame) {
  if (frame.width <= 0 || frame.height <= 0 || frame.rgba.size() < size_t(frame.width) * frame.height * 4) return 0;
  constexpr int kDirections = 64;
  const double cx = frame.width / 2.0, cy = frame.height / 2.0;
  const int half = std::min(frame.width, frame.height) / 2;
  for (int r = 0; r < half; ++r) {
    int alpha = 0;
    for (int i = 0; i < kDirections; ++i) {
      const double turn = 2 * std::numbers::pi * i / kDirections;
      const int x = std::clamp(int(cx + r * std::cos(turn)), 0, frame.width - 1);
      const int y = std::clamp(int(cy + r * std::sin(turn)), 0, frame.height - 1);
      alpha += frame.rgba[(size_t(y) * frame.width + x) * 4 + 3];
    }
    if (alpha >= 128 * kDirections) return float(r) / float(half);
  }
  return 0;
}

}  // namespace skylanders::portal
