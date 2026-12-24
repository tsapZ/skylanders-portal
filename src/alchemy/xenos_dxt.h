#pragma once

// Xbox 360 (Xenos) DXT textures to RGBA, for the games' own pictures (UI sprites, portraits,
// hats, upgrade poses), as Swap Force's IGZ texture reader (igz_file.cpp) decodes them.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace skylanders::alchemy {

enum class Dxt { kDxt1, kDxt3, kDxt5 };

struct RgbaImage {
  int width = 0;
  int height = 0;
  std::vector<uint8_t> pixels;  // width * height * 4
};

// Decodes `width` x `height` texels of DXT data stored as the GPU reads it: 16-bit words
// big-endian, tiled (or linear, rows padded to 32 blocks). nullopt if `size` is too small.
std::optional<RgbaImage> DecodeXenosDxt(const uint8_t* data, size_t size, int width, int height,
                                        Dxt kind, bool tiled);

// The same from blocks as a DDS has them: little-endian, row after row without padding (the SDK's texture patches).
std::optional<RgbaImage> DecodeDxt(const uint8_t* data, size_t size, int width, int height, Dxt kind);

// The other way: `image` as DXT5 the way the GPU reads it (16-bit words big-endian, tiled or linear, rows padded to
// 32 blocks, a tiled picture's height too), the top level only. Empty for an empty picture or a width or height that
// isn't a multiple of 4. For a texture made at run time in place of a game's own (Spyro's Adventure's player 3 ring).
std::vector<uint8_t> EncodeXenosDxt5(const RgbaImage& image, bool tiled);

// Turns the picture upside down. Giants and Trap Team store their model textures (upgrade poses,
// HUD portraits, element symbols) bottom row first; their UI sprites are the right way up.
void FlipVertically(RgbaImage& image);

}  // namespace skylanders::alchemy
