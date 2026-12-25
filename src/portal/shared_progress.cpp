#include "portal/shared_progress.h"

#include <algorithm>
#include <cstring>
#include <string_view>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/figure_crypto.h"
#include "portal/figure_file.h"
#include "portal/figure_stats.h"

namespace skylanders::portal {

namespace {

// The fields are figure_stats.cpp's. Here an area is its data blocks one after the other, the sector trailers left out:
//   main (blocks 0x08 or 0x24 on, 7 data blocks): +0x00 u24 XP (Spyro's Adventure's part), +0x03 u16 gold, +0x09 sequence,
//     three checksums at +0x0A (blocks 4-6 and 0xE0 zeros), +0x0C (blocks 1-3) and +0x0E (the header with 05 00 in its
//     place), +0x10 upgrade bits 0-9, +0x16 bit 0: the second pair's XP counts
//   extra (blocks 0x11 or 0x2D on, 4 data blocks): +0x00 its checksum (over all 4 with 06 01 in its place; found over the
//     test copies of all games' figures 2026-12-24, traps have another layout), +0x02 sequence, +0x03 u16 XP (Giants'
//     part), +0x06 upgrade bits 10-13 in its bits 0-3, +0x08 u32 XP (Swap Force's part)
//   Heroic Challenges: main +0x46 u32, a bit for each of Spyro's Adventure's 32 (it loads them at 8275A8C8 and saves them at
//     8275AC68; the bonuses are added up from the bits each time). Giants' own 24: extra +0x14, three bytes, a bit each.
//     Swap Force adds up the boosts of both (sub_82A76698, CHeroicChallengeBoostComponent): it holds the areas at +168 and
//     +280 of its figure and reads four bytes at +238 (_spyroChallengeBoosts) and three at +300 (_giantChallengeBoosts).
//   the hats: main +0x14, extra +0x05, +0x0C, +0x0E; the nickname: main, blocks 2 and 3
constexpr size_t kMainBlocks = 7;
constexpr size_t kExtraBlocks = 4;
constexpr std::array<uint8_t, 2> kMainStarts = {0x08, 0x24};
constexpr std::array<uint8_t, 2> kExtraStarts = {0x11, 0x2D};
constexpr size_t kMainSequence = 0x09;
constexpr size_t kExtraSequence = 0x02;

// The parts of the XP: level 10 is Spyro's Adventure's most, 15 Giants' (33000 + 63500); the rest is Swap Force's.
constexpr uint32_t kAdventureXp = 33000;
constexpr uint32_t kGiantsXp = 63500;

constexpr size_t kHeroic = 0x46;
constexpr size_t kGiantsHeroic = 0x14;
constexpr size_t kMainHat = 0x14;
constexpr std::array<size_t, 3> kExtraHats = {0x05, 0x0C, 0x0E};
constexpr size_t kNickname = 0x20;

// SuperChargers' remakes, each with the id of the Skylander it remakes (SharedRules::remakes_are_versions).
struct Remake {
  uint16_t id, of;
};
constexpr std::array<Remake, 8> kRemakes = {{
    {3413, 100},   // Hurricane Jet-Vac
    {3414, 19},    // Double Dare Trigger Happy
    {3415, 26},    // Super Shot Stealth Elf
    {3416, 5},     // Shark Shooter Terrafin
    {3417, 3012},  // Bone Bash Roller Brawl
    {3420, 108},   // Big Bubble Pop Fizz
    {3421, 9},     // Lava Lance Eruptor
    {3422, 14},    // Deep Dive Gill Grunt
}};
const Remake* RemakeOf(uint16_t id) {
  for (const Remake& remake : kRemakes) {
    if (remake.id == id) return &remake;
  }
  return nullptr;
}

constexpr int kFirstUpgradeBit = 2;
constexpr int kWowPowBit = 10;
constexpr int kAlternateBit = 11;
constexpr int kYearShift = 12;  // of the variant

uint16_t U16(const uint8_t* p) { return uint16_t(p[0] | (uint16_t(p[1]) << 8)); }
uint32_t U32(const uint8_t* p) { return uint32_t(U16(p)) | (uint32_t(U16(p + 2)) << 16); }
void Put16(uint8_t* p, uint16_t v) {
  p[0] = uint8_t(v);
  p[1] = uint8_t(v >> 8);
}
void Put32(uint8_t* p, uint32_t v) {
  Put16(p, uint16_t(v));
  Put16(p + 2, uint16_t(v >> 16));
}

template <size_t Blocks>
constexpr std::array<uint8_t, Blocks> DataBlocks(uint8_t start) {
  std::array<uint8_t, Blocks> out{};
  size_t n = 0;
  for (uint8_t b = start; n < Blocks; ++b) {
    if (b % 4 != 3) out[n++] = b;
  }
  return out;
}

template <size_t Blocks>
using Area = std::array<uint8_t, Blocks * kBlockSize>;
using MainArea = Area<kMainBlocks>;
using ExtraArea = Area<kExtraBlocks>;

template <size_t Blocks>
bool Blank(const FigureData& data, uint8_t start) {
  for (const uint8_t block : DataBlocks<Blocks>(start)) {
    const uint8_t* p = data.data() + size_t(block) * kBlockSize;
    if (!std::all_of(p, p + kBlockSize, [](uint8_t b) { return b == 0; })) return false;
  }
  return true;
}

template <size_t Blocks>
bool ReadBlocks(const FigureData& data, uint8_t start, Area<Blocks>& area) {
  size_t at = 0;
  for (const uint8_t block : DataBlocks<Blocks>(start)) {
    const auto plain = DecryptFigureBlock(data, block);
    if (!plain) return false;
    std::memcpy(area.data() + at, plain->data(), kBlockSize);
    at += kBlockSize;
  }
  return true;
}

// Only the blocks that differ from `before`, so everything else stays the game's own bytes.
template <size_t Blocks>
bool WriteBlocks(FigureData& data, uint8_t start, const Area<Blocks>& area, const Area<Blocks>* before) {
  size_t at = 0;
  for (const uint8_t block : DataBlocks<Blocks>(start)) {
    if (!before || std::memcmp(area.data() + at, before->data() + at, kBlockSize) != 0) {
      FigureBlock plain{};
      std::memcpy(plain.data(), area.data() + at, kBlockSize);
      const auto encrypted = EncryptFigureBlock(data, block, plain);
      if (!encrypted) return false;
      std::memcpy(data.data() + size_t(block) * kBlockSize, encrypted->data(), kBlockSize);
    }
    at += kBlockSize;
  }
  return true;
}

uint16_t BodyCrc(const MainArea& area) { return FigureCrc16(area.data() + kBlockSize, 3 * kBlockSize); }
uint16_t TailCrc(const MainArea& area) {
  std::array<uint8_t, 3 * kBlockSize + 0xE0> tail{};
  std::memcpy(tail.data(), area.data() + 4 * kBlockSize, 3 * kBlockSize);
  return FigureCrc16(tail.data(), tail.size());
}
uint16_t HeaderCrc(const MainArea& area) {
  FigureBlock header{};
  std::memcpy(header.data(), area.data(), kBlockSize);
  Put16(&header[0x0E], 0x0005);
  return FigureCrc16(header.data(), header.size());
}
uint16_t ExtraCrc(ExtraArea area) {
  Put16(area.data(), 0x0106);
  return FigureCrc16(area.data(), area.size());
}

bool Whole(const MainArea& area) {
  return U16(&area[0x0E]) == HeaderCrc(area) && U16(&area[0x0C]) == BodyCrc(area) && U16(&area[0x0A]) == TailCrc(area);
}
bool Whole(const ExtraArea& area) { return U16(area.data()) == ExtraCrc(area); }

void Seal(MainArea& area) {
  Put16(&area[0x0A], TailCrc(area));
  Put16(&area[0x0C], BodyCrc(area));
  Put16(&area[0x0E], HeaderCrc(area));  // last: it covers the other two
}
void Seal(ExtraArea& area) { Put16(area.data(), ExtraCrc(area)); }

template <size_t Blocks>
struct Pair {
  std::array<Area<Blocks>, 2> area{};
  std::array<bool, 2> whole{};
  bool blank = true;  // both never written
  int newest = -1;    // of the whole ones
};

template <size_t Blocks>
bool ReadPair(const FigureData& data, const std::array<uint8_t, 2>& starts, size_t sequence, Pair<Blocks>& pair) {
  for (size_t i = 0; i < 2; ++i) {
    if (Blank<Blocks>(data, starts[i])) continue;
    pair.blank = false;
    if (!ReadBlocks<Blocks>(data, starts[i], pair.area[i])) return false;
    pair.whole[i] = Whole(pair.area[i]);
  }
  if (pair.whole[0] && pair.whole[1]) {
    pair.newest = uint8_t(pair.area[0][sequence] + 1) == pair.area[1][sequence] ? 1 : 0;
  } else if (pair.whole[0] || pair.whole[1]) {
    pair.newest = pair.whole[0] ? 0 : 1;
  }
  return true;
}

// Where a path's upgrades lie. Every character on the discs has one of these two (their upgrade lists, 2026-12-24): four
// basic ones and three on a path, or, a Swapper's half, three and two. The Soul Gem comes after the path's.
struct Layout {
  int path_bit;
  int path_length;

