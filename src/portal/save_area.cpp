#include "portal/save_area.h"

#include <algorithm>
#include <array>
#include <iterator>

#include "portal/figure_crypto.h"
#include "portal/figure_file.h"

namespace skylanders::portal {

namespace {

// The data blocks of a half, 21 of them, decrypted one after the other.
constexpr size_t kHalfBlocks = 21;
using Plain = std::array<uint8_t, kHalfBlocks * kBlockSize>;

// Data blocks `from` to `to` (counted without the trailers) from block `first` on; false when they can't be decrypted.
bool Decrypt(const FigureData& data, int first, size_t from, size_t to, Plain& plain) {
  size_t n = 0;
  for (int block = first; n < to; ++block) {
    if (block % 4 == 3) continue;
    if (n++ < from) continue;
    const auto bytes = DecryptFigureBlock(data, uint8_t(block));
    if (!bytes) return false;
    std::copy(bytes->begin(), bytes->end(), plain.begin() + (n - 1) * kBlockSize);
  }
  return true;
}

uint16_t Word(const Plain& p, size_t at) { return uint16_t(p[at] | (p[at + 1] << 8)); }

// The header's own checksum (+0x0E), the next three blocks' (+0x0C), and the rest's (+0x0A): three blocks followed by
// zeros up to 0x110 bytes on a Skylander or vehicle (`rest` 0), the half's other blocks on a trap (0x110) or a crystal
// (0x100). The number is at +0x09.
std::optional<uint8_t> MainNumber(const FigureData& data, int half, size_t rest) {
  Plain p{};
  const int first = kMainAreas[half].first;
  if (!Decrypt(data, first, 0, 1, p)) return std::nullopt;
  std::array<uint8_t, kBlockSize> header{};
  std::copy_n(p.begin(), kBlockSize, header.begin());
  header[0x0E] = 0x05;
  header[0x0F] = 0x00;
  if (Word(p, 0x0E) != FigureCrc16(header.data(), header.size())) return std::nullopt;
  if (!Decrypt(data, first, 1, rest ? kHalfBlocks : 7, p)) return std::nullopt;
  if (Word(p, 0x0C) != FigureCrc16(p.data() + kBlockSize, 3 * kBlockSize)) return std::nullopt;
  if (Word(p, 0x0A) != FigureCrc16(p.data() + 4 * kBlockSize, rest ? rest : 0x110)) return std::nullopt;
  return p[0x09];
}

// The bytes behind a half's first four blocks that its checksum covers on a toy whose area is the whole half, else 0.
size_t WholeRest(uint16_t id) {
  if (id >= 210 && id <= 220) return 0x110;  // traps, by element, Kaos last
  // Creation crystals: 680 to 689, by element. The other numbers here are no Sensei's (601 to 631) and only seen on
  // crystals (661 on a player's own one).
  if (id >= 632 && id <= 699) return 0x100;
  return 0;
}

// One checksum (+0x00) over its four blocks, with 06 01 in the checksum's own place; the number at +0x02.
std::optional<uint8_t> ExtraNumber(const FigureData& data, int half) {
  Plain p{};
  if (!Decrypt(data, kExtraAreas[half].first, 0, 4, p)) return std::nullopt;
  const uint16_t sum = Word(p, 0x00);
  p[0] = 0x06;
  p[1] = 0x01;
  if (sum != FigureCrc16(p.data(), 4 * kBlockSize)) return std::nullopt;
  return p[0x02];
}

}  // namespace

SaveAreas ReadSaveAreas(const FigureData& data) {
  SaveAreas areas;
  const size_t rest = WholeRest(ReadFigureId(data));
  for (int half = 0; half < 2; ++half) areas.main[half] = MainNumber(data, half, rest);
  if (rest) {
    areas.layout = SaveLayout::kWhole;
  } else if (areas.main[0] || areas.main[1]) {
    areas.layout = SaveLayout::kSplit;
    for (int half = 0; half < 2; ++half) areas.extra[half] = ExtraNumber(data, half);
  }
  return areas;
}

bool HeaderIsRight(const FigureData& data) {
  return uint16_t(data[0x1E] | (data[0x1F] << 8)) == FigureCrc16(data.data(), 0x1E);
}

bool SameToy(const FigureData& a, const FigureData& b) { return std::equal(a.begin(), a.begin() + 2 * kBlockSize, b.begin()); }

bool IsSigned(const FigureData& data) {
  const auto filled = [&](int block) {
    const auto at = data.begin() + size_t(block) * kBlockSize;
    return std::any_of(at, at + kBlockSize, [](uint8_t b) { return b != 0; });
  };
  return filled(kSignatureBlocks[0]) && filled(kSignatureBlocks[1]);
}

bool InSignature(const FigureData& data, int block) {
  return std::find(std::begin(kSignatureBlocks), std::end(kSignatureBlocks), block) != std::end(kSignatureBlocks) && IsSigned(data);
}

std::optional<uint8_t> SaveAreas::Number(const SaveArea& area) const {
  for (int half = 0; half < 2; ++half) {
    if (area == kMainAreas[half] || area == kHalves[half]) return main[half];
    if (area == kExtraAreas[half]) return extra[half];
  }
  return std::nullopt;
}

}  // namespace skylanders::portal
