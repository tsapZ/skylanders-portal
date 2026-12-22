#pragma once

// Pictures for the portal menu put together from a game's own textures (Core of Light #291: the magic items whose toy
// has no collection icon take theirs from other screens of the game, where they come in every shape).

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>



namespace skylanders::portal {

// The layers (all of the first one's size, others are left out) over each other, cut to what is visible and centred in
// a see-through square, with room around it so the menu's round pictures don't cut its corners off. nullptr when
// nothing is visible. Image: width, height and rgba (portal_menu.h FigureImage).
template <class Image>
std::shared_ptr<Image> CentredPicture(const std::vector<std::shared_ptr<Image>>& layers) {
  std::shared_ptr<Image> flat;
  for (const auto& layer : layers) {
    if (!layer || layer->width <= 0 || layer->height <= 0 ||
        layer->rgba.size() < size_t(layer->width) * layer->height * 4) {
      continue;
    }
    if (!flat) {
      flat = std::make_shared<Image>(*layer);
      continue;
    }
    if (layer->width != flat->width || layer->height != flat->height) continue;
    for (size_t p = 0; p < size_t(flat->width) * flat->height * 4; p += 4) {
      const int top = layer->rgba[p + 3], below = flat->rgba[p + 3] * (255 - top) / 255, sum = top + below;
      for (int c = 0; sum && c < 3; ++c) {
        flat->rgba[p + c] = uint8_t((layer->rgba[p + c] * top + flat->rgba[p + c] * below) / sum);
      }
      flat->rgba[p + 3] = uint8_t(sum);
    }
  }
  if (!flat) return nullptr;
  constexpr int kVisible = 24;  // softer than this is a texture's fringe, not the picture
  int left = flat->width, right = -1, top = flat->height, bottom = -1;
  for (int y = 0; y < flat->height; ++y) {
    for (int x = 0; x < flat->width; ++x) {
      if (flat->rgba[(size_t(y) * flat->width + x) * 4 + 3] < kVisible) continue;
      left = std::min(left, x), right = std::max(right, x);
      top = std::min(top, y), bottom = std::max(bottom, y);
    }
  }
  if (right < 0) return nullptr;
  const int w = right - left + 1, h = bottom - top + 1;
  // A wide or a square picture reaches a circle's edge with its corners sooner than with its sides.
  const int side = std::max(w, h) * 5 / 4;
  auto out = std::make_shared<Image>();
  out->width = out->height = side;
  out->rgba.assign(size_t(side) * side * 4, 0);
  for (int y = 0; y < h; ++y) {
    const uint8_t* from = &flat->rgba[(size_t(top + y) * flat->width + left) * 4];
    std::copy(from, from + size_t(w) * 4, &out->rgba[(size_t((side - h) / 2 + y) * side + (side - w) / 2) * 4]);
  }
  return out;
}

}  // namespace skylanders::portal
