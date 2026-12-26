// save_stars: the stars of a level out of a slot save (Spyro's Adventure, Giants, Trap Team; the three later games' masks are in
// vv_save_test). The saves are built here from the layout in save_stars.h (no game file).
// With arguments it reads real ones, for a look by hand: save_stars_test spyro|giants|trapteam|swapforce|later <slot file>...

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "portal/save_medals.h"
#include "portal/save_stars.h"
#include "test_util.h"

using skylanders::portal::GiantsStars;
using skylanders::portal::NameCrc32;
using skylanders::portal::SpyroStars;
using skylanders::portal::TrapTeamStars;
using skylanders::portal::ZoneStars;
using skylanders::portal::run::LevelStars;

namespace {

void Put(std::vector<uint8_t>& d, uint32_t v, int bytes) {
  for (int s = 8 * (bytes - 1); s >= 0; s -= 8) d.push_back(uint8_t(v >> s));
}

using Items = std::vector<std::pair<uint32_t, uint32_t>>;

void Group(std::vector<uint8_t>& d, std::string_view level, const Items& items) {
  Put(d, NameCrc32(level), 4);
  Put(d, uint32_t(items.size()), 2);
  Put(d, 0, 2);
  for (const auto& [key, value] : items) {
    Put(d, key, 4);
    Put(d, value, 4);
  }
}

uint32_t StarsOf(const std::vector<LevelStars>& list, std::string_view level) {
  for (const LevelStars& one : list) {
    if (one.level == level) return one.all == 7 ? one.stars : 0x100 + one.all;
  }
  return 0;
}

void SetBit(std::vector<uint8_t>& d, size_t bit) { d[4 * (bit / 32) + 3 - bit % 32 / 8] |= uint8_t(1u << (bit % 8)); }

void TestSpyro() {
  const uint32_t kTask2 = 0x6A49F327, kTime = 0xCEB5FE6F, kEnemies = 0xBBBFD050, kAreas = 0x27302CB8, kNoLoss = 0x53AB42F3;
  const Items goals = {{kTask2, 1}, {kTime, 322}, {kEnemies, 50}, {kAreas, 6}, {kNoLoss, 1}};
  const Items found = {{0x7300D284, 3}, {0x1E9C73DC, 1}, {0x5E19E0C0, 1}, {0x920BAC49, 2}, {0x4F0085B2, 1}};
  std::vector<uint8_t> save(10, 0);
  Group(save, "Level_026", goals);
  Items slow = goals;
  slow[1].second = 323;  // a second too long
  slow.insert(slow.end(), found.begin(), found.end());
  Group(save, "Level_018", {{kTime, 100}});  // no task yet
  Group(save, "Level_009", {{kTask2, 1}, {kEnemies, 99}, {kAreas, 9}, {kNoLoss, 1}});  // no time: never finished in one run
  std::vector<LevelStars> stars = SpyroStars(save);
  CHECK(StarsOf(stars, "Level_026") == 3 && StarsOf(stars, "Level_018") == 0 && StarsOf(stars, "Level_009") == 1);
  CHECK(stars.size() == 2);
  std::vector<uint8_t> other;
  Group(other, "Level_026", slow);
  CHECK(StarsOf(SpyroStars(other), "Level_026") == 5);
  // The three levels whose goals the game sets too high.
  std::vector<uint8_t> high;
  Group(high, "Level_003", {{kTask2, 1}, {kTime, 607}, {kEnemies, 57}, {kAreas, 7}, {kNoLoss, 1}});
  Group(high, "Level_039", {{kTask2, 1}, {kTime, 400}, {kEnemies, 76}, {kAreas, 5}, {kNoLoss, 1}});
  Group(high, "Level_046", {{kTask2, 1}, {kTime, 843}, {kEnemies, 105}, {kAreas, 6}, {kNoLoss, 1}});
  stars = SpyroStars(high);
  CHECK(StarsOf(stars, "Level_003") == 3 && StarsOf(stars, "Level_039") == 1 && StarsOf(stars, "Level_046") == 3);
  CHECK(SpyroStars({}).empty());
}

void TestGiants() {
  std::vector<uint8_t> save(716, 0);
  // Place 4 is Level_208_Ice: finished, three of the four goals, everything collected. Place 15 the last level: all.
  const size_t ice = 3273 + 4 * 12, last = 3273 + 15 * 12;
  for (const size_t n : {0, 6, 7, 8, 10}) SetBit(save, ice + n);
  for (const size_t n : {0, 6, 7, 8, 9, 10}) SetBit(save, last + n);
  SetBit(save, 3273 + 16 * 12);  // an adventure pack
  const std::vector<LevelStars> stars = GiantsStars(save);
  CHECK(stars.size() == 2 && StarsOf(stars, "Level_208_Ice") == 5 && StarsOf(stars, "Level_211_Final_Level") == 7);
  save.pop_back();
  CHECK(GiantsStars(save).empty());
}

void TestTrapTeam() {
  std::vector<uint8_t> save(1004, 0);
  SetBit(save, 4363);                // Level_313, finished
  for (size_t n = 0; n < 4; ++n) SetBit(save, 4363 + 4 * 7 + n);  // Level_310, the fourth star too
  SetBit(save, 4363 + 4 * 17 + 2);  // Level_301, everything collected
  const std::vector<LevelStars> stars = TrapTeamStars(save);
  CHECK(stars.size() == 3 && StarsOf(stars, "Level_313_Tutorial") == 1 && StarsOf(stars, "Level_310_DreamLand") == 7);
  CHECK(StarsOf(stars, "Level_301_The_Machine") == 4);
  CHECK(TrapTeamStars(std::vector<uint8_t>(716, 0xFF)).empty());
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 2) {
    const std::string_view game = argv[1];
    for (int i = 2; i < argc; ++i) {
      std::ifstream in(argv[i], std::ios::binary);
      const std::vector<uint8_t> slot{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
      const std::vector<LevelStars> stars = game == "spyro"       ? SpyroStars(slot)
                                            : game == "giants"    ? GiantsStars(slot)
                                            : game == "trapteam"  ? TrapTeamStars(slot)
                                            : game == "swapforce" ? ZoneStars(slot, 1)
                                                                  : ZoneStars(slot, 0);
      std::printf("file %d (%zu bytes):", i - 1, slot.size());
      for (const LevelStars& one : stars) std::printf(" %s %u/%u", one.level.c_str(), one.stars, one.all);
      std::printf("\n");
    }
    return 0;
  }
  TestSpyro();
  TestGiants();
  TestTrapTeam();
  return Finish("save_stars");
}
