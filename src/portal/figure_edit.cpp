#include "portal/figure_edit.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string_view>

#include "portal/figure_catalog.h"
#include "portal/figure_crypto.h"
#include "portal/figure_file.h"
#include "portal/figure_stats.h"
#include "portal/save_area.h"

namespace skylanders::portal {

namespace {

// An area is its data blocks one after the other here, the sector trailers left out (figure_stats.cpp counts them):
//   main (blocks 8 or 36 on, 7 data blocks): +0x00 u24 XP, Spyro's Adventure's part; +0x03 u16 gold; +0x09 the area's number;
//     three checksums, +0x0A over blocks 4-6 and 0xE0 zeros, +0x0C over blocks 1-3, +0x0E over the header with 05 00 in its
//     place; +0x10 upgrade bits 0-9, more in the bits above; +0x14 u16 hat; +0x16 bit 0: the extra area's XP counts;
//     +0x20 nickname, 16 times UTF-16; +0x46 u32 Heroic Challenges done (Spyro's Adventure loads them at 8275A8C8 and saves
//     them at 8275AC68; the end of a challenge sets its bit, 8276D5A0)
//   extra (blocks 17 or 45 on, 4 data blocks): +0x00 its checksum, over all four with 06 01 in its place; +0x02 its number;
//     +0x03 u16 XP, Giants' part; +0x05 u8 hat; +0x06 upgrade bits 10-13 in its bits 0-3, more above; +0x08 u32 XP, Swap
//     Force's part; +0x0C and +0x0E u8 hats; +0x14 three bytes, Giants' own Heroic Challenges (Swap Force 82A8AA70)
constexpr size_t kMainBlocks = 7, kExtraBlocks = 4;
constexpr std::array<uint8_t, 2> kMainStarts = {8, 36}, kExtraStarts = {17, 45};
constexpr size_t kMainNumber = 0x09, kExtraNumber = 0x02;

// What each part of the XP holds (82D65438). A part is full before the next one gets any.
constexpr uint32_t kFirstXp = 33000, kSecondXp = 63500;

constexpr size_t kHeroic = 0x46, kGiantsHeroic = 0x14;
constexpr int kFirstUpgradeBit = 2, kWowPowBit = 10, kOtherPathBit = 11;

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
struct Area {
  static constexpr size_t kBlocks = Blocks;
  std::array<uint8_t, Blocks * kBlockSize> bytes{};
  bool operator==(const Area&) const = default;
};
using MainArea = Area<kMainBlocks>;
using ExtraArea = Area<kExtraBlocks>;

template <size_t Blocks>
constexpr std::array<uint8_t, Blocks> DataBlocks(uint8_t start) {
  std::array<uint8_t, Blocks> out{};
  size_t n = 0;
  for (uint8_t b = start; n < Blocks; ++b) {
    if (b % 4 != 3) out[n++] = b;
  }
  return out;
}

// The checksums, made new; the header's last, as it covers the other two.
void Seal(MainArea& area) {
  uint8_t* p = area.bytes.data();
  std::array<uint8_t, 0x110> tail{};
  std::memcpy(tail.data(), p + 4 * kBlockSize, 3 * kBlockSize);
  Put16(p + 0x0A, FigureCrc16(tail.data(), tail.size()));
  Put16(p + 0x0C, FigureCrc16(p + kBlockSize, 3 * kBlockSize));
  Put16(p + 0x0E, 0x0005);
  Put16(p + 0x0E, FigureCrc16(p, kBlockSize));
}
void Seal(ExtraArea& area) {
  Put16(area.bytes.data(), 0x0106);
  Put16(area.bytes.data(), FigureCrc16(area.bytes.data(), area.bytes.size()));
}

template <typename AnyArea>
bool Whole(const AnyArea& area) {
  AnyArea sealed = area;
  Seal(sealed);
  return sealed == area;
}

// Two save areas of one kind, as they are on the figure.
template <typename AnyArea>
struct Pair {
  std::array<AnyArea, 2> area{};
  std::array<bool, 2> whole{};
  bool blank = true;  // neither was ever written
  int newest = -1;    // of the whole ones