  uint16_t PathMask() const { return uint16_t((1 << path_length) - 1); }
  // The basic upgrades and the Soul Gem.
  uint16_t CommonMask() const {
    const int soul_gem = path_bit + path_length;
    return uint16_t(((1 << path_bit) - (1 << kFirstUpgradeBit)) | (1 << soul_gem));
  }
};

Layout LayoutOf(uint16_t id) {
  const bool half = (id >= 1000 && id <= 1015) || (id >= 2000 && id <= 2015);
  return half ? Layout{5, 2} : Layout{6, 3};
}

// Whether the figure is a Skylander of Spyro's Adventure or Giants, the two games with the challenges. In the areas of later
// ones nobody has seen anything there, so nothing is touched.
bool HasHeroic(const FigureData& data) {
  const auto character = SharedCharacter(ReadFigureId(data), SharedRules{});
  return character && (*character < 32 || (*character >= 100 && *character <= 115));
}
uint32_t U24(const uint8_t* p) { return uint32_t(U16(p)) | (uint32_t(p[2]) << 16); }

struct Figure {
  Pair<kMainBlocks> main;
  Pair<kExtraBlocks> extra;
};

SharedState ReadFigure(const FigureData& data, Figure& figure) {
  if (!SharedCharacter(ReadFigureId(data))) return SharedState::kNotShared;
  if (!ReadPair(data, kMainStarts, kMainSequence, figure.main) ||
      !ReadPair(data, kExtraStarts, kExtraSequence, figure.extra)) {
    return SharedState::kCryptoFailed;
  }
  if (figure.main.blank && figure.extra.blank) return SharedState::kNeverPlayed;
  if (figure.main.newest < 0 || (!figure.extra.blank && figure.extra.newest < 0)) return SharedState::kDamaged;
  return SharedState::kOk;
}

uint32_t PlaySeconds(const Figure& figure) { return U32(&figure.main.area[size_t(figure.main.newest)][0x05]); }

SharedProgress ProgressOf(const FigureData& data, const Figure& figure, const SharedRules& rules) {
  const MainArea& main = figure.main.area[size_t(figure.main.newest)];
  const ExtraArea* extra = figure.extra.newest < 0 ? nullptr : &figure.extra.area[size_t(figure.extra.newest)];
  const Layout layout = LayoutOf(ReadFigureId(data));
  SharedProgress out;
  out.xp = uint32_t(U16(main.data())) | (uint32_t(main[0x02]) << 16);
  if (extra && (main[0x16] & 1)) out.xp += U16(&(*extra)[0x03]) + U32(&(*extra)[0x08]);
  out.gold = U16(&main[0x03]);
  const uint32_t bits = (U16(&main[0x10]) & 0x3FF) | (extra ? uint32_t(U16(&(*extra)[0x06]) & 0xF) << kWowPowBit : 0);
  out.path = (bits & 1) ? ((bits & 2) ? 2 : 1) : 0;
  out.upgrades = uint16_t(bits & layout.CommonMask());
  // None chosen counts as the first: neither has upgrades then.
  const size_t chosen = out.path == 2 ? 1 : 0;
  out.path_upgrades[chosen] = uint8_t((bits >> layout.path_bit) & layout.PathMask());
  out.path_upgrades[1 - chosen] = uint8_t((bits >> kAlternateBit) & layout.PathMask());
  if (HasHeroic(data)) {
    out.heroic = U32(&main[kHeroic]);
    if (extra) out.giants_heroic = U24(&(*extra)[kGiantsHeroic]);
  }
  if ((bits >> kWowPowBit) & 1) out.wow_pows = uint16_t(1 << (ReadFigureVariant(data) >> kYearShift));
  if (rules.hat_and_nickname) {
    out.look.hats[0] = main[kMainHat];
    for (size_t i = 0; extra && i < kExtraHats.size(); ++i) out.look.hats[i + 1] = (*extra)[kExtraHats[i]];
    std::memcpy(out.look.nickname.data(), &main[kNickname], out.look.nickname.size());
  }
  return out;
}

// What the figure with `has` on it holds of `shared`: only its own year's Wow Pow, its own path (`path`) and the upgrades on
// it, and a remake its own upgrades.
SharedProgress OwnPart(const SharedProgress& shared, const FigureData& data, const SharedProgress& has,
                       const SharedProgress& path, bool remake, const SharedRules& rules) {
  SharedProgress own = shared;
  if (remake) {
    own = has;
    own.xp = shared.xp;
    own.gold = shared.gold;
    own.look = shared.look;
    return own;
  }
  own.wow_pows &= uint16_t(1 << (ReadFigureVariant(data) >> kYearShift));
  if (!rules.one_path) {
    own.path = path.path;
    own.path_upgrades = path.path_upgrades;
  }
  return own;
}

// Puts `own` into every whole area of `data` (kOk). False when the crypto provider fails.
bool Write(FigureData& data, const Figure& figure, const SharedProgress& own, const SharedRules& rules) {
  const Layout layout = LayoutOf(ReadFigureId(data));
  const uint32_t adventure = std::min(own.xp, kAdventureXp);
  const uint32_t giants = std::min(own.xp - adventure, kGiantsXp);
  const uint32_t swap_force = own.xp - adventure - giants;
  const size_t chosen = own.path == 2 ? 1 : 0;
  // The bits this may change; a half has a few without a meaning, they stay.
  const uint32_t mask = 3u | layout.CommonMask() | (uint32_t(layout.PathMask()) << layout.path_bit) |
                        (uint32_t(layout.PathMask()) << kAlternateBit) | (1u << kWowPowBit);
  const uint32_t bits = (own.path ? 1u : 0u) | (own.path == 2 ? 2u : 0u) | own.upgrades |
                        (uint32_t(own.path_upgrades[chosen]) << layout.path_bit) |
                        (uint32_t(own.path_upgrades[1 - chosen]) << kAlternateBit) |
                        (own.wow_pows ? 1u << kWowPowBit : 0u);
  const uint16_t mask1 = uint16_t(mask & 0x3FF), bits1 = uint16_t(bits & 0x3FF);
  const uint16_t mask2 = uint16_t(mask >> kWowPowBit), bits2 = uint16_t(bits >> kWowPowBit);

  const bool extra_hat = own.look.hats[1] || own.look.hats[2] || own.look.hats[3];
  const bool make_extra = figure.extra.blank && (giants || swap_force || bits2 || extra_hat || own.giants_heroic);
  for (size_t i = 0; i < 2; ++i) {
    if (!figure.main.whole[i]) continue;
    MainArea area = figure.main.area[i];
    Put16(area.data(), uint16_t(adventure));
    area[0x02] = uint8_t(adventure >> 16);
    Put16(&area[0x03], own.gold);
    Put16(&area[0x10], uint16_t((U16(&area[0x10]) & ~mask1) | bits1));
    if (HasHeroic(data)) Put32(&area[kHeroic], own.heroic);
    if (!figure.extra.blank || make_extra) area[0x16] |= 1;
    if (rules.hat_and_nickname) {
      area[kMainHat] = own.look.hats[0];
      std::memcpy(&area[kNickname], own.look.nickname.data(), own.look.nickname.size());
    }
    Seal(area);
    if (!WriteBlocks<kMainBlocks>(data, kMainStarts[i], area, &figure.main.area[i])) return false;
  }
  for (size_t i = 0; i < 2; ++i) {
    // The first one goes where the games put a first save, into the second area with sequence 1.
    const bool make = make_extra && i == 1;
    if (!figure.extra.whole[i] && !make) continue;
    ExtraArea area = figure.extra.area[i];
    if (make) area[kExtraSequence] = 1;
    Put16(&area[0x03], uint16_t(giants));
    Put16(&area[0x06], uint16_t((U16(&area[0x06]) & ~mask2) | bits2));
    Put32(&area[0x08], swap_force);
    if (HasHeroic(data)) {
      Put16(&area[kGiantsHeroic], uint16_t(own.giants_heroic));
      area[kGiantsHeroic + 2] = uint8_t(own.giants_heroic >> 16);  // the byte behind it is something else
    }
    for (size_t k = 0; rules.hat_and_nickname && k < kExtraHats.size(); ++k) area[kExtraHats[k]] = own.look.hats[k + 1];
    Seal(area);
    if (!WriteBlocks<kExtraBlocks>(data, kExtraStarts[i], area, make ? nullptr : &figure.extra.area[i])) return false;
  }
  return true;
}

// `data` with `own`, or nullopt when that didn't work out. Read back before it counts.
std::optional<FigureData> WithProgress(FigureData data, SharedState state, const SharedProgress& own,
                                       const SharedRules& rules) {
  if (state == SharedState::kNeverPlayed && !CreateFigureSaveArea(data, own.gold, std::min(own.xp, kAdventureXp))) {
    return std::nullopt;
  }
  Figure figure;
  if (ReadFigure(data, figure) != SharedState::kOk || !Write(data, figure, own, rules)) return std::nullopt;
  SharedProgress now;
  if (ReadSharedProgress(data, now, rules) != SharedState::kOk || now != own) return std::nullopt;
  return data;
}

}  // namespace

std::optional<uint16_t> SharedCharacter(uint16_t id, const SharedRules& rules) {
  if (const Remake* remake = RemakeOf(id); remake && rules.remakes_are_versions) id = remake->of;
  // Spyro's Adventure gave its Legendary figures and Dark Spyro ids of their own; they play as the character.
  switch (id) {
    case 28: id = 16; break;
    case 404: id = 4; break;
    case 416: id = 16; break;
    case 419: id = 19; break;
    case 430: id = 30; break;
    default: break;
  }
  // By what the id is, not the variant: chase figures of vehicles and Senseis are in the same category as the Skylanders'.
  bool plays = false;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (sky.id != id) continue;
    for (const std::string_view category : {"Cores", "Giants", "LightCores", "Swappers", "Sidekicks", "Minis",
                                            "Trap Masters", "SuperChargers"}) {
      plays |= sky.category == category;
    }
  }
  return plays ? std::optional<uint16_t>(id) : std::nullopt;
}

