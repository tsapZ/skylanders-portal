#include "portal/figure_stats.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>

#include "portal/figure_catalog.h"
#include "portal/figure_crypto.h"
#include "portal/figure_file.h"

namespace skylanders::portal {

namespace {

using Block = FigureBlock;

// Offsets from an area's first block; each block is 16 bytes and every fourth block (a sector
// trailer) holds no save data, so an area spans blocks 0..6 of its start.
//   +0x00 u24 XP (Spyro's Adventure part, up to 33000; all of it on a creation crystal)
//   +0x03 u16 gold  +0x05 u32 play time (s)
//   +0x09 u8 sequence  +0x0E u16 header CRC
//   +0x10 u24 Flags1: upgrade bits 0-9, then the element collection (on a creation crystal all
//        fourteen upgrade bits, then the element collection)
//   +0x13 u8 platforms  +0x14 u8 hat (Spyro's Adventure; u16 on a creation crystal, any game's)
//   +0x16 bit 0: the second area pair's XP counts
//   +0x20, +0x40 nickname, UTF-16LE, 8 characters each (UTF-8 on a creation crystal)
//   +0x50 last placed: u8 minute, hour, day, month, u16 year  +0x5A u16 hero points
// Second pair, from its first block:
//   +0x02 u8 sequence  +0x03 u16 XP (Giants part, up to 63500)  +0x05 u8 hat (Giants)
//   +0x06 u16 Flags2: upgrade bits 10-13 in its bits 0-3 (Wow Pow, Sky-Chi on a Sensei, and the
//        other path's three, kept when a path is switched), then more of the element collection
//        and the accolade rank
//   +0x08 u32 XP (Swap Force part)  +0x0C u8 hat (Swap Force, Trap Team)
//   +0x0E u8 hat (SuperChargers on, its number minus 256: Enigma's 13 is hat 269, the game's
//        "Gold Rusher-Zahnradkappe"; minus 255 gave its neighbour 268, SuperChargersRecomp #9)
//   On a creation crystal the second pair holds its creation, the copy after the main area in use,
//   from the byte '0' on; empty or without that byte on a blank crystal.
//   Its battle class is seven bits in there (CreationClass below).
constexpr uint8_t kAreas[2] = {0x08, 0x24};
constexpr uint8_t kExtraAreas[2] = {0x11, 0x2D};

uint16_t ReadU16LE(const uint8_t* p) {
  return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t ReadU32LE(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

bool RawBlockEmpty(const FigureData& data, uint8_t block) {
  const uint8_t* p = data.data() + size_t(block) * kBlockSize;
  return std::all_of(p, p + kBlockSize, [](uint8_t b) { return b == 0; });
}

// The bytes of an area from its first block on (16 bytes per block, 0x70 in all), decrypted.
std::optional<std::array<uint8_t, 0x70>> ReadArea(const FigureData& data, uint8_t start) {
  std::array<uint8_t, 0x70> area{};
  for (uint8_t i = 0; i < 7; ++i) {
    const auto block = DecryptFigureBlock(data, uint8_t(start + i));
    if (!block) return std::nullopt;
    std::memcpy(area.data() + i * kBlockSize, block->data(), kBlockSize);
  }
  return area;
}

// The battle class in a creation crystal's creation, `area` being its first seven blocks as ReadArea gives them; nullopt
// for a layout the game doesn't take. As Imaginators reads it (2026-12-24, the disc's program at 82E94D50, 82E70720 and
// 82E88600; the title update 1.1.0's is the same code at 82E96898, 82E720B0 and 82E89F28):
//   - the creation is the data blocks without the sector trailers. Its first byte is '0', with the signature of the
//     values' layout at +0x08, or 0xEA in an older form without those 8 bytes, where the signature is the first word.
//     The game takes nothing else, and it has one layout (LooseData/GlobalCYOSParams.igz, 74 values).
//   - the values are packed bit by bit, low bits first, from bit 96 on (bit 32 in the older form): parts, sizes, colours,
//     the three powers, then "Class" at bit 568 with 7 bits, all ones for none. The top bit of its byte is the aura's.
// Until then the byte before it was taken for the class. It holds the upper bits of "TertiaryPower", the secret
// technique: the same within a class while its number lies in that class's own four, as on the premade crystals.
std::optional<uint8_t> CreationClass(const std::array<uint8_t, 0x70>& area) {
  constexpr uint32_t kSignature = 0x458D186A;
  constexpr uint32_t kOldSignature = 0x4A5B9DEA;  // its low byte is the 0xEA
  constexpr uint8_t kClassByte = 0x47;            // bit 568
  constexpr uint8_t kNone = 0x7F;
  uint8_t at = kClassByte;
  if (area[0x00] == '0') {
    if (ReadU32LE(&area[0x08]) != kSignature) return std::nullopt;
  } else if (area[0x00] == 0xEA) {
    if (ReadU32LE(&area[0x00]) != kOldSignature) return std::nullopt;
    at -= 0x08;
  } else {
    return std::nullopt;
  }
  // The third block of the area (blocks 0x13 and 0x2F) is the sector trailer.
  const uint8_t value = area[at + (at >= 0x20 ? kBlockSize : 0)] & 0x7F;
  if (value == kNone) return std::nullopt;
  return value;
}

// nullopt when the crypto provider fails and the header cannot be checked, otherwise whether it
// checks out. Keeping the two apart lets the writers refuse the whole figure on provider failure
// instead of mistaking it for an area that simply has no save data.
std::optional<bool> HeaderValid(const FigureData& data, uint8_t start) {
  if (RawBlockEmpty(data, start)) return false;
  const auto decrypted = DecryptFigureBlock(data, start);
  if (!decrypted) return std::nullopt;
  Block header = *decrypted;
  const uint16_t stored = ReadU16LE(&header[0x0E]);
  header[0x0E] = 0x05;
  header[0x0F] = 0x00;
  return stored == FigureCrc16(header.data(), header.size());
}

// Of two copies, the one whose sequence byte is one more than the other's is the newer.
int Newer(uint8_t sequence0, uint8_t sequence1) {
  return uint8_t(sequence0 + 1) == sequence1 ? 1 : 0;
}

// The Swap Force level table (supersedes earlier games' lower per-tier caps); total XP is the sum
// of every generation's part once the figure has been in a game new enough to add it.
constexpr std::array<uint32_t, 20> kFirstLevels = {
    0,      1000,   2200,   3800,   6000,   9000,   13000,  18200,  24800,  33000,
    42700,  53900,  66600,  80800,  96500,  113700, 132400, 152600, 174300, 197500,
};

// Imaginators' table goes on to level 80 (_xpRequiredForLevelMap, the same in every character's file, read 2026-12-24):
// 220000 for level 21, then 20000 more for each, 1400000 for the last. Only an Imaginator gets there. Its most is 15 and one
// for every Sensei toy in the player's collection, 65 at most (the disc's program at 82F38B50 and 829F2420), so that limit
// is the save's and not on the crystal; every other Skylander's most is 20. At its most the game cuts the XP to that
// level's, so the XP on the figure alone always gives the level the game shows.
constexpr std::array<uint32_t, 80> kLevelXpTable = [] {
  std::array<uint32_t, 80> table{};
  for (size_t i = 0; i < table.size(); ++i) {
    table[i] = i < kFirstLevels.size() ? kFirstLevels[i] : uint32_t(220000 + 20000 * (i - kFirstLevels.size()));
  }
  return table;
}();

// `top`: the kind's highest level, 20 or an Imaginator's 80.
uint8_t LevelForXp(uint32_t total_xp, size_t top) {
  uint8_t level = 1;
  for (size_t i = 0; i < top; ++i) {
    if (total_xp >= kLevelXpTable[i]) level = static_cast<uint8_t>(i + 1);
  }
  return level;
}

std::string Utf16ToUtf8(const uint8_t* p, size_t max_chars) {
  std::string out;
  for (size_t i = 0; i < max_chars; ++i) {
    const char16_t c = static_cast<char16_t>(ReadU16LE(p + 2 * i));
    if (c == 0) break;
    if (c < 0x80) {
      out.push_back(static_cast<char>(c));
    } else if (c < 0x800) {
      out.push_back(static_cast<char>(0xC0 | (c >> 6)));
      out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    } else {
      out.push_back(static_cast<char>(0xE0 | (c >> 12)));
      out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    }
  }
  return out;
}

// Whether a toy is a vehicle: an entry with its id is under "Vehicles" or "Vehicle Variants". A
// vehicle's own entry may be elsewhere ("Chase Variants": Patina Shield Striker), and neither that
// category nor an id range tells vehicles apart (it also holds Skylanders; 3200-3204 are items).
bool IsVehicle(uint16_t id) {
  const auto all = AllSkylanders();
  return std::any_of(all.begin(), all.end(), [id](const SkylanderInfo& s) {
    return s.id == id && (s.category == "Vehicles" || s.category == "Vehicle Variants");
  });
}

// A created figure's name is UTF-8 (CPortalTag), so letters with accents are kept. Up to the
// first zero; control characters (C0 and C1) and bytes that are not well-formed UTF-8 are left out.
std::string CleanUtf8(const uint8_t* p, size_t size) {
  std::string out;
  size_t i = 0;
  while (i < size && p[i] != 0) {
    const uint8_t c = p[i];
    if (c < 0x80) {
      if (c >= 0x20 && c != 0x7F) out.push_back(char(c));
      ++i;
      continue;
    }
    const size_t length = c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
    bool ok = length != 0 && i + length <= size;
    for (size_t k = 1; ok && k < length; ++k) ok = (p[i + k] & 0xC0) == 0x80;
    // No overlong forms, surrogates or code points past U+10FFFF.
    if (ok && length == 3) ok = !(c == 0xE0 && p[i + 1] < 0xA0) && !(c == 0xED && p[i + 1] >= 0xA0);
    if (ok && length == 4) ok = !(c == 0xF0 && p[i + 1] < 0x90) && !(c == 0xF4 && p[i + 1] >= 0x90);
    if (!ok) {
      ++i;
      continue;
    }
    // C1 controls (U+0080 to U+009F) are left out like the C0 ones.
    if (!(c == 0xC2 && p[i + 1] < 0xA0)) out.append(reinterpret_cast<const char*>(p + i), length);
    i += length;
  }
  return out;
}

}  // namespace

int UpgradeCount(const FigureStats& stats) { return std::popcount(uint16_t(stats.upgrades & ~3u)); }

int UpgradePath(const FigureStats& stats) {
  if (!(stats.upgrades & 1)) return 0;
  return (stats.upgrades & 2) ? 2 : 1;
}

std::optional<FigureStats> ParseFigureStats(const FigureData& data) {
  const auto valid0 = HeaderValid(data, kAreas[0]);
  const auto valid1 = HeaderValid(data, kAreas[1]);
  if (!valid0 || !valid1) return std::nullopt;  // provider failure
  if (!*valid0 && !*valid1) return std::nullopt;
  int which = *valid0 ? 0 : 1;
  if (*valid0 && *valid1) {
    const auto header0 = DecryptFigureBlock(data, kAreas[0]);
    const auto header1 = DecryptFigureBlock(data, kAreas[1]);
    if (!header0 || !header1) return std::nullopt;
    which = Newer((*header0)[0x09], (*header1)[0x09]);
  }
  const auto area_bytes = ReadArea(data, kAreas[which]);
  if (!area_bytes) return std::nullopt;
  const auto& area = *area_bytes;

  FigureStats stats{};
  stats.gold = ReadU16LE(&area[0x03]);
  stats.play_seconds = ReadU32LE(&area[0x05]);
  stats.platforms = area[0x13];
  stats.hat = area[0x14];
  stats.hero_points = ReadU16LE(&area[0x5A]);
  // Imaginators' creation crystals keep their Imaginator's own name there, and their second area
  // pair holds the creation, not the later games' hats (seen on 54 premade crystals: the names as
  // 8-bit text, "DARK KNIGHT", up to 32 characters; hat bytes all over the range). The text is
  // UTF-8, as for every created figure.
  const SkylanderInfo* sky = FindSkylander(ReadFigureId(data), ReadFigureVariant(data));
  const bool crystal = sky && sky->category == "Creation Crystals";
  // The nickname's two halves sit in blocks +2 and +4 (block +3 is the sector trailer).
  std::array<uint8_t, 0x20> nick{};
  std::memcpy(nick.data(), &area[0x20], 0x10);
  std::memcpy(nick.data() + 0x10, &area[0x40], 0x10);
  if (crystal) {
    stats.nickname = CleanUtf8(nick.data(), nick.size());
  } else {
    stats.nickname = Utf16ToUtf8(nick.data(), 16);
  }
  const FigureDate date{ReadU16LE(&area[0x54]), area[0x53], area[0x52], area[0x51], area[0x50]};
  if (date.year >= 2011 && date.year < 2100 && date.month >= 1 && date.month <= 12 &&
      date.day >= 1 && date.day <= 31 && date.hour < 24 && date.minute < 60) {
    stats.last_played = date;
  }

  // The game's upgrade bits (AbilityFlags, Skylanders Imaginators' CPortalTag): Flags1's first ten
  // and Flags2's first four after them. Flags1's bits 10 and up and Flags2's bits 4 and up hold the
  // element collection and the accolade rank, not upgrades.
  const uint32_t flags1 = uint32_t(area[0x10]) | (uint32_t(area[0x11]) << 8) | (uint32_t(area[0x12]) << 16);
  uint16_t flags2 = 0;
  uint32_t xp = uint32_t(area[0x00]) | (uint32_t(area[0x01]) << 8) | (uint32_t(area[0x02]) << 16);
  // The second pair has its own sequence; an empty copy (raw zeros) never counts.
  const bool extra0 = !RawBlockEmpty(data, kExtraAreas[0]);
  const bool extra1 = !RawBlockEmpty(data, kExtraAreas[1]);
  if (extra0 || extra1) {
    const auto e0 = DecryptFigureBlock(data, kExtraAreas[0]);
    const auto e1 = DecryptFigureBlock(data, kExtraAreas[1]);
    if (!e0 || !e1) return std::nullopt;
    // On a creation crystal these blocks hold its creation instead: CPortalTag::getCreatorData takes
    // the 0xD0 bytes right after the main area in use, so the copy follows that area and has no
    // sequence of its own.
    const bool newer1 = crystal ? which == 1 : !extra0 || (extra1 && Newer((*e0)[0x02], (*e1)[0x02]));
    const Block& extra = newer1 ? *e1 : *e0;
    const auto extra_area = ReadArea(data, kExtraAreas[newer1 ? 1 : 0]);
    if (!extra_area) return std::nullopt;
    // A raw-empty copy decrypts to noise.
    if (crystal && (newer1 ? extra1 : extra0)) stats.battle_class = CreationClass(*extra_area);
    flags2 = ReadU16LE(&extra[0x06]);
    // A crystal counts only the first part: the later games' parts would be bytes of its creation.
    if (!crystal && (area[0x16] & 1)) xp += ReadU16LE(&extra[0x03]) + ReadU32LE(&extra[0x08]);
    // The newest game's hat slot that is set wins.
    if (crystal) {
      // One number for every game's hats, where the first game's was (82D64B00).
      stats.hat = ReadU16LE(&area[0x14]);
    } else if (extra[0x0E]) {
      stats.hat = uint16_t(extra[0x0E] + 256);
    } else if (extra[0x0C]) {
      stats.hat = extra[0x0C];
    } else if (extra[0x05]) {
      stats.hat = extra[0x05];
    }
  }
  // Vehicles wear no hat: those bytes mean something else on them (Shield Striker showed a
  // "Kampfhut", SuperChargersRecomp #9).
  // Their Flags2 bits are mods unlocked, not upgrades, so a vehicle's upgrades stay the u16 at +0x10.
  const bool vehicle = sky && IsVehicle(sky->id);
  if (vehicle) stats.hat = 0;
  // A creation crystal keeps all fourteen bits in Flags1, its element collection after them.
  stats.upgrades = vehicle   ? uint16_t(flags1)
                   : crystal ? uint16_t(flags1 & 0x3FFF)
                             : uint16_t((flags1 & 0x3FF) | ((flags2 & 0xF) << 10));
  stats.xp = xp;
  const size_t top = crystal ? kLevelXpTable.size() : kFirstLevels.size();
  stats.level = LevelForXp(xp, top);
  stats.level_xp = kLevelXpTable[stats.level - 1];
  stats.next_xp = stats.level < top ? kLevelXpTable[stats.level] : 0;
  return stats;
}

int LevelOfXp(uint32_t xp) { return LevelForXp(xp, kFirstLevels.size()); }

uint32_t LevelStartXp(int level) { return kFirstLevels[size_t(std::clamp(level, 1, int(kFirstLevels.size())) - 1)]; }

bool CreateFigureSaveArea(FigureData& data, uint16_t gold, uint32_t xp) {
  xp = std::min<uint32_t>(xp, 33000);  // Spyro's Adventure's part ends at its level 10
  // An area's 7 data blocks from its first block on, the sector trailers (every 4th block) skipped.
  const auto data_blocks = [](uint8_t start) {
    std::array<uint8_t, 7> out{};
    size_t n = 0;
    for (int b = start; n < out.size(); ++b) {
      if (b % 4 != 3) out[n++] = uint8_t(b);
    }
    return out;
  };
  for (const uint8_t start : kAreas) {
    for (const uint8_t b : data_blocks(start)) {
      if (!RawBlockEmpty(data, b)) return false;
    }
  }
  std::array<uint8_t, 7 * kBlockSize> area{};
  area[0x00] = uint8_t(xp);
  area[0x01] = uint8_t(xp >> 8);
  area[0x02] = uint8_t(xp >> 16);
  area[0x03] = uint8_t(gold);
  area[0x04] = uint8_t(gold >> 8);
  area[0x09] = 1;  // the sequence of a first save
  std::array<uint8_t, 0x110> tail{};  // data blocks 4-6, then zeros
  std::memcpy(tail.data(), area.data() + 4 * kBlockSize, 3 * kBlockSize);
  const uint16_t crc_tail = FigureCrc16(tail.data(), tail.size());
  area[0x0A] = uint8_t(crc_tail);
  area[0x0B] = uint8_t(crc_tail >> 8);
  const uint16_t crc_body = FigureCrc16(area.data() + kBlockSize, 3 * kBlockSize);
  area[0x0C] = uint8_t(crc_body);
  area[0x0D] = uint8_t(crc_body >> 8);
  area[0x0E] = 0x05;
  area[0x0F] = 0x00;
  const uint16_t crc_header = FigureCrc16(area.data(), kBlockSize);
  area[0x0E] = uint8_t(crc_header);
  area[0x0F] = uint8_t(crc_header >> 8);
  // Every block encrypted before any is written: a provider failure leaves the figure as it was.
  const auto blocks = data_blocks(kAreas[1]);
  std::array<Block, 7> encrypted{};
  for (size_t i = 0; i < blocks.size(); ++i) {
    Block plain{};
    std::memcpy(plain.data(), area.data() + i * kBlockSize, kBlockSize);
    const auto enc = EncryptFigureBlock(data, blocks[i], plain);
    if (!enc) return false;
    encrypted[i] = *enc;
  }
  for (size_t i = 0; i < blocks.size(); ++i) {
    std::memcpy(data.data() + size_t(blocks[i]) * kBlockSize, encrypted[i].data(), kBlockSize);
  }
  return true;
}

bool SetFigureGold(FigureData& data, uint16_t gold) {
  struct PendingWrite {
    uint8_t start;
    Block encrypted;
  };
  std::array<PendingWrite, 2> pending{};
  size_t pending_count = 0;
  for (const uint8_t start : kAreas) {
    const auto valid = HeaderValid(data, start);
    if (!valid) return false;  // provider failure: leave the figure as it is
    if (!*valid) continue;
    const auto decrypted = DecryptFigureBlock(data, start);
    if (!decrypted) return false;
    Block header = *decrypted;
    header[0x03] = uint8_t(gold);
    header[0x04] = uint8_t(gold >> 8);
    header[0x0E] = 0x05;
    header[0x0F] = 0x00;
    const uint16_t crc = FigureCrc16(header.data(), header.size());
    header[0x0E] = uint8_t(crc);
    header[0x0F] = uint8_t(crc >> 8);
    const auto encrypted = EncryptFigureBlock(data, start, header);
    if (!encrypted) return false;
    pending[pending_count++] = {start, *encrypted};
  }
  if (pending_count == 0) return false;
  // Encrypt every area before touching the figure, so a failure cannot leave a half-written one.
  for (size_t i = 0; i < pending_count; ++i) {
    std::memcpy(data.data() + size_t(pending[i].start) * kBlockSize, pending[i].encrypted.data(), kBlockSize);
  }
  return true;
}

}  // namespace skylanders::portal
