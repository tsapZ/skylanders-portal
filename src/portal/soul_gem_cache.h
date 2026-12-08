#pragma once
// The Soul Gem cache file (Core of Light #214): each game leaves the Soul Gems its slot saves hold in its user data,
// soul_gems\<title id>.txt (portal_rex/soul_gems.h CacheSoulGems), and Core of Light reads it for its overview
// without the game. Plain text, one line each:
//   all = Bash; Boomer; Chop Chop          the game's Soul Gem Skylanders, in its order
//   slot Skylanders - Slot 4 = Bash; Sonic Boom|Stump Smash
// A slot line names the gems that slot has found; "A|B" is one of the two (a Spyro's Adventure level with two gems and
// one found: the save doesn't say which). Lines starting with # and unknown lines are skipped.

#include <string>
#include <string_view>
#include <vector>

namespace skylanders::portal {

struct SoulGemSlot {
  std::string label;  // the slot's folder name
  std::vector<std::string> gems;
};

struct SoulGemCache {
  std::vector<std::string> all;
  std::vector<SoulGemSlot> slots;
};

std::string SoulGemCacheText(const SoulGemCache& cache);
SoulGemCache ParseSoulGemCache(std::string_view text);

}  // namespace skylanders::portal
