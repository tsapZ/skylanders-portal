#pragma once
// The plain rules of a run (Core of Light #71, the Soul Gem run; #52, a team size per level), without
// the menu, the settings or ReXGlue, so they are unit-tested (tests/run_logic_test.cpp);
// portal_rex/run_rules.cpp puts them to work.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"

namespace skylanders::portal::run {

// A name's letters and digits in lower case: "Jet-Vac" -> "jetvac".
std::string NameKey(std::string_view name);

// Whether a level name as dev/where.h gives it is a hub, or unknown (empty): Level_Hub (Spyro's
// Adventure), Level_Hub_2_Stage_n (Giants), town_stateN (Swap Force's Woodburrow), Level_Hub_2014_01
// (Trap Team), Academy (SuperChargers), Hub_2016 and Overland_Map (Imaginators).
bool IsHubLevel(std::string_view level);

// Whether it is an arena where players fight each other: PvP_Level_001 and on (Spyro's Adventure, Giants). Swap Force
// and the later games have a state of their own for a defeat there (PvPDead), which isn't told as a fall at all.
bool IsVersusLevel(std::string_view level);

// Whether `character` belongs to `game`'s starter pack (the Skylanders the game came with), by name
// in any spelling: "Spyro's Adventure" Spyro, Gill Grunt, Trigger Happy. An empty `game` (not known)
// takes every game's starters.
bool IsStarter(std::string_view game, std::string_view character);

// The starter pack's names of `game` (every game's for an empty `game`).
std::vector<std::string_view> StartersOf(std::string_view game);

// The run's list `open` with `game`'s starters added: the starters of a game the run was played in stay free in the
// games after it ("wer im Team war, bleibt", the owner 2026-11-30). An empty `game` (not known) leaves it as it is.
std::string WithStarters(std::string_view open, std::string_view game);

// A list of names separated by ';', empty parts left out.
std::vector<std::string> SplitList(std::string_view list);
// Whether the list has `name` (in any spelling).
bool ListHas(std::string_view list, std::string_view name);
// The list with `name` added at the end.
std::string ListAdd(std::string_view list, std::string_view name);

// A Soul Gem run as the owner described it (2026-11-13): the starters at first, a Soul Gem found
// brings its Skylander, and the Skylanders the game has no Soul Gem for come one per level
// finished, not always in the same order; a level played again brings nothing.

// Whether finishing `level` of `game` brings a Skylander: a level (not a hub) not in `done`, the
// levels finished so far in this run (RunState::done, LevelKey entries).
bool FirstFinish(std::string_view game, std::string_view level, std::string_view done);

// The Skylander a first finish brings: one of `candidates` (the game's Skylanders without a Soul
// Gem in it, no starters) that `open` (the run's list: the finds and the earlier rewards) doesn't
// have yet, chosen by `random` (any number: the game draws one, the tests fix it); "" when none is
// left.
std::string PickReward(const std::vector<std::string>& candidates, std::string_view open, uint32_t random);

// How many Skylanders a first finish brings: the `left` still locked spread over the `levels_left`
// story levels not finished yet (this one included), rounded up, so all are free by the last
// level ("Spread over the story", darkmattereli-hue on #71, 2026-11-13). No level left: all.
size_t RewardCount(size_t left, size_t levels_left);

// The run's state, one for all six games (the Skylanders freed in one game stay free in the next:
// darkmattereli-hue on #71), kept as text: "open=<names>" and "done=<game>/<level> ..." lines,
// each a ';' list, and since #284 "coins=", "picks=", "offer=" and "shop=", written only when they hold something, so
// the file of a run without them stays as an older version wrote it. Other lines are left out.
struct RunState {
  std::string open;  // the Skylanders freed so far: Soul Gems found and level rewards
  std::string done;  // the levels finished so far, "<game>/<level>"
  uint32_t coins = 0;  // the run's own coins, nothing to do with a figure's gold
  uint32_t picks = 0;  // choices the player still has to make, the one of `offer` counted
  std::string offer;   // the Skylanders to choose from now; kept, so leaving the game doesn't deal new ones
  std::string shop;    // what the shop has until the next level is finished for the first time
  std::string theme;   // the seller's theme for that stock, an element's name (ThemeNamed); empty: no seller
  // Random Soul Gems (OpenGem below), only once that switch was on in this run:
  uint32_t seed = 0;  // decides who is in which gem; 0: not drawn yet
  // Decides everything else that is drawn in this run, and `seed` when that is drawn: from a friend's code, or drawn when the run
  // begins. 0: a run from before there was one, every draw is its own.
  uint32_t luck = 0;
  std::string gems_opened;  // the gems opened so far, "<game>/<the gem's own Skylander>"
  // Found in a level played again and waiting for its end (run_gem_finish, WaitGem): as in gems_opened.
  std::string gems_waiting;
  // A Nuzlocke run only (Core of Light #263), kept in a file of its own, so a Soul Gem run going on stays as it is:
  std::string fallen;     // the Skylanders that fell: gone until a new run
  std::string graves;     // where they fell: a ';' list of "<name>|<level's name>|<the Skylander's level>"
  // Fell in one game only (run_fall_here): "<game>/<name>". In the file such a Skylander stays in `open`; what a game
  // works with is ViewOf, where it is in `fallen`.
  std::string away;
  uint32_t chances = 0;   // second chances used (run_second_chance: one in a run)
  // The versions that fell on their own (run_versions_apart): "<game>/<life>", or "/<life>" for all six games (LifeOf). Their
  // character stays in `open` while another version of it is left.
  std::string versions;
  // The magic items, traps and creation crystals free so far (run_items_locked), as ExtraOf names them. An older version of
  // the games leaves the line out when it writes; CatchUpExtras gives them back by the levels finished then.
  std::string extras;
  std::string bought;     // the adventure packs bought in the shop (run_packs), as PackOf names them
  std::string stars;      // the stars counted so far: a ';' list of "<LevelKey>:<bits>" (TakeStars)
  std::string packs;      // the packs to choose a first Skylander from, one in each
  uint32_t starters = 0;  // who has taken a first Skylander from the packs: bit 0 the first player, bit 1 the second, ...
  uint32_t redrawn = 0;   // how often the packs were drawn again
  // New Skylanders come by Soul Gems (run_nuzlocke_gems): the line "way=gems". Without it, as in every run from before the
  // choice was there, by finished levels. Chosen when the run begins (ChooseWay) and the same until a new one.
  bool gems = false;
  // The rules this run goes by, from its first progress on (KeepRules): a ';' list of "<setting>=<value>". Without the line, as in
  // every file from before 2026-12-27 or written by an older version since, they are noted again as the settings say then.
  std::string rules;
  // Which rules the functions below go by. Not in the file: the file it was read from says it.
  bool nuzlocke = false;
  // A Nuzlocke run: only these can come, as keys (NameKey); empty: everyone. The ones the menu can put on, since
  // Imaginators' toys need a file of the player's own. Not in the file either.
  std::unordered_set<std::string> only;
};
RunState ParseRunState(std::string_view text);
std::string FormatRunState(const RunState& state);
// Whether `text` is a whole run file as FormatRunState writes it: not empty, not cut off, not the zeros a power cut
// leaves. Another one is read from the copy next to it (<file>.bak), else as far as it goes.
bool IsWholeRunText(std::string_view text);
// The key a finished level has in RunState::done.
std::string LevelKey(std::string_view game, std::string_view level);

// How a level brings Skylanders (Core of Light #284, the owner 2026-12-22: both ways, each its own switch).
struct RunRules {
  bool random = true;  // RewardCount Skylanders, picked at random (the run as it was before)
  bool pick = false;   // the player chooses one of three; with `random` too, one is chosen and the rest come at random,
                       // without it every one of the level's Skylanders is a choice
  bool shop = false;   // coins for a level finished for the first time, and something to buy with them
  bool seller = false;  // the shop is a character in the hub: its stock is DealWares'
  bool missed = false;  // the shop has the Soul Gems of finished levels first (MissedGems)
  bool gem_random = false;  // a gem brings a Skylander of the run's seed (OpenGem), so a missed one stands for that one
  bool packs = false;   // one place in the shop is for an adventure pack (PackWay::kShop), until all are bought
};
// The coins. Turning a choice down twice is one buy in the shop ("nicht zu viel", the owner).
inline constexpr uint32_t kCoinsDeclined = 50;
inline constexpr uint32_t kCoinsLevel = 25;  // only with the shop: without it nothing would take them
inline constexpr uint32_t kCoinsStar = 10;
inline constexpr uint32_t kCoinsAllStars = 20;
inline constexpr uint32_t kShopPrice = 100;
inline constexpr size_t kOfferSize = 3;
inline constexpr size_t kShopSize = 3;
inline constexpr uint32_t kMaxCoins = 9999;

using Random = std::function<uint32_t()>;  // any number; the game draws, the tests fix it
// The draws for one thing in a run with this luck: `what` names it ("level/Giants/Level_201"), so who plays the levels in another
// order still gets the same from each. The same with every compiler.
Random LuckOf(uint32_t luck, std::string_view what);

// Up to `count` different Skylanders of `candidates` that neither `open` nor `keep` has, `keep` first: a ';' list. Names
// of `keep` that are free by now or aren't in `candidates` (another game is running) are replaced.
std::string Deal(const std::vector<std::string>& candidates, std::string_view open, std::string_view keep, size_t count,
                 const Random& random);

// Finishing `level` of `game` in this run: the Skylanders it frees at once. Changes `state`: they are in `open`, the
// level in `done`, the choices in `picks` and `offer`, the coins, a new stock in the shop. Nothing happens for a hub or a
// level finished before. `story`: the game's story levels (empty: not known, then a level brings one Skylander).
std::vector<std::string> FinishLevel(RunState& state, std::string_view game, std::string_view level,
                                     const std::vector<std::string>& story, const RunRules& rules, const Random& random);

// The offer fit for `game` (Deal): after a game was changed or an offered Skylander was bought. No Skylander left to
// offer: the choices end.
void RefreshOffer(RunState& state, std::string_view game, const Random& random);
// Everyone still missing in this Soul Gem run has a Soul Gem in `game`: a level frees nobody by itself any more.
bool OnlyGemsLeft(const RunState& state, std::string_view game);

// The stars of a level (or what a game has in their place), one bit each.
struct StarRules {
  bool shards = false;  // kCoinsStar for each new one, kCoinsAllStars more for the last (run_star_shards, with the shop)
  bool more = false;    // all of a level: one more to choose, in a Nuzlocke run the last fallen one back (run_stars_more)
};
struct StarGain {
  uint32_t fresh = 0;  // new ones in this run
  bool all = false;    // with these the level has all
  uint32_t coins = 0;
  std::string back;    // who came back
};
// `stars` is what the level has now, `all` every star it can have. Each counts once in a run, whatever the switches say: one
// turned on later doesn't pay for the past. What the level itself brings (FinishLevel) comes first.
StarGain TakeStars(RunState& state, std::string_view game, std::string_view level, uint32_t stars, uint32_t all,
                   const StarRules& rules, const Random& random);
// What a slot save says about a level (portal/save_stars.h); the levels without a star aren't listed.
struct LevelStars {
  std::string level;
  uint32_t stars = 0, all = 0;
};
// What a save brought: the new stars of the levels finished in this run, all levels together.
struct SavedStars {
  uint32_t fresh = 0;
  uint32_t coins = 0;
  std::vector<std::string> back;  // who came back
  bool more = false;              // one more to choose
};
// TakeStars for every level of `save` that is finished in this run; the others wait until they are. A run that had finished
// levels of the game before it counted stars (no "<game>/:1" in RunState::stars) gets nothing for those: what the save has is
// noted, also when the next level is finished first.
SavedStars TakeSavedStars(RunState& state, std::string_view game, const std::vector<LevelStars>& save, const StarRules& rules,
                          const Random& random);
// A fallen Skylander is back in the run, with every version and in every game; false when `name` didn't fall.
bool ComeBack(RunState& state, std::string_view name);

// The player takes `name` of the offer: it is free, and the next choice is dealt if there is one. False when the offer
// doesn't have it.
bool TakeOffer(RunState& state, std::string_view game, std::string_view name, const Random& random);
// The player takes nobody: coins instead, with a `shop` that takes them. False without an offer.
bool DeclineOffer(RunState& state, std::string_view game, const Random& random, bool shop = true);

// Buys `name` from the shop. False when it isn't in the stock or the coins don't reach. Its place stays empty until the
// next level, so a full purse can't empty the list in one go.
bool Buy(RunState& state, std::string_view name);

// Items, traps and crystals locked at first (run_items_locked, off by default; players asked for it in a poll,
// 2026-12-25). Each story level finished for the first time frees some, in the game's own order (ExtraOrder), spread over
// the story as the Skylanders are (RewardCount), so all are free with the last level. What isn't in the order is never locked: the adventure packs and
// SuperChargers' trophies (they open levels and races), vehicles, sidekicks, and what the story can ask for (below).
//
// The name of what locks `sky`, the same for all its versions: an item's ("Hidden Treasure" for the platinum chest too),
// one for all traps and one for all crystals of an element ("Air Trap", "Fire Creation Crystal"). Empty: never locked.
std::string_view ExtraOf(const SkylanderInfo& sky);
// It as the player reads it; the items keep their names, as in the games' figure lists.
std::string ExtraName(std::string_view extra, bool german);
// The ones a level just freed as the message names them: up to two by name; of more, the traps and crystals still by name (a
// crystal brings an Imaginator), the items as a number. `name`: how the player reads one.
std::vector<std::string> ExtrasTold(const std::vector<std::string>& extras,
                                    const std::function<std::string(const std::string&)>& name, bool german);
// What `game` locks, in the order it comes free. Trap Team's Water and Life Trap aren't in it: they came with the game, so
// its story can be played with them, and its tutorial asks for the water one.
std::span<const std::string_view> ExtraOrder(std::string_view game);
// Whether `extra` is locked in `game`. Imaginators' crystals stay open until the first one goes on (FirstCrystal): the
// player's first Imaginator is on whichever crystal they have.
bool ExtraLocked(const RunState& state, std::string_view game, std::string_view extra);
// What finishing `level` frees, before FinishLevel counts it: as many as RewardCount says. `can`: the
// ones the menu can put on, as NameKey (Imaginators' own toys need a file); they come first. Empty: all.
std::vector<std::string> FinishExtras(RunState& state, std::string_view game, std::string_view level,
                                      const std::vector<std::string>& story, const std::unordered_set<std::string>& can = {});
// The switch came on in the middle of a run: what the levels finished in `game` before would have brought, everything when
// its story is done. True when that changed something.
bool CatchUpExtras(RunState& state, std::string_view game, const std::vector<std::string>& story,
                   const std::unordered_set<std::string>& can = {});
// A creation crystal goes on: the run's first one is free from now on. False when there is one already.
bool FirstCrystal(RunState& state, std::string_view game, std::string_view extra);

// Adventure packs in a run (run_packs, 0 by default; a poll of 2026-12-26 wanted every way, the owner: all as a choice).
// They open levels beside the story, so they aren't among the items above. The numbers are the setting's.
enum class PackWay {
  kOpen = 0,    // from the start, as in the normal game
  kShop = 1,    // each is bought once, the shop has one until all are
  kLevels = 2,  // one opens after every third new level (kPackEvery) of the game, in PacksOf's order
  kStory = 3,   // all open once every story level is finished
};
inline constexpr uint32_t kPackEvery = 3;
// The way `setting` means. Without a shop nobody could buy one: they come by levels then.
PackWay PackWayOf(int setting, bool shop);
// The setting `step` (1 or -1) further on and round, without the shop's way when there is no `shop`.
int NextPackWay(int setting, int step, bool shop);
// The adventure pack `sky` is, the same for all its versions ("Dragon's Peak"); empty for every other figure. The battle
// mode's arena (Volcanic Vault) isn't one.
std::string_view PackOf(const SkylanderInfo& sky);
bool IsPack(std::string_view name);
// The packs `game` can play; none in SuperChargers.
std::span<const std::string_view> PacksOf(std::string_view game);
// The way as it is now: with every story level done all packs are open, whatever the way. Without this the shop's could stay
// locked for good: a run brings Light Shards and new stock only with new levels, in Giants just enough for the four packs.
PackWay PackWayNow(const RunState& state, std::string_view game, PackWay way, const std::vector<std::string>& story);
bool PackLocked(const RunState& state, std::string_view game, std::string_view pack, PackWay way,
                const std::vector<std::string>& story);
std::vector<std::string> LockedPacks(const RunState& state, std::string_view game, PackWay way,
                                     const std::vector<std::string>& story);
// How many new levels of `game` are left until `pack` opens (PackWay::kLevels); 0: it is open, or not one of the game's.
uint32_t PackOpensIn(const RunState& state, std::string_view game, std::string_view pack);
// The stock's packs fit for `game`: one of another game, or one that is open by now, goes and another takes its place.
// `way` other than the shop's: none stays.
void RefreshPacks(RunState& state, std::string_view game, PackWay way, const Random& random);

// The seller in the hub (portal/run_seller.h). Each stock has its own theme, so another seller each time: `least` to `most`
// of the wares have his element, the others have another one ("Spooky" and Undead: themuffin_god's idea).
struct SellerTheme {
  std::string_view seller;  // who that is; empty: not decided yet
  Element element;
  uint8_t least, most;
};
inline constexpr SellerTheme kSellerThemes[] = {
    {"Spooky", Element::kUndead, 1, 2}, {"", Element::kMagic, 1, 2}, {"", Element::kEarth, 1, 2},
    {"", Element::kWater, 1, 2},        {"", Element::kFire, 1, 2},  {"", Element::kTech, 1, 2},
    {"", Element::kLife, 1, 2},         {"", Element::kAir, 1, 2},   {"", Element::kLight, 1, 1},
    {"", Element::kDark, 1, 1},
};
// The theme of an element, or by the element's English name (RunState::theme); null when there is none.
const SellerTheme* ThemeOf(Element element);
const SellerTheme* ThemeNamed(std::string_view element);
// A new stock for the seller, and his theme with it. He sells `game`'s real Soul Gems (HasSoulGem), of the Skylanders this
// run doesn't have yet; the run's other Skylanders only when fewer of those are left than he has places.
// `missed` (MissedGems): those come before all others.
void DealWares(RunState& state, std::string_view game, const Random& random, const std::vector<std::string>& missed = {});
// The stock fit for `game`: a ware from another game, or one that is free by now, is replaced. A place that was bought
// empty stays empty.
void RefreshWares(RunState& state, std::string_view game, const Random& random, const std::vector<std::string>& missed = {});
// The same for the shop without a seller.
void RefreshShop(RunState& state, std::string_view game, const Random& random, const std::vector<std::string>& missed = {});

// A Nuzlocke run, as with Pokemon (the owner, 2026-12-22): nobody is there at the start, not even the game's starters; the
// first Skylander comes from one of three packs; a level finished for the first time brings one new Skylander (at random,
// or one of three to choose); one that falls is gone for the whole run. Soul Gems bring nobody. FinishLevel, TakeOffer,
// DeclineOffer, RefreshOffer and Buy above follow these rules for a state with `nuzlocke`.
// With RunState::gems the others come as in a Soul Gem run instead: a Soul Gem brings its Skylander (FindGem), and levels,
// choices and the shop bring those the game has no Soul Gem for, all of them by the last story level.

// Whether the run has begun: somebody is or was in it, or a level counts already.
bool RunBegun(const RunState& state);
// Whether the run goes: the rules are fixed from here until a new one (the owner, 2026-12-27: changing them in the middle feels
// like cheating). With its first progress: a level that counts, a Soul Gem, a fall or the second chance. Packs that were drawn or
// opened aren't any yet, so somebody who only looks round, or has just taken a first Skylander, can still change everything.
bool RunGoes(const RunState& state);
// How new Skylanders come into a Nuzlocke run, as the setting says it now; nothing changes in one that goes.
void ChooseWay(RunState& state, bool gems);
// `name`'s Soul Gem was found in `game`: they join the run. False when nobody comes: in the run already, fallen, a starter
// of a Soul Gem run, a Nuzlocke run by finished levels, or a gem that isn't a Skylander's this run could bring (Imaginators
// has some for its battle classes).
bool FindGem(RunState& state, std::string_view game, std::string_view name);

// Everyone who can turn up in `game`: each character it can use, the starters and those with a Soul Gem too.
// `only`: as RunState::only.
std::vector<std::string> NuzlockeCandidates(std::string_view game, const std::unordered_set<std::string>& only = {});
inline constexpr size_t kPacks = 3;
// Deals the packs when `player` (0 = the first) has no first Skylander yet: three different ones, of three different
// elements while there are enough. Packs dealt before stay, but one whose Skylander `game` doesn't have (they were dealt
// for another game) or who is in the run by now is dealt anew. False when there is nothing to open for this player.
bool DealPacks(RunState& state, std::string_view game, uint32_t player, const Random& random);
// Three new packs, at most `allowed` times in a run. False when that is used up or no packs are there.
bool RedrawPacks(RunState& state, std::string_view game, uint32_t player, uint32_t allowed, const Random& random);
// `player` opens pack `index`: the Skylander in it joins, the others go. Its name, "" when there is no such pack, the
// player has a first Skylander already or this one was in the run before.
std::string OpenPack(RunState& state, uint32_t player, size_t index);
// `name` fell: out of the run. False when it wasn't in it (one that fell before, another player's).
// `place`: the level's name as the player reads it ("": not known), `level`: the Skylander's own (0: not known).
// `here`: the game it fell in, when it only counts there; "": in all six.
bool Fall(RunState& state, std::string_view name, std::string_view place = {}, uint32_t level = 0, std::string_view here = {});
// The run's one second chance for `name`, who is about to fall: false when it is used up or `name` isn't in the run.
bool TakeSecondChance(RunState& state, std::string_view name);
// The name `sky` falls by when every version has a life of its own (run_versions_apart): "Spyro" for the plain figure and its
// recolours (the same toy in another colour), "Spyro (Series 2)", "Legendary Spyro", ... for the others. Swap Force's halves
// go by their character. Empty for what is no run's Skylander.
std::string LifeOf(const SkylanderInfo& sky);
// Every life of `character` among the figures `game` can use, each once.
std::vector<std::string> LivesIn(std::string_view game, std::string_view character);
// Whether the version `life` fell on its own, in `game` or everywhere; and whether it is still there in the other games.
bool VersionFell(const RunState& state, std::string_view game, std::string_view life);
bool VersionFellHere(const RunState& state, std::string_view game, std::string_view life);
// The versions that fell on their own, as `game` sees it, without those of a character that is in `fallen`.
std::vector<std::string> FallenVersions(const RunState& state, std::string_view game);
// `life`, a version of `character`, fell: only that one is gone, in `game` (`here`) or in all six. The last one `game` can
// use takes the character with it, in every game without a version left: a later one has more. False when it wasn't in the run.
bool FallVersion(RunState& state, std::string_view game, std::string_view character, std::string_view life,
                 std::string_view place, uint32_t level, bool here);
// The run as `game` sees it: who fell only there is fallen, who fell only elsewhere is in the run. And back, for the file.
// Doing either twice changes nothing.
RunState ViewOf(RunState state, std::string_view game);
RunState WholeOf(RunState state, std::string_view game);
// Where `name` fell; empty for one that didn't, or from a run file without it.
struct Grave {
  std::string place;
  uint32_t level = 0;
};
Grave GraveOf(const RunState& state, std::string_view name);
// Whether the run is over: somebody fell, nobody is left, no choice waits and the shop can't bring anybody. `shop`: run_shop;
// with the switch off nobody can buy, whatever coins and stock are left from before.
bool RunLost(const RunState& state, bool shop = true);
// How many more new levels until the shop is there again (run_shop_every: with `every` 2 or 3 only after every second or third
// level finished for the first time, until the next one); 0: it is there. With 1 always, also before the first level, and with
// `game`'s whole `story` done: no new level would bring it back.
uint32_t ShopOpensIn(const RunState& state, int every, std::string_view game = {}, const std::vector<std::string>& story = {});

using ModeValues = std::vector<std::pair<std::string, std::string>>;  // names of kModeSettings with their values
// `values` with the rules of the run that goes put back; without one that goes they stay as they are, as does a setting the run
// has noted nothing of (a later version's). A Nuzlocke run's way is `gems`, whatever a setting said since.
ModeValues WithRules(ModeValues values, const RunState& run);
// Notes `values` as the rules of a run that goes: all of them the first time, later only a setting it has none of. True when that
// changed something.
bool KeepRules(RunState& state, const ModeValues& values);
// The run was `before` and is `state` now. With its first progress a Nuzlocke run takes its way from `values`, whatever the
// progress was: the page could still change it after the first pack, and a fall doesn't ask for the way itself. Then KeepRules.
bool KeepRulesFrom(RunState& state, const RunState& before, const ModeValues& values);
// Whether what the mode file `text` says counts at once for a run about to have its first progress, which fixes its rules: only
// while it doesn't go and the file has the mode that is on. Another mode waits until the menu opens, as ever.
bool RulesCountNow(const RunState& state, const ModeValues& now, std::string_view text);
// Whether setting `name` is a rule of that kind of run. The mode itself isn't one, nor the seller in the hub (run_seller): he is
// another way to open the shop.
bool IsRunRule(std::string_view name, bool nuzlocke);

// The profile's game mode (game_mode.txt next to its figures, for all six games: the owner, 2026-12-22): lines
// "<setting>=<value>" with the names of the run's settings. A setting the file has goes before the game's own settings
// file. The settings it may have; other names are left alone (a newer version's).
inline constexpr std::string_view kModeSettings[] = {"run_soul_gems", "run_nuzlocke", "run_level_random", "run_level_pick",
                                                     "run_shop",      "run_redraw",   "run_team_size",
                                                     "run_no_healing", "run_nuzlocke_gems", "run_gem_random",
                                                     "run_fall_here", "run_second_chance", "run_versions_apart",
                                                     "run_items_locked", "run_seller", "run_shop_missed", "run_gem_finish",
                                                     "run_shop_every", "run_star_shards", "run_stars_more", "run_packs",
                                                     "run_gates_open"};
// The lines of `text` with a name of kModeSettings and a value, in the file's order, each name once (its last line).
std::vector<std::pair<std::string, std::string>> ParseModeFile(std::string_view text);
// `text` with `name` set to `value`: its line replaced, or added at the end. Every other line stays.
std::string SetModeLine(std::string_view text, std::string_view name, std::string_view value);

// The game modes (the owner, 2026-12-24: a limit of 2 stood in the normal game, and nobody knew why). Normal is the plain
// game. Challenge has every figure and the player's own rules, a limit of Skylanders per level (run_team_size) or "No
// healing" (run_no_healing), and no setting of its own: any of the two without a run is a challenge. In a run they are extra
// rules. For the portal menu and the launcher alike.
enum class Mode { kNormal, kChallenge, kSoulGems, kNuzlocke };
// The mode the settings say; a Nuzlocke run goes before a Soul Gem run.
Mode ModeOf(const ModeValues& values);
// Whether the elemental gates open for everyone (run_gates_open): in a run and in a Challenge, never in the normal game.
constexpr bool GatesOpenIn(bool on, bool run, int team_size, bool no_healing) {
  return on && (run || team_size > 0 || no_healing);
}
// The mode after `now` in the menu's order, round and round; `nuzlocke`: that one is offered.
Mode NextMode(Mode now, bool nuzlocke);

// `values` once the player chose mode `to`. Normal always has no limit and healing. Challenge keeps the rules it comes with,
// without any it begins with a limit of kChallengeLimit. The rules of a challenge end with it: a run chosen after it begins
// without them, or going through the modes would leave a limit behind; from one run to the other they stay. Every other
// value stays, a name that is missing is added at the end.
inline constexpr int kChallengeLimit = 3;
ModeValues ChangeMode(ModeValues values, Mode to);
// The limit `step` (1 or -1) further on, 1 to 6 and round; 0, no limit, only in a run or with no healing: a challenge
// without a rule would be the normal game.
int NextTeamSize(const ModeValues& values, int step);
// run_shop_every `step` (1 or -1) further on: 1, 2, 3 and round.
inline constexpr int kMostShopEvery = 3;
int NextShopEvery(int every, int step);
// `values` with no healing on or off. Off in a challenge without a limit: kChallengeLimit, so it stays one.
ModeValues SetNoHealing(ModeValues values, bool on);
// What a player reads whose team has its `size` Skylanders in this level, in the words of the page "Game mode". `fixed`: the
// limit is a rule of a run that goes, so nothing about changing it.
std::string TeamFullText(int size, bool german, bool fixed = false);
// A limit stored before there was a Challenge (the normal game had one then) makes the game a Challenge nobody chose. Said
// once: true while `values` are a Challenge with a limit and the mode file `text` has no line kChallengeTold, which is
// written with the message, and whenever the menu's page stores something.
inline constexpr std::string_view kChallengeTold = "challenge_told";
bool ChallengeUntold(const ModeValues& values, std::string_view text);
std::string ChallengeText(int size, bool german);

// The versions of a Skylander in a Nuzlocke run the menu lists with "only my figures" on, by their place in `owned` and
// `fallen` (as long as each other): the player's own ones. Without one that is still in the run, the first that is, or a
// Skylander out of a pack without a file of it would be in the run and nowhere to be found. Never none of them.
std::vector<bool> VersionsToList(const std::vector<bool>& owned, const std::vector<bool>& fallen);

// The page "Game mode" while it is open: a copy of the settings, so a step through the modes changes nothing yet (each
// one counted at once until 2026-12-24: with a real toy standing there, going past a run threw it off the game's portal).
// What it says is stored in one go when the page is left.
//
// The rules of a run that goes are fixed: nothing here changes them, and stepping back to its mode brings them back. A new run
// has its own: Setup makes a copy of the page for them, which counts with Start or not at all.
class ModePage {
 public:
  // The two runs as their files have them.
  explicit ModePage(ModeValues opened, RunState soul_gems = {}, RunState nuzlocke = {});

