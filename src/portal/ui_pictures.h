#pragma once
// A game's small 2D pictures (the faces in the dialogue box, element signs, hats, menu icons) that are drawn larger than
// they are: sharper_pictures.h makes them larger as they load (Core of Light #282). A picture is known by the SDK's content
// hash (rex/graphics/texture_patch.h) and its size; the tables come from the games' own archives.

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace skylanders::portal {

struct UiPicture {
  uint64_t hash = 0;
  uint16_t width = 0;
  uint16_t height = 0;
};

// `game` as UseTexturePack gets it ("Giants"); empty for a game whose pictures aren't listed.
std::span<const UiPicture> UiPicturesOf(std::string_view game);

// The picture's DXT5 blocks (rows of blocks as they come, little-endian, no padding) as a whole DDS file four times as wide
// and high, with mips. Empty when `size` doesn't fit or the picture is too large (over 256 texels).
std::vector<uint8_t> SharperDds(const uint8_t* blocks, size_t size, int width, int height);

}  // namespace skylanders::portal
