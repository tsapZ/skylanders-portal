#pragma once

#include <cstdint>
#include <optional>

#include "portal/portal_device.h"

namespace skylanders::portal {

// A toy keeps every save twice, so a write that is cut off never costs both: the games write the older copy, its header
// (with a number one higher and the checksums) last, and only then take that one as the newer. Read in Spyro's Adventure's
// and Imaginators' code (2026-12-24) and checked against the checksums of 100 played figures, 97 fit:
//   - kSplit: Skylanders and vehicles. A main area, seven data blocks from 8 or 36 on, and from Giants on an extra one,
//     four data blocks from 17 or 45 on. Each pair of areas has its own numbers: the newer main area and the newer extra
//     area can lie in different halves.
//   - kWhole: traps and creation crystals. One area is the whole half, 8 to 35 or 36 to 63, under the main header.
// Which one it is follows from the toy's id. The checksums alone can't tell: on a trap with one or two villains nothing
// lies behind the first records, and then a Skylander's fits as well (521 figure files, 2026-12-24: every saved trap has
// its own checksum right, every saved crystal too, and none of the others has either).
enum class SaveLayout { kUnknown, kSplit, kWhole };

// The blocks `first` to `last` (sector trailers in between are not part of it) and the one that is written last, -1: none.
struct SaveArea {
  int first = 0;
  int last = 0;
  int header = -1;
  bool Has(int block) const { return block >= first && block <= last && block % 4 != 3; }
  bool operator==(const SaveArea&) const = default;
};
inline constexpr SaveArea kMainAreas[2] = {{8, 16, 8}, {36, 44, 36}};
inline constexpr SaveArea kExtraAreas[2] = {{17, 35, 17}, {45, 63, 45}};
inline constexpr SaveArea kHalves[2] = {{8, 35, 8}, {36, 63, 36}};

// A figure's save areas, read once: decrypting them is the slow part.
struct SaveAreas {
  // kUnknown: a figure that isn't a trap or a crystal and has no whole main area (a new one, or one this doesn't know).
  SaveLayout layout = SaveLayout::kUnknown;
  std::optional<uint8_t> main[2], extra[2];  // the number of each area that is whole
  // Of one of the areas above; a half's is its main area's. nullopt: its checksums are wrong, it is empty, or it can't be
  // decrypted.
  std::optional<uint8_t> Number(const SaveArea& area) const;
};
SaveAreas ReadSaveAreas(const FigureData& data);

// Whether the checksum in block 1 over the toy's number and what it is (blocks 0 and 1) is right. It is on every real toy;
// where it isn't, one of the two was read wrong or the toy is broken, and nothing on it can be read or written.
bool HeaderIsRight(const FigureData& data);

// Whether both are the same toy: blocks 0 and 1, its number and what it is, are equal. The key of every other block is made
// from these two, so the data of one toy is unreadable on another.
bool SameToy(const FigureData& a, const FigureData& b);

// Imaginators' own toys have a signature over blocks 0 and 1 in these four, and the game refuses a toy whose signature
// isn't right. Nobody but the maker can make a new one, so nothing may ever be written there. None of the four is in a save
// of such a toy. On all other toys blocks 2 and 4 are zero (521 figure files, 2026-12-24), and 34 and 62 may be save data (a
// trap's).
inline constexpr int kSignatureBlocks[4] = {2, 4, 34, 62};
bool IsSigned(const FigureData& data);
// `block` is one of a signed toy's signature.
bool InSignature(const FigureData& data, int block);

// Whether number `a` is the older of two areas' (they go round after 255).
inline bool OlderSaveNumber(uint8_t a, uint8_t b) { return a != b && uint8_t(b - a) < 0x80; }

}  // namespace skylanders::portal
