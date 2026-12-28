#pragma once
// Rules for a run, off by default (Core of Light #71 and #52). The plain logic is
// portal/run_logic.h (unit-tested); this adds the settings, the current level, the run file and the
// messages.
// - Soul Gem run (run_soul_gems), as the owner described it (2026-11-13) and the idea's author
//   settled on #71: the game's starters at first; a Soul Gem found frees its Skylander; the
//   Skylanders the game has no Soul Gem for come with the levels finished for the first time,
//   spread over the story (all free by the last story level) and picked at random; a level played
//   again brings nothing. One run for all six games: soul_gem_run.txt in the figures folder they
//   share keeps who is free and which levels are done, so the Skylanders freed in one game stay
//   free in the next. Vehicles aren't locked, traps and items only with run_items_locked (below), nor the sidekicks where they are
//   companions (before Trap Team); from Trap Team on the Minis are (2026-12-02). A Soul Gem found
//   in a hub doesn't count (the gems are in levels; a hub could show a Soul Gem's movie for other
//   reasons). How a finished level brings its Skylanders (Core of Light #284, the owner 2026-12-22):
//   run_level_random, on, at random; run_level_pick, off, the player chooses one of three or takes
//   coins instead; run_shop, off, coins per level and a small shop whose stock changes with a level.
//   The player reads "Light Shards" for the coins.
// - Nuzlocke run (run_nuzlocke, Core of Light #263): run_logic.h. Its new Skylanders come with finished levels, or, with
//   run_nuzlocke_gems, by Soul Gems, and levels only bring those without one in the game. A run keeps the way it began with.
// - run_gem_random, off: in a Soul Gem run a gem brings a random Skylander instead of its own (the owner, 2026-12-24).
// - Items locked at first (run_items_locked, off, in both kinds of run): magic items, traps and creation crystals come with
//   finished levels, spread over the story; which ones never are locked, so nobody gets stuck: run_logic.h ExtraOrder.
// - Team size (run_team_size, 0 = off, 1 to 6): in a level, each player puts on at most that many
//   different Skylanders (a placement is one member, a swapper's two halves too); the teams start
//   empty when the level changes (dev/where.h), and the hubs don't count. Without a run the game mode is Challenge then.
// - No healing (run_no_healing): portal_rex/no_healing.h, with a file of its own.
// Real toys on a real portal keep to the same rules (portal/hybrid/toy_gate.h, portal_mode "hybrid"): one the run
// refuses doesn't reach the game while it stands there. Only portal_mode "usb" hands the portal to the game as it is.
// Not yet: a pool per player in co-op. UI thread, but SetStoryLevels and AnyRule.

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <rex/cvar.h>

#include "portal/figure_catalog.h"
#include "portal/figure_stats.h"
#include "portal/run_logic.h"
#include "portal/run_way_text.h"

REXCVAR_DECLARE(bool, run_soul_gems);
REXCVAR_DECLARE(bool, run_gem_random);
REXCVAR_DECLARE(bool, run_level_random);
REXCVAR_DECLARE(bool, run_level_pick);
REXCVAR_DECLARE(bool, run_shop);
REXCVAR_DECLARE(bool, run_seller);
REXCVAR_DECLARE(bool, run_seller_offered);
REXCVAR_DECLARE(bool, run_nuzlocke);
REXCVAR_DECLARE(bool, run_nuzlocke_offered);
REXCVAR_DECLARE(bool, run_nuzlocke_gems);
REXCVAR_DECLARE(bool, run_fall_here);
REXCVAR_DECLARE(bool, run_second_chance);
REXCVAR_DECLARE(bool, run_versions_apart);
REXCVAR_DECLARE(bool, run_items_locked);
REXCVAR_DECLARE(bool, run_shop_missed);
REXCVAR_DECLARE(int32_t, run_shop_every);
REXCVAR_DECLARE(int32_t, run_packs);
REXCVAR_DECLARE(bool, run_star_shards);
REXCVAR_DECLARE(bool, run_stars_more);
REXCVAR_DECLARE(bool, run_stars_offered);
REXCVAR_DECLARE(bool, run_gem_finish);
REXCVAR_DECLARE(bool, run_gates_open);
REXCVAR_DECLARE(int32_t, run_redraw);
REXCVAR_DECLARE(int32_t, run_team_size);