  const AnyArea* Now() const { return newest < 0 ? nullptr : &area[size_t(newest)]; }
};

template <typename AnyArea>
bool ReadPair(const FigureData& data, const std::array<uint8_t, 2>& starts, size_t number, Pair<AnyArea>& pair) {
  for (size_t i = 0; i < 2; ++i) {
    const auto blocks = DataBlocks<AnyArea::kBlocks>(starts[i]);
    const bool blank = std::all_of(blocks.begin(), blocks.end(), [&](uint8_t b) {
      const uint8_t* p = data.data() + size_t(b) * kBlockSize;
      return std::all_of(p, p + kBlockSize, [](uint8_t v) { return v == 0; });
    });
    if (blank) continue;
    pair.blank = false;
    for (size_t k = 0; k < blocks.size(); ++k) {
      const auto plain = DecryptFigureBlock(data, blocks[k]);
      if (!plain) return false;
      std::memcpy(pair.area[i].bytes.data() + k * kBlockSize, plain->data(), kBlockSize);
    }
    pair.whole[i] = Whole(pair.area[i]);
  }
  if (pair.whole[0] && pair.whole[1]) {
    pair.newest = uint8_t(pair.area[0].bytes[number] + 1) == pair.area[1].bytes[number] ? 1 : 0;
  } else if (pair.whole[0] || pair.whole[1]) {
    pair.newest = pair.whole[0] ? 0 : 1;
  }
  return true;
}

// `area` as the pair's next save: over the older one with the next number, a first one into the second place with number 1,
// as the games do.
template <typename AnyArea>
bool WriteNext(FigureData& data, const std::array<uint8_t, 2>& starts, size_t number, const Pair<AnyArea>& pair, AnyArea area) {
  const size_t to = pair.newest < 0 ? 1 : size_t(1 - pair.newest);
  area.bytes[number] = pair.newest < 0 ? 1 : uint8_t(pair.Now()->bytes[number] + 1);
  Seal(area);
  const auto blocks = DataBlocks<AnyArea::kBlocks>(starts[to]);
  // The first block holds the number and the checksum: last, so an area half written doesn't count.
  for (size_t k = blocks.size(); k-- > 0;) {
    FigureBlock plain{};
    std::memcpy(plain.data(), area.bytes.data() + k * kBlockSize, kBlockSize);
    const auto encrypted = EncryptFigureBlock(data, blocks[k], plain);
    if (!encrypted) return false;
    std::memcpy(data.data() + size_t(blocks[k]) * kBlockSize, encrypted->data(), kBlockSize);
  }
  return true;
}

struct Figure {
  Pair<MainArea> main;
  Pair<ExtraArea> extra;
};

EditRefusal KindRefusal(const FigureData& data) {
  const uint16_t id = ReadFigureId(data);
  // 600 to 699 are Imaginators' own toys, also the numbers the catalog doesn't have (save_area.cpp WholeRest).
  if ((id >= 600 && id <= 699) || IsSigned(data)) return EditRefusal::kImaginators;
  bool known = false, skylander = false, vehicle = false, imaginators = false;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (sky.id != id) continue;
    known = true;
    const auto is = [&](std::initializer_list<std::string_view> categories) {
      return std::find(categories.begin(), categories.end(), sky.category) != categories.end();
    };
    skylander |= is({"Cores", "Giants", "LightCores", "Swappers", "Sidekicks", "Minis", "Trap Masters", "SuperChargers"});
    vehicle |= is({"Vehicles", "Vehicle Variants"});
    imaginators |= is({"Senseis", "Sensei Variants", "Villain Senseis", "Villain Variants", "Creation Crystals"});
  }
  if (imaginators) return EditRefusal::kImaginators;
  if (vehicle) return EditRefusal::kVehicle;
  if (skylander) return EditRefusal::kNone;
  // Spyro's Adventure's toys with a number of their own that play as a Skylander: Dark Spyro and the Legendary ones.
  if (id == 28 || id == 404 || id == 416 || id == 419 || id == 430) return EditRefusal::kNone;
  return known ? EditRefusal::kNotSkylander : EditRefusal::kUnknown;
}

EditRefusal Read(const FigureData& data, Figure& figure) {
  if (const EditRefusal kind = KindRefusal(data); kind != EditRefusal::kNone) return kind;
  if (!HeaderIsRight(data)) return EditRefusal::kDamaged;
  if (!ReadPair(data, kMainStarts, kMainNumber, figure.main) || !ReadPair(data, kExtraStarts, kExtraNumber, figure.extra)) {
    return EditRefusal::kCryptoFailed;
  }
  if ((!figure.main.blank && figure.main.newest < 0) || (!figure.extra.blank && figure.extra.newest < 0)) return EditRefusal::kDamaged;
  return EditRefusal::kNone;
}

uint8_t FirstOnes(int n) { return uint8_t((1u << n) - 1); }

std::string NicknameOf(const MainArea& main) {
  std::string out;
  for (size_t i = 0; i < 16; ++i) {
    const uint16_t c = U16(&main.bytes[0x20 + 2 * i]);
    if (c == 0) break;
    if (c < 0x80) {
      out.push_back(char(c));
    } else if (c < 0x800) {
      out.push_back(char(0xC0 | (c >> 6)));
      out.push_back(char(0x80 | (c & 0x3F)));
    } else {
      out.push_back(char(0xE0 | (c >> 12)));
      out.push_back(char(0x80 | ((c >> 6) & 0x3F)));
      out.push_back(char(0x80 | (c & 0x3F)));
    }
  }
  return out;
}

// UTF-8 to UTF-16 units; nullopt for bytes that aren't well-formed, a character that needs two units, or a control character.
std::optional<std::u16string> Units(const std::string& text) {
  std::u16string out;
  for (size_t i = 0; i < text.size();) {
    const uint8_t c = uint8_t(text[i]);
    const size_t length = c < 0x80 ? 1 : c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : 0;
    if (!length || i + length > text.size()) return std::nullopt;
    uint32_t v = length == 1 ? c : length == 2 ? c & 0x1F : c & 0x0F;
    for (size_t k = 1; k < length; ++k) {
      if ((uint8_t(text[i + k]) & 0xC0) != 0x80) return std::nullopt;
      v = (v << 6) | (uint8_t(text[i + k]) & 0x3F);
    }
    if (length == 3 && (v < 0x800 || (v >= 0xD800 && v < 0xE000))) return std::nullopt;
    if (v < 0x20 || (v >= 0x7F && v < 0xA0)) return std::nullopt;
    out.push_back(char16_t(v));
    i += length;
  }
  return out;
}

FigureEdit EditOf(const Figure& figure, const UpgradeLayout& layout) {
  FigureEdit edit;
  const MainArea* main = figure.main.Now();
  if (!main) return edit;
  const uint8_t* m = main->bytes.data();
  const uint8_t* e = figure.extra.Now() ? figure.extra.Now()->bytes.data() : nullptr;
  edit.xp = uint32_t(U16(m)) | (uint32_t(m[0x02]) << 16);
  if (e && (m[0x16] & 1)) edit.xp += U16(e + 0x03) + U32(e + 0x08);
  edit.gold = U16(m + 0x03);
  const uint32_t bits = (U16(m + 0x10) & 0x3FFu) | (e ? uint32_t(U16(e + 0x06) & 0xF) << kWowPowBit : 0u);
  const int path_bit = kFirstUpgradeBit + layout.basic;
  edit.path = (bits & 1) ? ((bits & 2) ? 2 : 1) : 0;
  edit.basic = uint8_t((bits >> kFirstUpgradeBit) & FirstOnes(layout.basic));
  // None chosen: the bits are the first one's then.
  const size_t chosen = edit.path == 2 ? 1 : 0;
  edit.path_upgrades[chosen] = uint8_t((bits >> path_bit) & FirstOnes(layout.path));
  edit.path_upgrades[1 - chosen] = uint8_t((bits >> kOtherPathBit) & FirstOnes(layout.path));
  edit.soul_gem = (bits >> (path_bit + layout.path)) & 1;
  edit.wow_pow = !layout.half && ((bits >> kWowPowBit) & 1);
  // The order the game takes them in (82D64F1C on): the newest place that is set.
  edit.hat = e && e[0x0E] ? uint16_t(e[0x0E] + 256) : e && e[0x0C] ? e[0x0C] : e && e[0x05] ? e[0x05] : U16(m + 0x14);
  edit.nickname = NicknameOf(*main);
  edit.heroic = U32(m + kHeroic);
  if (e) edit.giants_heroic = uint32_t(U16(e + kGiantsHeroic)) | (uint32_t(e[kGiantsHeroic + 2]) << 16);
  return edit;
}

// The upgrades whose needs aren't met, a bit for each; none in a state the editor's own steps lead to.
uint32_t WithoutNeeds(const FigureEdit& edit, const UpgradeLayout& layout) {
  const bool all_basic = edit.basic == FirstOnes(layout.basic);
  uint32_t out = 0;
  int at = 0;
  const auto row = [&](uint8_t bits, int most, bool open) {
    for (int n = 0; n < 8; ++n, ++at) {
      const bool on = (bits >> n) & 1;
      if (on && (n >= most || !open || (n > 0 && !((bits >> (n - 1)) & 1)))) out |= 1u << at;
    }
  };
  row(edit.basic, layout.basic, true);
  row(edit.path_upgrades[0], layout.path, edit.path != 0);
  row(edit.path_upgrades[1], layout.path, edit.path != 0);
  if (edit.path && !all_basic) out |= 1u << 24;
  if (edit.soul_gem && !all_basic) out |= 1u << 25;
  if (edit.wow_pow && (layout.half || !edit.soul_gem)) out |= 1u << 26;
  return out;
}

bool SameUpgrades(const FigureEdit& a, const FigureEdit& b) {
  return a.path == b.path && a.basic == b.basic && a.path_upgrades == b.path_upgrades && a.soul_gem == b.soul_gem && a.wow_pow == b.wow_pow;
}

bool InRules(const FigureEdit& now, const FigureEdit& edit, const UpgradeLayout& layout, uint16_t id) {
  if (edit.heroic != now.heroic && (!HasHeroicChallenges(id) || (edit.heroic && edit.heroic != kAllHeroicChallenges))) return false;
  if (edit.giants_heroic != now.giants_heroic &&
      (!HasHeroicChallenges(id) || (edit.giants_heroic && edit.giants_heroic != kAllGiantsHeroicChallenges))) {
    return false;
  }
  if (edit.xp != now.xp && edit.xp > LevelStartXp(kMaxEditLevel)) return false;
  if (edit.gold != now.gold && edit.gold > kMaxFigureGold) return false;
  if (edit.hat != now.hat && (layout.half || (edit.hat && !HatExists(edit.hat)))) return false;
  if (edit.nickname != now.nickname && (layout.half || !NicknameFits(edit.nickname))) return false;
  // What the figure had without its needs may stay (a Soul Gem bought first), nothing new may.
  return edit.path <= 2 && (WithoutNeeds(edit, layout) & ~WithoutNeeds(now, layout)) == 0;
}

}  // namespace