  const ModeValues& values() const { return now_; }
  Mode mode() const { return ModeOf(now_); }
  // The run of the page's mode goes.
  bool fixed() const;

  // A new run is being prepared, with the rules as they are now or with a friend's code; the run there is stays as it is.
  void Setup();
  void Setup(const ModeValues& code);
  bool setup() const { return setup_; }
  void CancelSetup();
  // The new run begins: the rules prepared are the page's. The caller starts the run over once they are stored.
  void Start();
  bool started() const { return started_; }
  bool On(std::string_view name) const;
  int Number(std::string_view name) const;

  // The next mode, always from the settings the page was opened with: once round changes nothing, a run's own limit
  // included. What was set on the page for the mode that is left goes with it.
  void StepMode(bool nuzlocke);
  void StepTeamSize() { Set("run_team_size", std::to_string(NextTeamSize(now_, 1))); }
  void StepRedraw() { Set("run_redraw", std::to_string((Number("run_redraw") + 1) % 4)); }
  void StepShopEvery() { Set("run_shop_every", std::to_string(NextShopEvery(Number("run_shop_every"), 1))); }
  void StepPacks() { Set("run_packs", std::to_string(NextPackWay(Number("run_packs"), 1, On("run_shop")))); }
  void SwitchNoHealing();
  void Switch(std::string_view name) { Set(name, On(name) ? "false" : "true"); }
  // Every setting of `values` (a friend's code for a mode without a run).
  void Take(const ModeValues& values);

