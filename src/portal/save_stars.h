#pragma once
// A level's stars as the six games keep them in their slot saves (2026-12-27, the star rules of a run). Reads only; anything that isn't
// a slot of the game gives nothing.
//
// Spyro's Adventure keeps no stars but the numbers behind them, per level: the first star is the chapter's task, the second the four goals of
//   the run (areas, enemies, no life lost, time), the third everything collected (chests, legendary treasure, Soul Gems, hats, story scroll).
//   Read from the game's own sums (sub_82763990, sub_827638E0); what each level asks for as the chapter list has it, with the three goals the
//   game sets too high as level_star_hook.cpp of SSARecomp corrects them.
// Giants keeps twelve flags per level ("Save - Get Adventure Stars": finished, the four goals, everything collected).
// Trap Team keeps the stars themselves, four per level; the fourth needs Kaos caught and is left out.
// Swap Force, SuperChargers and Imaginators keep a mask per zone (_storyModeRecordStarsMask).

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "portal/run_logic.h"

namespace skylanders::portal {

std::vector<run::LevelStars> SpyroStars(std::span<const uint8_t> slot);
std::vector<run::LevelStars> GiantsStars(std::span<const uint8_t> slot);
std::vector<run::LevelStars> TrapTeamStars(std::span<const uint8_t> slot);
// `field`: the mask's place in the zone's state (portal/vv_save.h): 1 in Swap Force, 0 in the two later games.
std::vector<run::LevelStars> ZoneStars(std::span<const uint8_t> slot, size_t field);

}  // namespace skylanders::portal