EditRefusal WhyNotEditable(const FigureData& data) {
  Figure figure;
  return Read(data, figure);
}

UpgradeLayout UpgradeLayoutOf(uint16_t id) {
  const bool half = (id >= 1000 && id <= 1015) || (id >= 2000 && id <= 2015);
  return half ? UpgradeLayout{3, 2, true} : UpgradeLayout{};
}

std::optional<FigureEdit> ReadFigureEdit(const FigureData& data) {
  Figure figure;
  if (Read(data, figure) != EditRefusal::kNone) return std::nullopt;
  return EditOf(figure, UpgradeLayoutOf(ReadFigureId(data)));
}

int LevelOf(const FigureEdit& edit) { return LevelOfXp(edit.xp); }

void SetLevel(FigureEdit& edit, int level) {
  level = std::clamp(level, 1, kMaxEditLevel);
  if (level != LevelOf(edit)) edit.xp = LevelStartXp(level);
}

bool HasUpgrade(const FigureEdit& edit, UpgradeRow row, int n) {
  switch (row) {
    case UpgradeRow::kBasic: return (edit.basic >> n) & 1;
    case UpgradeRow::kPath1: return (edit.path_upgrades[0] >> n) & 1;
    case UpgradeRow::kPath2: return (edit.path_upgrades[1] >> n) & 1;
    case UpgradeRow::kSoulGem: return edit.soul_gem;
    case UpgradeRow::kWowPow: return edit.wow_pow;
  }
  return false;
}