namespace skylanders::run {

// Which run is on: a Nuzlocke run (run_nuzlocke, it goes first) or a Soul Gem run; Active: any of the two.
bool Nuzlocke();
bool Active();
// Whether any rule can refuse a Skylander now: a run, or a team size. Any thread.
bool AnyRule();

// The run's settings belong to the profile, for all six games (the owner, 2026-12-22): game_mode.txt next to its figures,
// written by this menu and by Core of Light. FollowMode takes over what the file says when it changed since the last look
// (at the start, when the menu opens, when the Game mode page stored it); without the file each game's own settings file
// counts, as before. A run that goes keeps its rules (run_logic.h RunGoes): they are noted in its own file with its first
// progress, and whatever a settings file or an older Core of Light says since is put back here, in game_mode.txt too. UI thread.
void FollowMode();
// A limit from before there was a Challenge (run_logic.h ChallengeUntold): what to tell the player now, once for the
// profile; empty when there is nothing to tell, or when the file can't keep that it was told. UI thread.
std::string TellChallenge(bool german);
// The game mode (run_logic.h Mode) the rules go by now.
portal::run::Mode CurrentMode();

// The menu's page "Game mode" (run_logic.h ModePage): a copy, nothing of it counts until the page is closed. OpenModePage
// starts it from the settings as they are; Page is null while it isn't open. UI thread.
void OpenModePage();
const portal::run::ModePage* Page();
void EditModePage(const std::function<void(portal::run::ModePage&)>& edit);
// Closes it: what changed counts from now on and goes into the file in one write. kNotKept: it counts for this session
// only, the file couldn't be written. UI thread.
enum class PageStored { kUnchanged, kKept, kNotKept };
PageStored CloseModePage();
// The game is closing with the page still open: into the file only. Any thread, more than once does no harm.
void KeepModePage();
// What the run file didn't take is tried once more: every 10 s by itself, and when the game closes. Any thread.
void KeepRun();
// What the page's texts go by (portal/run_way_text.h): its values, or the settings while it isn't open, this game, and how the
// run of the page's mode stands. That run has a file of its own, also when the game plays by another mode until the page is
// closed. Cheap enough for every frame. UI thread.
run_way_text::PageState CurrentPageState();

// The characters the portal menu can put on in this game (CharacterName): a Nuzlocke run brings only those, since
// Imaginators' toys need a file of the player's own.
void SetPlayable(const std::vector<std::string>& characters);

// A Nuzlocke run shows only who is or was in it: Hidden is true for the others. Fallen: it was in the run and fell; it
// keeps its place in the menu, crossed out, and can't be put on (Locked).
bool Hidden(const portal::SkylanderInfo& sky);
bool Fallen(const portal::SkylanderInfo& sky);
// Where a fallen one fell, for its page in the menu.
portal::run::Grave GraveOf(const portal::SkylanderInfo& sky);

// The packs `user` chooses the first Skylander from (dealt when there are none yet), empty when they have one or no
// Nuzlocke run is on. OpenPack: who was in pack `index`, now in the run; "" when that isn't possible.
std::vector<std::string> Packs(uint32_t user);
std::string OpenPack(uint32_t user, size_t index);
// Three new packs, run_redraw times in a run.
uint32_t RedrawsLeft();
bool RedrawPacks(uint32_t user);

// The game says this Skylander is out of health: in a Nuzlocke run it is gone now, in all six games or in this one
// (run_fall_here), or it stays for the run's one second chance (run_second_chance). kNot: it wasn't in the run, a hub, or
// Battle Mode against another player.
enum class FellHow { kNot, kGone, kGoneHere, kSaved };
// `place`: the level's name, `level`: the Skylander's own (0: not known).
FellHow Fell(const portal::SkylanderInfo& sky, std::string_view place, uint32_t level);
// The name it falls by: its character's, or the version's own with run_versions_apart ("Legendary Spyro").
std::string FallName(const portal::SkylanderInfo& sky);
// Fallen in this game only: in the others it is still in the run.
bool FallenHere(const portal::SkylanderInfo& sky);

// The characters (NameKey) of `user`'s team in this level.
std::vector<std::string> TeamMembers(uint32_t user);
// A Nuzlocke run is under way and none of its Skylanders can play in this game: all of them are from later ones.
bool NobodyPlaysHere();

// How the Nuzlocke run stands.
struct Standing {
  std::vector<std::string> alive, fallen;
  size_t levels = 0;
  bool lost = false;
  bool lost_here = false;  // with `lost`: in this game only, others are left in another one
  bool begun = false;  // RunBegun: `gems` counts until a new run, whatever run_nuzlocke_gems says by now
  bool gems = false;
};
Standing CurrentStanding();

// This game's story levels as dev/where.h names them (from the game's own level table), set once
// before the game runs: a first finish spreads the locked Skylanders over the ones not done yet.
// Without them, a first finish frees one.
void SetStoryLevels(std::vector<std::string> levels);

// The items, traps and crystals the portal menu can put on (run_logic.h ExtraOf), each with the name its card has: a
// finished level frees one of these first.
void SetExtras(const std::vector<std::pair<std::string, std::string>>& names);

// Whether an item, a trap or a crystal (run_items_locked) or an adventure pack (run_packs) is locked in this run. Other
// figures: false.
bool ExtraLocked(const portal::SkylanderInfo& sky);

// Whether a figure is locked in this Soul Gem run (a Skylander that is neither a starter nor freed
// yet, or ExtraLocked). Other companions and figures the catalog can't name a character for are never locked.
// Cheap enough for every card in every frame (the run file is looked at once a second at most).
bool Locked(const portal::SkylanderInfo& sky);

// Locked, with the player's message (English or German as the menu).
bool LockedMessage(const portal::SkylanderInfo& sky, bool german, std::string& why);

// Whether the character can turn up in this game at all. A real toy of a later game isn't locked but unknown: the game
// says so itself, and no level would free it.
bool InThisGame(const portal::SkylanderInfo& sky);

// Imaginators' creation crystals in a Soul Gem run (Core of Light #71, run_logic.h CrystalLocked): an
// Imaginator can be played once a Sensei of its battle class is free. The game says which Senseis
// teach a crystal's class (FigureStats::battle_class, the game's own number) and the class's
// name; nothing (or no Senseis) while its files aren't read, and then no crystal is locked. Any
// thread; the provider must not block.
struct CrystalClass {
  std::vector<uint16_t> senseis;  // toy ids
  std::string name_en;
  std::string name_de;
};
using CrystalClassProvider = std::function<std::optional<CrystalClass>(uint8_t battle_class)>;
void SetCrystalClassProvider(CrystalClassProvider provider);

// Whether a creation crystal is locked in this run, itself (ExtraLocked) or its Imaginator; `stats` from the crystal's file
// (null: not known, free). Other figures: false.
bool CrystalLocked(const portal::SkylanderInfo& sky, const portal::FigureStats* stats);

// CrystalLocked, with the player's message.
bool CrystalLockedMessage(const portal::SkylanderInfo& sky, const portal::FigureStats* stats, bool german,
                          std::string& why);

// Whether the player is in a level now (not a hub, not before the first level).
bool InPlay();

// Whether a Skylander out of health stays off the portal until the level ends: with a team size per
// level, and in a Soul Gem run (the owner's yes, 2026-11-13, after the idea's video on #71: a
// knocked-out Skylander rests until it can be summoned again).
bool KeepsTiredOut();

// Whether `user`'s team for this level is full for a placement led by `lead` (its first figure);
// `why` gets the message.
bool TeamRefuses(uint32_t user, const portal::SkylanderInfo& lead, bool german, std::string& why);

// A Skylander led by `lead` went on for `user`, or stands there: one member of this level's team, also without a limit (one
// may be set later in the level). Counted once, however often it is told. The first creation crystal of a run with
// run_items_locked is the one the player chose: free from then on.
void Placed(uint32_t user, const portal::SkylanderInfo& lead);

// Whether a Soul Gem brings a random Skylander now (a Soul Gem run with run_gem_random): the game's gems then show a
// question mark instead of their own Skylander. Any thread.
bool GemsAreRandom();

// Who comes out of this game's Soul Gems with run_gem_random, by the gem's own Skylander (its catalog name): who would
// join if that gem were the next one, or "" (nobody). `opened`: found before in this run. Draws the run's seed when it has
// none, so what a gem says before it is found is what it brings. Nothing when the switch is off, the run file can't be
// read right now or `generation` (in and out, 0 at first) says nothing changed since the last call. UI thread.
struct GemContent {
  std::string gem;
  std::string joins;
  bool opened = false;
};
std::vector<GemContent> GemContents(uint64_t& generation, uint32_t& seed);

// A Skylander's Soul Gem was found (its catalog or game name): the Skylander that frees now, its own or with
// run_gem_random the one the run's seed put there; "" when it brings nobody (a starter's, one opened before, one in a hub
// unless the find came from the save; in a Nuzlocke run only with run_nuzlocke_gems, always its own, and nobody who fell).
// Writes the run file.
std::string SoulGemFound(std::string_view skylander, bool from_save = false);
// Whether what SoulGemFound, LevelFinished or StarsSaved were told last couldn't be counted, as the run file is there but can't be
// read right now (another program holds it). Nothing has changed then: tell it again later (portal/late_news.h), a gem with
// `from_save`, since the player may be in a hub by then. UI thread.
bool Untold();
// Elemental gates open for everyone (run_gates_open): in every kind of run and in Challenge, not in the normal game. The
// game's hook at the gate's check asks GatesOpen, any thread, every frame if it likes: five flags, no lock. The game says
// OfferOpenGates at its start; without it the menu has no row for it.
void OfferOpenGates();
bool OpenGatesOffered();
bool GatesOpen();
// The gem SoulGemFound had last lies in a level finished before and counts at its next end (run_gem_finish). UI thread.
bool GemWaits();

// A level was finished (the game's own signal): the Skylanders its first finish in this run frees,
// picked at random; empty for a hub, a level finished before, or when none is left. With run_items_locked the items, traps
// and crystals it frees are among the names, more than two as their number. Writes the run file.
// `stars` and `all_stars`: the stars the level has now and all it can have, one bit each (logic::TakeStars); also for a level
// finished before. One who came back for them is among the names.
std::vector<std::string> LevelFinished(std::string_view level, uint32_t stars, uint32_t all_stars, bool german);
// The stars the slot save just written has (portal/save_stars.h): the new ones of the levels finished in this run. They are kept for a
// level the run counts only later. Nothing while the star rules aren't offered (run_stars_offered). Writes the run file. UI thread.
portal::run::SavedStars StarsSaved(std::vector<portal::run::LevelStars> stars);
// The level LevelFinished counted last brought nobody, and only Soul Gems will from now on (no choice, no shop). UI thread.
bool OnlyGemsBring();
// The coins the last call of LevelFinished brought. UI thread.
uint32_t LevelCoins();

// What the run holds for the player now, for the menu: the choice after a level, the coins, the shop.
struct Choices {
  std::vector<std::string> offer;  // choose one of these, or take the coins; empty: nothing to choose
  uint32_t waiting = 0;            // choices to make, this one counted
  uint32_t coins = 0;
  std::vector<std::string> shop;   // empty with the shop off, or while it isn't there
  uint32_t shop_in = 0;            // new levels until it is there again (run_shop_every); 0: it is
};
Choices CurrentChoices();
// The player's answers; false when it isn't possible (not offered, too few coins, the run file can't
// be read right now). They write the run file.
bool TakeOffer(std::string_view skylander);
bool DeclineOffer();
bool Buy(std::string_view skylander);

// The shop as a character in the hub (portal_rex/run_seller.h): what he has now, fit for this game, and his theme (kNone: none
// yet, before the run's first finished level). `soul_gem`: this game has a Soul Gem of that Skylander to show.
struct SellerWare {
  std::string skylander;
  bool soul_gem = false;
};
std::vector<SellerWare> SellerWares();
portal::Element SellerElement();
// The shop is on and there now (run_shop_every).
bool ShopOpen();
// Whether a level has counted in this run: before the first one the shop is closed, after that an empty one is sold out.
bool AnyLevelFinished();

// Starts the run over, for all six games: only the starters. `seed`: who is in which Soul Gem, from a friend's code; 0: the
// run draws its own. Writes the run file. The rules of the new one are stored before (ModePage::Start, then CloseModePage).
void NewRun(uint32_t luck = 0);
// The luck of the run of that kind (RunState::luck), for its code; 0: none, or a run from before there was one. UI thread.
uint32_t LuckFor(portal::run::Mode mode);
// Whether a run of `mode` has begun (its own file, also when another mode is on), and the same for the mode that is on.
bool Begun(portal::run::Mode mode);
bool UnderWay();

// The Skylanders freed in this run so far (starters not counted).
size_t FoundCount();

}  // namespace skylanders::run