bool HasAll(const SharedProgress& p, const SharedProgress& of) {
  return p.xp >= of.xp && (p.upgrades & of.upgrades) == of.upgrades && (p.wow_pows & of.wow_pows) == of.wow_pows &&
         (p.heroic & of.heroic) == of.heroic && (p.giants_heroic & of.giants_heroic) == of.giants_heroic &&
         (p.path_upgrades[0] & of.path_upgrades[0]) == of.path_upgrades[0] &&
         (p.path_upgrades[1] & of.path_upgrades[1]) == of.path_upgrades[1];
}

SharedState ReadSharedProgress(const FigureData& data, SharedProgress& progress, const SharedRules& rules,
                               uint32_t* seconds) {
  Figure figure;
  const SharedState state = ReadFigure(data, figure);
  if (state == SharedState::kOk) {
    progress = ProgressOf(data, figure, rules);
    if (seconds) *seconds = PlaySeconds(figure);
  }
  return state;
}

std::optional<SharedProgress> MergeSharedProgress(std::span<SharedMember> members,
                                                  const std::optional<SharedProgress>& group,
                                                  std::optional<size_t> played, const SharedRules& rules) {
  std::optional<uint16_t> character;
  std::vector<SharedProgress> has(members.size());
  std::vector<uint32_t> seconds(members.size());
  bool any = group.has_value();
  for (size_t i = 0; i < members.size(); ++i) {
    SharedMember& m = members[i];
    m.changed = false;
    Figure figure;
    m.state = ReadFigure(m.data, figure);
    if (m.state == SharedState::kOk) {
      has[i] = ProgressOf(m.data, figure, rules);
      seconds[i] = PlaySeconds(figure);
    }
    if (m.state == SharedState::kCryptoFailed) return std::nullopt;
    if (m.state == SharedState::kNotShared) continue;
    const auto own = SharedCharacter(ReadFigureId(m.data), rules);
    if (!character) character = own;
    if (own != character) m.state = SharedState::kNotShared;
    any |= m.state == SharedState::kOk;
  }
  if (!any || !character) return std::nullopt;

  SharedProgress shared = group.value_or(SharedProgress{});
  if (!rules.one_path) {
    shared.path = 0;
    shared.path_upgrades = {};
  }
  int64_t gold = shared.gold;
  uint32_t most_gold = std::max<uint32_t>(kMaxFigureGold, shared.gold);  // an edited figure may hold more
  // A path changed since the last merge goes before the one they had, the figure just played before the others.
  std::optional<size_t> changed_path, first_path, changed_look, first_look;
  const auto level_only = [&](size_t i) { return rules.remakes_are_versions && RemakeOf(ReadFigureId(members[i].data)); };
  const auto better = [&](size_t i, const std::optional<size_t>& than) {
    return !than || i == played || (than != played && has[i].xp > has[*than].xp);
  };
  for (size_t i = 0; i < members.size(); ++i) {
    const SharedMember& m = members[i];
    if (m.state != SharedState::kOk) continue;
    const SharedProgress& p = has[i];
    const bool known = group && m.seen;
    if (known && p.xp < m.seen->xp) continue;  // reset or an older file: gives nothing
    if (known && p.xp == m.seen->xp && seconds[i] < m.seen_seconds && HasAll(*m.seen, p) &&
        (p.gold < m.seen->gold || !HasAll(p, *m.seen))) {
      continue;
    }
    shared.xp = std::max(shared.xp, p.xp);
    most_gold = std::max<uint32_t>(most_gold, p.gold);
    if (known) gold += int64_t(p.gold) - m.seen->gold;
    if (rules.hat_and_nickname) {
      std::optional<size_t>& pick = known && p.look != m.seen->look ? changed_look : first_look;
      if (better(i, pick)) pick = i;
    }
    if (level_only(i)) continue;
    shared.upgrades |= p.upgrades;
    shared.wow_pows |= p.wow_pows;
    shared.heroic |= p.heroic;
    shared.giants_heroic |= p.giants_heroic;
    if (!rules.one_path) continue;
    for (size_t k = 0; k < 2; ++k) shared.path_upgrades[k] |= p.path_upgrades[k];
    if (p.path) {
      std::optional<size_t>& pick = known && p.path != m.seen->path ? changed_path : first_path;
      if (better(i, pick)) pick = i;
    }
  }
  gold = std::clamp<int64_t>(gold, 0, most_gold);
  // Figures new to it come after the sums: the higher amount, as at the first merge.
  for (size_t i = 0; i < members.size(); ++i) {
    if (members[i].state == SharedState::kOk && !(group && members[i].seen)) gold = std::max<int64_t>(gold, has[i].gold);
  }
  shared.gold = uint16_t(gold);
  if (changed_path) {
    shared.path = has[*changed_path].path;
  } else if (!shared.path && first_path) {
    shared.path = has[*first_path].path;
  }
  if (changed_look) {
    shared.look = has[*changed_look].look;
  } else if (shared.look == SharedLook{} && first_look) {
    shared.look = has[*first_look].look;
  }

  // Each figure's own path. No game takes one away but by a reset, and then the figure gets it back; one started over has none.
  std::vector<SharedProgress> path = has;
  for (size_t i = 0; i < members.size() && !rules.one_path; ++i) {
    const std::optional<SharedProgress>& seen = members[i].seen;
    if (!seen || members[i].state != SharedState::kOk) continue;
    if (seen->xp == kGivesNothing) {
      if (shared.xp < has[i].xp) path[i] = SharedProgress{};
      continue;
    }
    if (!path[i].path) path[i].path = seen->path;
    for (size_t k = 0; k < 2; ++k) path[i].path_upgrades[k] |= seen->path_upgrades[k];
  }

  // Everything is made before anything is handed back, so a failure leaves all of them as they were.
  std::vector<std::optional<FigureData>> made(members.size());
  for (size_t i = 0; i < members.size(); ++i) {
    const SharedMember& m = members[i];
    if (m.on_portal || (m.state != SharedState::kOk && m.state != SharedState::kNeverPlayed)) continue;
    const SharedProgress own = OwnPart(shared, m.data, has[i], path[i], level_only(i), rules);
    if (own == has[i]) continue;  // a figure never played has nothing, as has[i] says
    made[i] = WithProgress(m.data, m.state, own, rules);
    if (!made[i]) return std::nullopt;
  }
  for (size_t i = 0; i < members.size(); ++i) {
    SharedMember& m = members[i];
    if (made[i]) {
      m.data = *made[i];
      m.changed = true;
      m.state = SharedState::kOk;
      m.seen = OwnPart(shared, m.data, has[i], path[i], level_only(i), rules);
      m.seen_seconds = seconds[i];
    } else if (m.state == SharedState::kOk && !(m.on_portal && m.seen && m.seen->xp == kGivesNothing)) {
      m.seen = has[i];
      if (!rules.one_path) {  // one on a portal that was reset gets its path back when it is off
        m.seen->path = path[i].path;
        m.seen->path_upgrades = path[i].path_upgrades;
      }
      m.seen_seconds = seconds[i];
    }
  }
  return shared;
}

}  // namespace skylanders::portal
