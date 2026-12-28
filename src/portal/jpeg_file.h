#pragma once

// Pictures small enough to send along (jpeg_file.cpp). A plain JPEG writer of our own (baseline, the standard's example tables):
// Linux has no picture library here, and the last seconds before a report need two of them a second.

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace skylanders::portal {

// `rgba`: width * height * 4 bytes, rows top to bottom; the fourth is left out. `quality` 1 to 100. Colour at half the size, as
// nearly every JPEG has it, below quality 90. Empty when the sizes don't fit.
std::string EncodeJpeg(int width, int height, std::span<const uint8_t> rgba, int quality);

// The picture at `width` wide with its shape kept, each pixel the average of those it covers. Left as it is when it isn't wider.
void ShrinkToWidth(int& width, int& height, std::vector<uint8_t>& rgba, int to_width);

}  // namespace skylanders::portal
