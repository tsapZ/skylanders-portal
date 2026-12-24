#include "portal/save_area.h"

#include <algorithm>
#include <array>
#include <iterator>

#include "portal/figure_crypto.h"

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

struct MainArea {
  bool split = false, whole = false;  // the checksums are right for this layout
  uint8_t number = 0;
};

// The header's own checksum (+0x0E), the next three blocks' (+0x0C), and the rest's (+0x0A): three blocks followed by
// zeros up to 0x110 bytes on a Skylander or vehicle, the half's other blocks on a trap (0x110) or a crystal (0x100).
MainArea ReadMain(const FigureData& data, int half) {
  MainArea area;
  Plain p{};
  const int first = kMainAreas[half].first;
  if (!Decrypt(data, first, 0, 1, p)) return area;
  std::array<uint8_t, kBlockSize> header{};
  std::copy_n(p.begin(), kBlockSize, header.begin());
  header[0x0E] = 0x05;
  header[0x0F] = 0x00;
  if (Word(p, 0x0E) != FigureCrc16(header.data(), header.size())) return area;
  if (!Decrypt(data, first, 1, kHalfBlocks, p)) return area;
  if (Word(p, 0x0C) != FigureCrc16(p.data() + kBlockSize, 3 * kBlockSize)) return area;
  constexpr size_t kRest = 4 * kBlockSize;
  std::array<uint8_t, 0x110> padded{};
  std::copy_n(p.begin() + kRest, 3 * kBlockSize, padded.begin());
  const uint16_t rest = Word(p, 0x0A);
  area.split = rest == FigureCrc16(padded.data(), padded.size());
  area.whole = rest == FigureCrc16(p.data() + kRest, 0x110) || rest == FigureCrc16(p.data() + kRest, 0x100);
  area.number = p[0x09];
  return area;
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
  const MainArea main[2] = {ReadMain(data, 0), ReadMain(data, 1)};
  // With nothing behind the main area both readings fit, and splitting it is right for either.
  if (main[0].split || main[1].split) {
    areas.layout = SaveLayout::kSplit;
  } else if (main[0].whole || main[1].whole) {
    areas.layout = SaveLayout::kWhole;
  }
  for (int half = 0; half < 2; ++half) {
    if (main[half].split || main[half].whole) areas.main[half] = main[half].number;
    if (areas.layout == SaveLayout::kSplit) areas.extra[half] = ExtraNumber(data, half);
  }
  return areas;
}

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