  // What has to be stored: nothing, or what is another value now; with another mode all four settings that make one. While a new
  // run is prepared CancelSetup or Start comes first.
  ModeValues Changes() const;
  // On now, and off when the page was opened.
  bool TurnsOn(std::string_view name) const;
  // The mode file's text with the changes, to be written once; without a change the text as it is, to the byte. A file
  // with none of the settings gets every one, so the other games play by the same rules and not by their own settings files.
  std::string FileText(std::string_view before) const;

 private:
  void Set(std::string_view name, std::string_view value);
  bool Held(std::string_view name) const;
  // `values` with the rules of their mode's run, if it goes.
  ModeValues Kept(ModeValues values) const;

  RunState soul_gems_, nuzlocke_;
  ModeValues opened_, now_, before_;  // before_: the page's while a new run is prepared
  bool setup_ = false, started_ = false;
};

// Soul Gems by game, from the discs' level archives (2026-11-13): each game has one for each
// Skylander it brought (Giants its 16, Trap Team its 36 with the starters, Swap Force its swappers
// and cores, SuperChargers its SuperChargers, Imaginators its Senseis), Spyro's Adventure for 28 of
// its 33. `character` is a name as CharacterName gives it.
// Bash, Zap, Drobot and Boomer count as without one: they are Spyro's Adventure's only level rewards. Their gems are
// there too and free them as well (GemOrLevels).
bool HasSoulGem(std::string_view game, std::string_view character);
// Bash, Zap, Drobot and Boomer in Spyro's Adventure: freed by their Soul Gem or by a level's reward, whichever is first.
bool GemOrLevels(std::string_view game, std::string_view character);
// Everyone with a Soul Gem in `game`, those four too, in the catalog's order: a place per gem.
std::vector<std::string> GemSkylanders(std::string_view game);

// Random Soul Gems (run_gem_random, the owner 2026-12-24; off by default): a gem brings a Skylander the run's seed
// decides, not its own. The game's gem Skylanders but the starters are dealt over all its gems, so nobody comes twice and
// everybody comes; the gems left over (as many as starters with a gem) bring somebody the levels would bring, as long as
// there is one. The same seed deals the same way after a restart and on another player's own copy.
struct GemDeal {
  std::vector<std::string> of_gem;  // who is in each gem, by GemSkylanders' order; "": a left-over gem
  std::vector<std::string> spare;   // who comes when that one is in the run already, in this order
};
GemDeal DealGems(uint32_t seed, std::string_view game);
// The Soul Gem of `gem` (a name as GemSkylanders has it) is opened: the Skylander that joins, "" when nobody does (a gem
// opened before in this run, or nobody left). Changes `state`. `random` false: the gem's own Skylander, and for a run
// that never had the switch on `state` stays as it always was (no seed, no list of gems).
std::string OpenGem(RunState& state, std::string_view game, std::string_view gem, bool random, const Random& draw);
// Draws the seed of a run that has none yet; OpenGem does it too. Who is in the run by a Soul Gem already came out of
// the own one, in `game` and in every other one with a finished level.
void SeedGems(RunState& state, std::string_view game, const Random& draw);
// Who would join from each gem of the game if it were the next one opened with `random` on, by GemSkylanders' order; ""
// for a gem opened before, when nobody is left, and everywhere without a seed.
std::vector<std::string> GemJoiners(const RunState& state, std::string_view game);
// The level a Soul Gem lies in, a name as the game's finished levels have it (RunState::done); "" when it lies in none that
// is ever finished (Swap Force's two in its hub, SuperChargers' in the shop) or the level isn't known (Imaginators' others).
std::string_view GemLevel(std::string_view game, std::string_view gem);
// The Soul Gems of levels finished in this run that weren't opened: who each would bring, its own Skylander or with `random`
// the run's (GemJoiners). A Soul Gem run only.
std::vector<std::string> MissedGems(const RunState& state, std::string_view game, bool random);
// A gem found in a level this run has finished before waits for that level's next end (run_gem_finish), or jumping in and out
// again would be the cheapest way to a Skylander. True: it waits now, or did already. Nothing is lost when the level is left.
bool WaitGem(RunState& state, std::string_view game, std::string_view gem);
// `level` is finished: its gems that waited, off the list.
std::vector<std::string> TakeWaiting(RunState& state, std::string_view game, std::string_view level);

// Whether a figure is one of the run's Skylanders (a character, a Mini or a version of one), not a
// sidekick figure, vehicle, trap, item, creation crystal or one of the Nintendo-only two.
bool IsRunCharacter(const SkylanderInfo& sky);
// A sidekick figure (Spyro's Adventure's, Giants') of a character that is a Mini from Trap Team on:
// the same toy. A companion in the games with sidekicks, locked with its Mini from Trap Team on
// (SidekicksAreMinis).
bool IsMiniSidekick(const SkylanderInfo& sky);
// Any figure of a Mini's character: the sidekick figures, the Minis and their variants (Gnarly
// Barkley). The menu of a game with sidekicks shows a Trap Team Mini as a version of the sidekick.
bool IsMiniToy(const SkylanderInfo& sky);
// Whether the games of portal_menu_games (a ';' list, as the menu's companion kind reads it: any of
// them from Trap Team on) take the sidekick figures as Minis.
bool SidekicksAreMinis(std::string_view games);
// Imaginators' Soul Gems by code name (the tracker SoulGem_WeedWhacker, the movie SG_WeedWhacker.bk2):
// the Sensei's name ("Ambush"), or "" for a name that isn't one of the 16. From the game's tracker
// list: each tracker points to its Sensei's ability upgrades, those to the toy (Core of Light #71,
// 2026-12-02). Also reads run files written before the fix, which kept the code names.
std::string_view SenseiOfGemCode(std::string_view name);
// The Skylanders a first finish can bring in `game`: every character the game can use (the ones of
// this game and the games before it, the Minis from Trap Team on; no sidekick figures, vehicles,
// traps, items or creation crystals) without a Soul Gem in it and not a starter, each once, in the
// catalog's order.
std::vector<std::string> RewardCandidates(std::string_view game);
// An Imaginators creation crystal in a Soul Gem run (Core of Light #71, plotylty's idea, 2026-12-02): its
// Imaginator is free once a Sensei of its battle class is (a starter or freed by a Soul Gem), as the Senseis teach
// their classes in the game. `class_senseis`: that class's Senseis (CharacterName); `open`: the free characters'
// keys (NameKey). An empty crystal (`has_class` false: no Imaginator made on it yet) and a class without known
// Senseis are free, so a new Imaginator can always be made.
bool CrystalLocked(bool has_class, const std::vector<std::string>& class_senseis,
                   const std::unordered_set<std::string>& open);

// Each player's team in the current level, as character keys (NameKey). Counted with and without a limit, so one set in the
// middle of a level knows who was played there already.
class Teams {
 public:
  static constexpr uint32_t kPlayers = 4;

  // The level now; another level than before starts every team empty, and so does the same one entered again (`visit`:
  // dev::LevelVisits).
  void Follow(std::string_view level, uint32_t visit = 0);
  // Whether a team of `size` (0: no limit) is full for `key` joining `user`'s team: false for a key
  // already in it, in a hub and for a player number out of range.
  bool Refuses(uint32_t user, std::string_view key, size_t size) const;
  // Adds `key` to `user`'s team: true if it wasn't in it (never in a hub).
  bool Add(uint32_t user, std::string_view key);
  size_t Count(uint32_t user) const;
  // The keys of `user`'s team; empty for a player number out of range.
  std::vector<std::string> Members(uint32_t user) const { return user < kPlayers ? teams_[user] : std::vector<std::string>(); }
  const std::string& level() const { return level_; }

 private:
  bool InPlay() const;

  std::string level_;
  uint32_t visit_ = 0;
  bool followed_ = false;
  std::vector<std::string> teams_[kPlayers];
};

}  // namespace skylanders::portal::run