void SetPath(FigureEdit& edit, const UpgradeLayout& layout, int path) {
  if (path == 0) {
    edit.path = 0;
    edit.path_upgrades = {};
    return;
  }
  edit.path = path == 2 ? 2 : 1;
  edit.basic = FirstOnes(layout.basic);
}

void SetUpgrade(FigureEdit& edit, const UpgradeLayout& layout, UpgradeRow row, int n, bool on) {
  const uint8_t all_basic = FirstOnes(layout.basic);
  switch (row) {
    case UpgradeRow::kBasic:
      if (n < 0 || n >= layout.basic) return;
      if (on) {
        edit.basic |= FirstOnes(n + 1);
      } else {
        edit.basic &= FirstOnes(n);
        SetPath(edit, layout, 0);
        edit.soul_gem = edit.wow_pow = false;
      }
      return;
    case UpgradeRow::kPath1:
    case UpgradeRow::kPath2: {
      if (n < 0 || n >= layout.path) return;
      const int path = row == UpgradeRow::kPath1 ? 1 : 2;
      uint8_t& bought = edit.path_upgrades[size_t(path - 1)];
      if (on) {
        SetPath(edit, layout, path);
        bought |= FirstOnes(n + 1);
      } else {
        bought &= FirstOnes(n);
      }
      return;
    }
    case UpgradeRow::kSoulGem:
      edit.soul_gem = on;
      if (on) edit.basic = all_basic;
      if (!on) edit.wow_pow = false;
      return;
    case UpgradeRow::kWowPow:
      if (layout.half) return;
      edit.wow_pow = on;
      if (on) {
        edit.soul_gem = true;
        edit.basic = all_basic;
      }
      return;
  }
}

