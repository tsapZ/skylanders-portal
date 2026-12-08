#pragma once
// A game's Soul Gem cache file (soul_gem_cache.h) made ready to show: each Soul Gem Skylander with its figure for the
// picture, each save with which ones it has found, named as the games' slot screens count them. The in-game page
// (portal_rex/achievements_ui.cpp, Y on the achievements list) and Core of Light's overview (Core of Light #214) show
// the same thing from it.

#include <cstdint>
#include <string>
#include <vector>

#include "portal/soul_gem_cache.h"

namespace skylanders::portal {

struct SoulGemSkylander {
  std::string name;
  uint16_t toy = 0;      // its figure's toy id, for the picture (Whirlwind's is 0)
  uint16_t variant = 0;  // and variant: SuperChargers' and Imaginators' figures have no variant 0 (Spitfire 3412-16640)
  bool has_toy = false;  // the catalog knows the name (Imaginators' Creation Crystal classes have no figure)
};

struct SoulGemViewSlot {
  std::string label;       // the folder name made short: "Slot 4", "SWAPFORCE 2"
  bool shared = false;     // the game's options file, which keeps the Soul Gems for every slot (SuperChargers)
  int number = 0;          // the slot as the game's slot screen counts it (SoulGemSlotNumber), 0 if none
  std::vector<int> found;  // per Skylander of the list: 0 not found, 1 found, 2 one of two (below)
  int count = 0;           // Soul Gems found; a level's "one of two" counts once
};

struct SoulGemView {
  bool known = false;  // the game left its list
  std::vector<SoulGemSkylander> all;
  std::vector<SoulGemViewSlot> slots;  // the options file first, then by slot number
};

// "One of two": Spyro's Adventure has three levels with two Soul Gems, and its save only counts them; with one found
// the list can't say which, so both show as maybe.
SoulGemView BuildSoulGemView(const SoulGemCache& cache);

// A save folder's slot as the game's own slot screen counts it, from 1: the number after the last '_' (at most three
// digits), plus one for SuperChargers and Imaginators, whose folders count from 0 (SUPERCHARGERS_0 is the first slot);
// Spyro's Adventure's "Skylanders - Slot 4" is 4. 0 when the name has none ("..._OPTIONS").
int SoulGemSlotNumber(const std::string& folder);

// The figure of a Skylander by its catalog name, variant 0 first; Swap Force's swappers by their top half.
SoulGemSkylander SoulGemFigure(const std::string& name);

}  // namespace skylanders::portal
