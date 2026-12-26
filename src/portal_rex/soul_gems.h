#pragma once
// A Soul Gem picked up (CoL #71, groundwork for the Subspace mode). Every game plays the movie of
// the Skylander whose Soul Gem was just found, one file per Skylander: Spyro's Adventure
// movies\<name>.bik, Giants movies\<Name>.mov, Swap Force archives\Soul_Gem_<name>_Mix_360.bk2,
// Trap Team movies\soulGem_<toy id>.mov, SuperChargers and Imaginators archives\SG_<name>.bk2.
// Each game names the Skylander for a path it opened (its own SoulGemOf, with the helpers of
// portal/soul_gem_names.h); the log gets one line per Skylander ("Soul Gem movie: Chop Chop
// (game:\movies\chopchop.bik)"), and a Soul Gem run (run_rules.h) unlocks it.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "portal/run_logic.h"
#include "portal/soul_gem_cache.h"
#include "portal/soul_gem_names.h"

namespace skylanders {

// `skylander_of`: the Skylander for a path the game opened if the path is one of its Soul Gem
// movies, else "". Set it once, before the game runs.
void WatchSoulGems(std::string (*skylander_of)(std::string_view path));

// The Skylanders whose Soul Gem movie opened since the game started, oldest first, each once.
// Any thread.
std::vector<std::string> SoulGemsSeen();

// Soul Gems from the game's slot saves, for a game whose movie only opens when the player watches the
// preview (Spyro's Adventure, 2026-11-16: with No nothing opens; the save always gets the gem, see
// portal/save_medals.h). `slots` lists the slot files to watch; `finds` names the Skylanders whose gems
// the newer save has and the older one hasn't (an empty `before` for a slot that is new). A thread of its
// own looks at the files' times once a second and reads a file once its time stayed the same for a
// second (the game has finished writing it); each name goes the movie's way (a log line "Soul Gem
// save: <name>", SoulGemsSeen, OnSoulGem). `valid` (optional): whether a read is a whole slot; one it refuses
// is neither compared nor kept, the next tick reads again. A slot there at the start whose first good read
// comes later takes that read as its baseline (no finds from it); only a slot that wasn't there at the start
// (a new game) is compared with nothing. Set once, before the game runs.
void WatchSoulGemSaves(std::vector<std::filesystem::path> (*slots)(),
                       std::vector<std::string> (*finds)(std::span<const uint8_t> before,
                                                         std::span<const uint8_t> after),
                       bool (*valid)(std::span<const uint8_t> slot) = nullptr);

// Core of Light's Soul Gem overview (Core of Light #214): after each good read of a slot (WatchSoulGemSaves, also a
// slot's first read at the start), the gems that slot holds go into `file`, a small text file the launcher reads
// without the game (the game's user data, soul_gems\<title id>.txt, beside the SDK's achievements\). `all`: the
// game's Soul Gem Skylanders in its order. `in_save`: the gems a watched file holds, with no side effects (no log
// lines, no unlocks); an entry "A|B" stands for one of the two (a Spyro's Adventure level with two gems and one
// found); nothing (std::nullopt) for a file that doesn't keep Soul Gems, which then stays out of the cache
// (SuperChargers watches its slots for finished levels but keeps the gems in its options file, shared by every
// slot). Files are named by their folder ("Skylanders - Slot 4", "SUPERCHARGERS_OPTIONS"). The text:
// portal/soul_gem_cache.h. Set once, before WatchSoulGemSaves.
using SoulGemsInFile = std::optional<std::vector<std::string>> (*)(const std::filesystem::path& file,
                                                                   std::span<const uint8_t> data);
void CacheSoulGems(std::filesystem::path file, std::vector<std::string> all, SoulGemsInFile in_save);
// The game's Soul Gem list and what its slot saves hold (each slot once read; also when the cache file couldn't be
// written), for the in-game Soul Gem page (achievements_ui.cpp); nothing in a game that doesn't call CacheSoulGems.
// Any thread.
std::optional<portal::SoulGemCache> CurrentSoulGems();

// The stars a watched slot holds (portal/save_stars.h), for the star rules of a run. `in_save` reads them after each write the watcher sees
// (not at the start: which slot is played isn't known yet), OnStarsSaved gets them on the watcher's thread; an empty list isn't told.
// Set once, before WatchSoulGemSaves. A game without gems in its saves passes that one no `finds`.
using StarsInFile = std::vector<portal::run::LevelStars> (*)(std::span<const uint8_t> data);
void WatchStarSaves(StarsInFile in_save);
void OnStarsSaved(void (*saved)(std::vector<portal::run::LevelStars> stars));

// A Soul Gem the game's own scripts just handed out (Giants and Trap Team: their pickup script, the game's
// soul_gem_hook.cpp, naming the Skylander), the same way as a save's: a log line "Soul Gem script: <name>",
// SoulGemsSeen, OnSoulGem as a real pickup. Any thread.
void SoulGemFromScript(const std::string& skylander);
// Called with each Skylander's name right after its line (the portal menu: a Soul Gem run's
// find), on the thread that opened the movie or read the save; `from_save` for a find from a save
// (only a real pickup sets it, also in a hub; a movie can be watched again there). Set once, before
// the game runs.
void OnSoulGem(void (*found)(const std::string& skylander, bool from_save));

// The games' SoulGemOf helpers (portal/soul_gem_names.h), here as the games know them.
using portal::AfterPrefix;
using portal::FileStem;
using portal::InFolder;
using portal::SameName;
using portal::SkylanderNamed;
using portal::SkylanderWithId;

}  // namespace skylanders