// The numbers with a name in the hat lists of the six games together (read from the discs, 2026-12-25).
bool HatExists(uint16_t hat) {
  constexpr uint16_t kNone[] = {47, 54, 60, 63, 69, 71, 76, 231, 254, 255, 256, 257, 258, 259};
  return hat >= 1 && hat <= 280 && std::find(std::begin(kNone), std::end(kNone), hat) == std::end(kNone);
}

bool HasHeroicChallenges(uint16_t id) {
  if (id >= 100 && id <= 115) return true;  // Giants' new Skylanders and its giants
  return std::any_of(AllSkylanders().begin(), AllSkylanders().end(), [&](const SkylanderInfo& sky) {
    return sky.id == id && sky.game == "Spyro's Adventure" && sky.category != "Items";
  });
}

bool NicknameFits(const std::string& nickname) {
  const auto units = Units(nickname);
  return units && units->size() <= size_t(kMaxNickname);
}

std::optional<FigureData> WriteFigureEdit(const FigureData& data, const FigureEdit& edit) {
  Figure figure;
  if (Read(data, figure) != EditRefusal::kNone) return std::nullopt;
  const UpgradeLayout layout = UpgradeLayoutOf(ReadFigureId(data));
  const FigureEdit now = EditOf(figure, layout);
  if (edit == now) return data;
  if (!InRules(now, edit, layout, ReadFigureId(data))) return std::nullopt;

  MainArea main = figure.main.Now() ? *figure.main.Now() : MainArea{};
  ExtraArea extra = figure.extra.Now() ? *figure.extra.Now() : ExtraArea{};
  uint8_t* m = main.bytes.data();
  uint8_t* e = extra.bytes.data();
  Put16(m + 0x03, edit.gold);
  Put32(m + kHeroic, edit.heroic);
  Put16(e + kGiantsHeroic, uint16_t(edit.giants_heroic));
  e[kGiantsHeroic + 2] = uint8_t(edit.giants_heroic >> 16);  // the byte behind it is something else
  const auto put_xp = [&] {
    const uint32_t first = std::min(edit.xp, kFirstXp), second = std::min(edit.xp - first, kSecondXp);
    Put16(m, uint16_t(first));
    m[0x02] = uint8_t(first >> 16);
    Put16(e + 0x03, uint16_t(second));
    Put32(e + 0x08, edit.xp - first - second);
  };
  if (edit.xp != now.xp) put_xp();
  if (!SameUpgrades(edit, now)) {
    const int path_bit = kFirstUpgradeBit + layout.basic;
    const size_t chosen = edit.path == 2 ? 1 : 0;
    // Only the bits with a meaning here; a half has some without one, they stay.
    uint32_t mask = 3u | uint32_t(FirstOnes(layout.basic)) << kFirstUpgradeBit | uint32_t(FirstOnes(layout.path)) << path_bit |
                    1u << (path_bit + layout.path) | uint32_t(FirstOnes(layout.path)) << kOtherPathBit;
    if (!layout.half) mask |= 1u << kWowPowBit;
    const uint32_t bits = (edit.path ? 1u : 0u) | (edit.path == 2 ? 2u : 0u) | uint32_t(edit.basic) << kFirstUpgradeBit |
                          uint32_t(edit.path_upgrades[chosen]) << path_bit | (edit.soul_gem ? 1u << (path_bit + layout.path) : 0u) |
                          (edit.wow_pow ? 1u << kWowPowBit : 0u) | uint32_t(edit.path_upgrades[1 - chosen]) << kOtherPathBit;
    Put16(m + 0x10, uint16_t((U16(m + 0x10) & ~(mask & 0x3FF)) | (bits & 0x3FF)));
    Put16(e + 0x06, uint16_t((U16(e + 0x06) & ~(mask >> kWowPowBit)) | (bits >> kWowPowBit)));
  }
  if (edit.hat != now.hat) {
    // As the game saves it (82D65A24 on): all four places cleared, then one by the number.
    Put16(m + 0x14, 0);
    e[0x05] = e[0x0C] = e[0x0E] = 0;
    if (edit.hat < 46) {
      m[0x14] = uint8_t(edit.hat);
    } else if (edit.hat < 97) {
      e[0x05] = uint8_t(edit.hat);
    } else if (edit.hat < 260) {
      e[0x0C] = uint8_t(edit.hat);
    } else {
      e[0x0E] = uint8_t(edit.hat - 256);
    }
  }
  if (edit.nickname != now.nickname) {
    const auto units = Units(edit.nickname);
    std::fill_n(m + 0x20, 0x20, uint8_t(0));
    for (size_t i = 0; i < units->size(); ++i) Put16(m + 0x20 + 2 * i, uint16_t((*units)[i]));
  }

  // The extra area only when something in it is other than before: a figure that was only in Spyro's Adventure stays one.
  FigureData out = data;
  const ExtraArea extra_was = figure.extra.Now() ? *figure.extra.Now() : ExtraArea{};
  // From now on the extra area's XP counts; what lay there without counting doesn't come back by that.
  if (!(m[0x16] & 1) && (extra != extra_was || edit.xp > kFirstXp)) {
    put_xp();
    m[0x16] |= 1;
  }
  const bool extra_changes = extra != extra_was;
  if (extra_changes) {
    if (!WriteNext(out, kExtraStarts, kExtraNumber, figure.extra, extra)) return std::nullopt;
  }
  if (figure.main.newest < 0 || main != *figure.main.Now()) {
    if (!WriteNext(out, kMainStarts, kMainNumber, figure.main, main)) return std::nullopt;
  }
  const auto check = ReadFigureEdit(out);
  if (!check || *check != edit) return std::nullopt;
  return out;
}

}  // namespace skylanders::portal
