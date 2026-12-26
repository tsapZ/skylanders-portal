#include "portal/save_stars.h"

#include <string_view>

#include "portal/save_medals.h"
#include "portal/vv_save.h"

namespace skylanders::portal {

namespace {

constexpr uint32_t kThree = 7;

// What a level of Spyro's Adventure asks for (the numbers of the chapter list, 2026-12-23). Every level has three chests, one legendary
// treasure and one story scroll.
struct SpyroGoals {
  std::string_view level;
  uint32_t seconds, enemies, areas, gems, hats;
};
constexpr SpyroGoals kSpyroGoals[] = {
    {"Level_000", 353, 43, 4, 2, 1},   {"Level_001", 359, 70, 8, 1, 2},   {"Level_002", 411, 148, 5, 2, 2},
    {"Level_003", 731, 57, 7, 1, 2},  // asks for 59 enemies, has 57
    {"Level_006", 545, 45, 5, 1, 1},   {"Level_008", 1054, 61, 6, 1, 2},  {"Level_009", 533, 39, 7, 1, 2},
    {"Level_010", 531, 41, 7, 1, 1},   {"Level_014", 307, 25, 7, 2, 1},   {"Level_017", 465, 43, 4, 1, 1},
    {"Level_018", 490, 25, 5, 1, 2},   {"Level_019", 459, 72, 7, 2, 1},   {"Level_021", 230, 20, 5, 1, 2},
    {"Level_023", 308, 160, 5, 1, 1},  {"Level_024", 425, 33, 5, 1, 1},   {"Level_025", 608, 73, 5, 1, 1},
    {"Level_026", 322, 50, 6, 1, 2},   {"Level_027", 228, 21, 9, 1, 3},   {"Level_032", 723, 40, 7, 1, 1},
    {"Level_034", 265, 26, 6, 2, 1},   {"Level_036", 1037, 70, 7, 1, 2},  {"Level_037", 363, 70, 11, 2, 2},
    {"Level_038", 354, 49, 5, 1, 1},
    {"Level_039", 403, 77, 5, 1, 1},  // asks for 78 enemies, has 77
    {"Level_040", 396, 71, 6, 1, 2},
    {"Level_046", 1016, 105, 6, 1, 2},  // asks for 8 areas, has 6
};

// The CRC-32 of the items' names in a level's group.
constexpr uint32_t kTasks[] = {0xF340A29D, 0x6A49F327, 0x1D4EC3B1};  // levelcleared01 to 03, one is enough
constexpr uint32_t kBestTime = 0xCEB5FE6F, kEnemies = 0xBBBFD050, kAreas = 0x27302CB8, kNoLifeLost = 0x53AB42F3;
constexpr uint32_t kChests = 0x7300D284, kTreasure = 0x1E9C73DC, kHats = 0x920BAC49, kScroll = 0x4F0085B2;

// Giants and Trap Team: an array of big-endian 32-bit words, bit i of the save is bit i % 32 of word i / 32.
bool Bit(std::span<const uint8_t> slot, size_t bit) {
  const size_t byte = 4 * (bit >> 5) + (3 - ((bit & 31) >> 3));
  return byte < slot.size() && (slot[byte] >> (bit & 7) & 1) != 0;
}

constexpr size_t kGiantsSize = 716, kGiantsFlags = 3273, kGiantsFlagsEach = 12;
// In the order of the game's "adventure data" (the names as the level files have them); the adventure packs stand behind them.
constexpr std::string_view kGiantsLevels[] = {
    "Level_213_Tutotial",   "Level_214_Tutotial_2",      "Level_201",             "Level_205_PirateCards",
    "Level_208_Ice",        "Level_209_GiantRobot",      "Level_210_TheVillage",  "Level_206",
    "Level_215_Enter_Arkus", "Level_212_Defend_the_Ship", "Level_203_The_Machine", "Level_200",
    "Level_204_Choices",    "Level_202_ArkeyanCopter",   "Level_207_Arkus_Adventure", "Level_211_Final_Level",
};

constexpr size_t kTrapTeamSize = 1004, kTrapTeamStars = 4363, kTrapTeamStarsEach = 4;
constexpr std::string_view kTrapTeamLevels[] = {
    "Level_313_Tutorial",       "Level_314_Tutorial_2",        "Level_316_PirateFortress", "Level_300_BirdCage",
    "Level_306_Copter",         "Level_304_Water_Wave",        "Level_311_Arkeyan_Mechanism", "Level_310_DreamLand",
    "Level_318_DOTAFortress",   "Level_309_Sewers",            "Level_305_WilikinFactory", "Level_307_clockworks",
    "Level_326_SciFi",          "Level_303_DOTA",              "Level_312_Starlands",      "Level_302_Chompywurm",
    "Level_319_Pyramid",        "Level_301_The_Machine",
};

}  // namespace

std::vector<run::LevelStars> SpyroStars(std::span<const uint8_t> slot) {
  std::vector<run::LevelStars> out;
  for (const SpyroGoals& goal : kSpyroGoals) {
    const uint32_t group = NameCrc32(goal.level);
    const auto item = [&](uint32_t key) { return GroupItem(slot, group, key); };
    uint32_t stars = 0;
    for (const uint32_t task : kTasks) stars |= item(task) != 0 ? 1 : 0;
    const uint32_t seconds = item(kBestTime);  // 0: never finished
    if (seconds != 0 && seconds <= goal.seconds && item(kEnemies) >= goal.enemies && item(kAreas) >= goal.areas && item(kNoLifeLost) != 0) {
      stars |= 2;
    }
    if (item(kChests) >= 3 && item(kTreasure) >= 1 && item(kSsaSoulGemItem) >= goal.gems && item(kHats) >= goal.hats && item(kScroll) >= 1) {
      stars |= 4;
    }
    if (stars) out.push_back({std::string(goal.level), stars, kThree});
  }
  return out;
}

std::vector<run::LevelStars> GiantsStars(std::span<const uint8_t> slot) {
  std::vector<run::LevelStars> out;
  if (slot.size() != kGiantsSize) return out;
  for (size_t i = 0; i < std::size(kGiantsLevels); ++i) {
    const auto flag = [&](size_t n) { return Bit(slot, kGiantsFlags + i * kGiantsFlagsEach + n); };
    // 0 finished; 6 to 9 areas, time, no life lost, enemies; 10 everything collected.
    const uint32_t stars = (flag(0) ? 1 : 0) | (flag(6) && flag(7) && flag(8) && flag(9) ? 2 : 0) | (flag(10) ? 4 : 0);
    if (stars) out.push_back({std::string(kGiantsLevels[i]), stars, kThree});
  }
  return out;
}

std::vector<run::LevelStars> TrapTeamStars(std::span<const uint8_t> slot) {
  std::vector<run::LevelStars> out;
  if (slot.size() != kTrapTeamSize) return out;
  for (size_t i = 0; i < std::size(kTrapTeamLevels); ++i) {
    uint32_t stars = 0;
    for (size_t n = 0; n < 3; ++n) stars |= Bit(slot, kTrapTeamStars + i * kTrapTeamStarsEach + n) ? 1u << n : 0;
    if (stars) out.push_back({std::string(kTrapTeamLevels[i]), stars, kThree});
  }
  return out;
}

std::vector<run::LevelStars> ZoneStars(std::span<const uint8_t> slot, size_t field) {
  std::vector<run::LevelStars> out;
  for (const VvZone& zone : ReadVvZones(slot)) {
    if (field >= zone.fields.size()) continue;
    const std::string name = zone.path.substr(zone.path.rfind('/') + 1);  // the whole path when it has no '/'
    // SuperChargers' three side quests have one star each.
    const uint32_t all = name.starts_with("quest") ? 1 : kThree;
    // -1 or a big number: not a mask.
    const uint32_t stars = zone.fields[field] <= kThree ? zone.fields[field] & all : 0;
    if (stars) out.push_back({name, stars, all});
  }
  return out;
}

}  // namespace skylanders::portal
