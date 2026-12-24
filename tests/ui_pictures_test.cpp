#include "portal/ui_pictures.h"

#include <cstdint>
#include <cstring>
#include <set>
#include <vector>

#include "test_util.h"

using skylanders::portal::SharperDds;
using skylanders::portal::UiPicture;
using skylanders::portal::UiPicturesOf;

namespace {

uint32_t At32(const std::vector<uint8_t>& v, size_t at) {
  uint32_t x = 0;
  std::memcpy(&x, &v[at], 4);
  return x;
}

}  // namespace

int main() {
  CHECK(UiPicturesOf("Giants").size() > 100);
  CHECK(UiPicturesOf("another game").empty());
  CHECK(UiPicturesOf("Trap Team").size() > 100);
  CHECK(UiPicturesOf("Swap Force").size() > 100);
  CHECK(UiPicturesOf("SuperChargers").size() > 100);
  CHECK(UiPicturesOf("Imaginators").size() > 100);
  for (const char* game : {"Spyro's Adventure", "Giants", "Swap Force", "Trap Team", "SuperChargers", "Imaginators"}) {
    std::set<uint64_t> seen;
    for (const UiPicture& p : UiPicturesOf(game)) {
      CHECK(seen.insert(p.hash).second);
      CHECK(p.width >= 32 && p.height >= 32 && p.width <= 256 && p.height <= 256);
    }
  }

  // One solid opaque red block: alpha 255 throughout, colour 0xF800.
  const uint8_t red[16] = {255, 255, 0, 0, 0, 0, 0, 0, 0x00, 0xF8, 0x00, 0xF8, 0, 0, 0, 0};
  // 33 x 32 texels are 9 x 8 blocks (the last column's texels past the edge don't count).
  std::vector<uint8_t> blocks;
  for (int i = 0; i < 9 * 8; ++i) blocks.insert(blocks.end(), red, red + 16);
  const std::vector<uint8_t> dds = SharperDds(blocks.data(), blocks.size(), 33, 32);
  CHECK(dds.size() > 128);
  CHECK(std::memcmp(dds.data(), "DDS ", 4) == 0);
  CHECK(At32(dds, 12) == 64);  // height
  CHECK(At32(dds, 16) == 68);  // width: 66 isn't a multiple of 4
  CHECK(std::memcmp(&dds[84], "DXT5", 4) == 0);
  // Every level is there: 68x64, 34x32, 17x16, 8x8, 4x4, 2x2, 1x1.
  CHECK(At32(dds, 28) == 7);
  const size_t expected = size_t(17 * 16 + 9 * 8 + 5 * 4 + 2 * 2 + 1 + 1 + 1) * 16;
  CHECK(dds.size() == 128 + expected);
  // The first block is still opaque red.
  CHECK(dds[128] == 255);
  CHECK(dds[136] == 0x00 && dds[137] == 0xF8);

  // The last texel column is red as well.
  CHECK(dds[128 + 16 * 16] == 255 && dds[128 + 16 * 16 + 9] == 0xF8);

  // Fully transparent, but red: the colour stays, it mixes into the edge next to it.
  std::vector<uint8_t> clear = blocks;
  for (size_t i = 0; i < clear.size(); i += 16) clear[i] = clear[i + 1] = 0;
  const std::vector<uint8_t> unseen = SharperDds(clear.data(), clear.size(), 33, 32);
  CHECK(unseen.size() > 144 && unseen[128] == 0 && unseen[137] == 0xF8);

  // Too little data, too large.
  CHECK(SharperDds(blocks.data(), blocks.size() - 1, 33, 32).empty());
  CHECK(SharperDds(blocks.data(), blocks.size(), 300, 32).empty());
  return Finish("ui_pictures");
}
