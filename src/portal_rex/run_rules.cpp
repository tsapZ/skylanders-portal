#include "portal_rex/run_rules.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <random>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <rex/logging.h>

#include "dev/where.h"
#include "portal/figure_info.h"
#include "portal/run_logic.h"
#include "portal/texts.h"
#include "portal_rex/no_healing.h"
#include "portal_rex/run_files.h"
#include "portal_rex/settings_file.h"

REXCVAR_DEFINE_BOOL(run_soul_gems, false, "Portal",
                    "Soul Gem run: only the starters and the Skylanders freed in this run come into the game "
                    "(Soul Gems found, levels finished), one run for all six games (soul_gem_run.txt in the "
                    "figures folder)");
REXCVAR_DEFINE_BOOL(run_gem_random, false, "Portal",
                    "Soul Gem run: a Soul Gem brings a random Skylander instead of its own; who is in which gem is "
                    "decided once per run");
REXCVAR_DEFINE_BOOL(run_level_random, true, "Portal",
                    "Soul Gem run: a level finished for the first time frees Skylanders picked at random. Off, and "
                    "run_level_pick off too, only Soul Gems and the shop bring new ones");
REXCVAR_DEFINE_BOOL(run_level_pick, false, "Portal",
                    "Soul Gem run: after a level finished for the first time the player chooses one of three Skylanders, "
                    "or takes Light Shards instead. With run_level_random on the level's other Skylanders come at random");
REXCVAR_DEFINE_BOOL(run_shop, false, "Portal",
                    "Soul Gem run: levels give Light Shards, and the shop sells Skylanders for them; its stock changes with "
                    "every level finished for the first time");
REXCVAR_DEFINE_BOOL(run_seller, false, "Portal",
                    "Experimental: the shop of a run is a character in the hub who sells Soul Gems (so far without a shop "
                    "page)");
REXCVAR_DEFINE_BOOL(run_seller_offered, false, "Portal",
                    "The portal menu's page \"Game mode\" has a row for the seller in the hub (run_seller)");
REXCVAR_DEFINE_BOOL(run_nuzlocke, false, "Portal",
                    "Nuzlocke run: the first Skylander comes from one of three packs, a level finished for the first "
                    "time brings a new one, and one that falls is gone for the whole run, in all six games "
                    "(nuzlocke_run.txt in the figures folder). Goes before run_soul_gems");
REXCVAR_DEFINE_BOOL(run_nuzlocke_offered, true, "Portal",
                    "The Game mode row in the portal menu also goes to Nuzlocke. "
                    "run_nuzlocke works without it");
REXCVAR_DEFINE_BOOL(run_nuzlocke_gems, false, "Portal",
                    "Nuzlocke run: a Soul Gem found brings its Skylander, and finished levels only bring those without a "
                    "Soul Gem in the game. Off, new ones come with finished levels alone. A run keeps what it began with");
REXCVAR_DEFINE_BOOL(run_fall_here, false, "Portal",
                    "Nuzlocke run: a Skylander that falls is gone in this game only and still there in the other five. Off, "
                    "in all six games. Counts from the next one that falls");
REXCVAR_DEFINE_BOOL(run_second_chance, false, "Portal",
                    "Nuzlocke run: the first Skylander that falls stays in the run, once per run");
REXCVAR_DEFINE_BOOL(run_versions_apart, false, "Portal",
                    "Nuzlocke run: the versions of a Skylander (Series 2, LightCore, Legendary, ...) fall on their own. Off, "
                    "all of them are gone with the one that fell. Counts from the next one that falls");
REXCVAR_DEFINE_BOOL(run_shop_missed, true, "Portal",
                    "Soul Gem run: the shop offers the Soul Gems of finished levels that weren't found before anything else");
REXCVAR_DEFINE_BOOL(run_stars_offered, true, "Portal", "The rules with a level's stars are on the page Game mode")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(run_star_shards, true, "Portal",
                    "Soul Gem run and Nuzlocke run with the shop: each new star of a level brings 10 Light Shards, all of a "
                    "level 20 more");
REXCVAR_DEFINE_BOOL(run_stars_more, false, "Portal",
                    "Soul Gem run: all stars of a level let you choose one more Skylander. Nuzlocke run: they bring back the last "
                    "one that fell");
REXCVAR_DEFINE_INT32(run_shop_every, 1, "Portal",
                     "The shop of a run is there: 1 always, 2 or 3 only after every second or third level finished for the first "
                     "time, until the next one")
    .range(1, 3);
REXCVAR_DEFINE_INT32(run_packs, 0, "Portal",
                     "Soul Gem run and Nuzlocke run: the adventure packs are 0 open from the start, 1 in the shop (with run_shop), "
                     "2 opened one by one by every third new level, 3 open once the story is finished")
    .range(0, 3);
REXCVAR_DEFINE_BOOL(run_gem_finish, false, "Portal",
                    "A Soul Gem found in a level this run has finished before counts when that level is finished again");
REXCVAR_DEFINE_BOOL(run_gates_open, false, "Portal",
                    "Elemental gates open for every Skylander. Counts in a Soul Gem run, a Nuzlocke run and a Challenge, not in "
                    "the normal game");
REXCVAR_DEFINE_BOOL(run_items_locked, false, "Portal",
                    "Soul Gem run and Nuzlocke run: magic items, traps and creation crystals are locked at first, and every "
                    "story level finished for the first time frees some. Adventure packs, trophies, vehicles, Trap Team's "
                    "Water and Life Traps and the first crystal are always free");
REXCVAR_DEFINE_INT32(run_redraw, 1, "Portal", "Nuzlocke run: how often the three packs can be drawn again")
    .range(0, 3);
REXCVAR_DEFINE_INT32(run_team_size, 0, "Portal",
                     "In a level, each player puts on at most this many different Skylanders "
                     "(0: no limit; the hubs don't count)")
    .range(0, 6);
REXCVAR_DECLARE(std::string, portal_menu_games);

namespace skylanders::run {
namespace {

namespace logic = portal::run;
using Clock = std::chrono::steady_clock;

std::mutex g_mutex;  // the teams, the story levels and the run state below
logic::Teams g_teams;              // this level's teams
std::vector<std::string> g_story;  // this game's story levels

// The run file as last read or written, looked at again once a second at most (the cards ask
// every frame; another game may have written it before this one started).
struct RunFile {
  std::filesystem::path path;
  logic::RunState state;
  std::filesystem::file_time_type time{};
  Clock::time_point checked{};
  bool read = false;
  bool readable = true;  // false: the file is there but couldn't be opened; `state` is the last one read
  bool waited = false;   // StateForNews has waited for it in vain since it could be read last
  uint64_t generation = 0;  // goes up whenever `state` changes (the cards' cache)
  bool unsaved = false;     // `state` isn't in the file; `time` is the file's as it was then
  bool trying = false;      // TryAgain's thread runs
  portal::WriteWatch watch;
};
RunFile& g_file = *new RunFile;  // never destroyed: TryAgain's thread may still use it while the program ends

std::filesystem::file_time_type TimeOf(const std::filesystem::path& path) {
  std::error_code ec;
  const auto time = path.empty() ? std::filesystem::file_time_type{} : std::filesystem::last_write_time(path, ec);
  return ec ? std::filesystem::file_time_type{} : time;
}

// This game: the last of the portal menu's games (each game lists the ones before it and itself);
// "" when the list is empty, and then every game's starters count (run_logic.h).
std::string ThisGame() {
  const std::vector<std::string> games = logic::SplitList(REXCVAR_GET(portal_menu_games));
  return games.empty() ? std::string() : games.back();
}

// Each kind of run has its file, so starting the one leaves the other as it is.
std::filesystem::path RunFileOf(bool nuzlocke) { return ProfileFile(nuzlocke ? "nuzlocke_run.txt" : "soul_gem_run.txt"); }
std::filesystem::path RunFilePath() { return RunFileOf(Nuzlocke()); }

// The characters the menu can put on (SetPlayable), as keys.
std::unordered_set<std::string> g_playable;

// g_file's state into its file, what was there before (when it was whole) as its copy (g_mutex held).
void Store(int tries) {
  if (g_file.path.empty()) return;
  if (const auto before = ReadAll(g_file.path); before && logic::IsWholeRunText(*before)) {
    std::error_code ec;
    std::filesystem::copy_file(g_file.path, CopyOf(g_file.path), std::filesystem::copy_options::overwrite_existing, ec);
  }
  g_file.unsaved = !Replace(g_file.path, logic::FormatRunState(logic::WholeOf(g_file.state, ThisGame())), tries);
  g_file.time = TimeOf(g_file.path);
  g_file.checked = Clock::now();
  TellWriting(ProgressFile::kRun, g_file.watch.Result(!g_file.unsaved, Clock::now()));
}

// Another state counts from now on: what the file didn't take is lost (g_mutex held).
void GiveUp() {
  if (!g_file.unsaved) return;
  REXLOG_WARN("Run: {} never took the last changes, they are lost", g_file.path.filename().string());
  g_file.unsaved = false;
}

// The run file didn't take the state: again every few seconds until it does (g_mutex held).
void TryAgain() {
  if (!g_file.unsaved || g_file.trying) return;
  g_file.trying = true;
  std::thread([] {
    while (true) {
      std::this_thread::sleep_for(portal::WriteWatch::kTryAgain);
      KeepRun();
      std::lock_guard lock(g_mutex);
      if (g_file.unsaved) continue;
      g_file.trying = false;
      return;
    }
  }).detach();
}

// g_file up to date (g_mutex held).
const logic::RunState& State() {
  // Once a second at most (the cards ask in every frame): the path from the setting only then.
  const Clock::time_point now = Clock::now();
  // Each kind of run has its file: the other kind's state must not go into this one's.
  const bool same_kind = g_file.state.nuzlocke == Nuzlocke();
  if (g_file.read && same_kind && now - g_file.checked < std::chrono::seconds(1)) return g_file.state;
  g_file.checked = now;
  const std::filesystem::path path = RunFilePath();
  // The other kind of run is on now, or another folder: the last chance for what this file didn't take.
  if (g_file.unsaved && (!same_kind || path != g_file.path)) {
    if (TimeOf(g_file.path) == g_file.time) Store(3);
    GiveUp();
  }
  std::error_code ec;
  const auto time = path.empty() ? std::filesystem::file_time_type{} : std::filesystem::last_write_time(path, ec);
  if (g_file.read && same_kind && g_file.readable && path == g_file.path &&
      (ec ? std::filesystem::file_time_type{} : time) == g_file.time) {
    return g_file.state;
  }
  logic::RunState state;
  // Only "no such file" is a run not begun; any other error is a file that can't be read right now.
  if (!path.empty() && (!ec || ec != std::errc::no_such_file_or_directory)) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
      // There but not readable right now (a virus scan, another program): keep the last state and try
      // again in a second; an empty run here would be written back over the file at the next find.
      if (g_file.readable) REXLOG_WARN("Run: the run file can't be read right now, trying again");
      if (path != g_file.path || !same_kind) {  // another folder: nothing known of its run yet
        g_file.state = {};
        g_file.state.nuzlocke = Nuzlocke();
        ++g_file.generation;
      }
      g_file.path = path;
      g_file.read = true;  // the once-a-second check above applies
      g_file.readable = false;
      return g_file.state;
    }
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!logic::IsWholeRunText(text)) {
      std::optional<std::string> copy = ReadAll(CopyOf(path));
      const bool use = copy && logic::IsWholeRunText(*copy);
      REXLOG_WARN("Run: the run file is damaged, {}", use ? "its copy is used" : "and there is no whole copy of it");
      if (use) text = std::move(*copy);
    }
    state = logic::ViewOf(logic::ParseRunState(text), ThisGame());
  }
  GiveUp();  // another game wrote it since
  g_file.path = path;
  g_file.time = ec ? std::filesystem::file_time_type{} : time;
  g_file.read = true;
  g_file.readable = true;
  g_file.waited = false;
  state.nuzlocke = Nuzlocke();
  state.only = g_playable;
  g_file.state = std::move(state);
  ++g_file.generation;
  return g_file.state;
}

// State() for something told only once (a gem, a finish, a fall): a run file another program holds just now is asked for again for
// up to half a second, once; after that only looked at, as the picture stands meanwhile (g_mutex held, UI thread).
const logic::RunState& StateForNews() {
  const logic::RunState* state = &State();
  for (int i = 0; i < (g_file.waited ? 1 : 10) && !g_file.readable; ++i) {
    if (!g_file.waited) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    g_file.checked = {};
    state = &State();
  }
  g_file.waited = !g_file.readable;
  return *state;
}

bool g_untold = false;  // Untold

logic::ModeValues NowValues();  // the settings of the game mode as they are

// Writes `state` as the run file, through a temporary file (g_mutex held). Kept for the session
// even when there's no folder or the write fails; that is tried again.
void Write(const logic::RunState& state) {
  const logic::RunState before = std::exchange(g_file.state, state);
  g_file.state.nuzlocke = Nuzlocke();
  g_file.state.only = g_playable;
  // The first progress: what the run goes by from here on (KeepToRules).
  if (logic::KeepRulesFrom(g_file.state, before, NowValues())) REXLOG_INFO("Run: it goes now, its rules are fixed");
  g_file.read = true;
  g_file.readable = true;
  ++g_file.generation;
  g_file.path = RunFilePath();
  Store(g_file.unsaved ? 1 : 3);  // a file that stays busy is waited for once
  TryAgain();
}

// The rules a run that begins now goes by; before every change that can begin one (g_mutex held).
void ChooseWay(logic::RunState& state) { logic::ChooseWay(state, REXCVAR_GET(run_nuzlocke_gems)); }

// The rules' random numbers.
logic::Random Draw() {
  return [] {
    static std::random_device device;  // g_mutex held by every caller
    return uint32_t(device());
  };
}

uint32_t NewLuck() {
  const logic::Random draw = Draw();
  uint32_t luck = 0;
  while (luck == 0) luck = draw();
  return luck;
}

// The draws for `what` in this run, by its luck; a run that hasn't begun gets one here.
logic::Random Luck(logic::RunState& state, const std::string& what) {
  if (state.luck == 0 && state.seed == 0 && !logic::RunBegun(state)) state.luck = NewLuck();
  return state.luck ? logic::LuckOf(state.luck, what) : Draw();
}

// The shop's stock and the choices are for as long as no other level is finished and nothing is chosen.
std::string Now(const logic::RunState& state, const std::string& game) {
  return "/" + game + "/" + std::to_string(logic::SplitList(state.done).size()) + "/" + std::to_string(state.picks);
}

// One answer of the player's to the run file (takes g_mutex): false, and nothing written, when `change` refuses it.
template <typename F>
bool Change(F&& change, std::string_view what, std::string_view skylander) {
  if (!Active()) return false;
  std::lock_guard lock(g_mutex);
  logic::RunState state = StateForNews();
  if (!g_file.readable) {
    REXLOG_WARN("Run: not saved, the run file can't be read right now");
    return false;
  }
  if (!change(state)) return false;
  Write(state);
  REXLOG_INFO("Run: {}{}{}, {} coins, {} to choose", skylander, skylander.empty() ? "" : " ", what, state.coins, state.picks);
  return true;
}

// The cards ask for every figure in every frame: each figure's character key once (empty for one
// the run doesn't lock), and the keys the run lets on (starters, freed) again only when the run's
// list or portal_menu_games changed.
struct Cache {
  std::unordered_map<const portal::SkylanderInfo*, std::string> key_of;
  std::unordered_map<const portal::SkylanderInfo*, bool> mini_of;  // IsMiniToy, once per figure
  uint64_t generation = 0;
  std::string games;
  bool built = false;
  std::unordered_set<std::string> open_keys;
  Clock::time_point games_checked{};  // portal_menu_games looked at (once a second)
  bool sidekicks_are_minis = false;     // this game takes the sidekick figures as Minis (Trap Team on)
};
Cache g_cache;  // UI thread

// The figure a run judges: an unreleased one by the released Skylander of its toy id, whose character
// it plays as (Core of Light #71, 2026-12-06: VVind-Up, a variant on Wind-Up's toy, gave Wind-Up
// before his Soul Gem; unreleased figures had no run key, so they were never locked). One without a
// released twin (Giants' Debug Minion) stays as it is.
const portal::SkylanderInfo& RunFigure(const portal::SkylanderInfo& sky) {
  if (sky.category != "Unreleased") return sky;
  const portal::SkylanderInfo* twin = portal::ReleasedTwin(sky);
  return twin ? *twin : sky;
}

const std::string& KeyOf(const portal::SkylanderInfo& sky) {
  auto it = g_cache.key_of.find(&sky);
  if (it == g_cache.key_of.end()) {
    const std::string_view character = portal::CharacterName(sky);
    const bool run = logic::IsRunCharacter(sky) || logic::IsMiniSidekick(sky);
    it = g_cache.key_of.emplace(&sky, run ? logic::NameKey(character) : std::string()).first;
  }
  return it->second;
}

// The life of a run's figure (logic::LifeOf goes through the catalog for a recolour). g_mutex held.
const std::string& LifeOf(const portal::SkylanderInfo& sky) {
  static std::unordered_map<const portal::SkylanderInfo*, std::string> lives;
  auto it = lives.find(&sky);
  if (it == lives.end()) it = lives.emplace(&sky, logic::LifeOf(sky)).first;
  return it->second;
}

// Whether this version fell on its own (run_versions_apart, also when it was switched off since). g_mutex held.
bool LifeFell(const logic::RunState& state, const portal::SkylanderInfo& sky) {
  return !state.versions.empty() && logic::VersionFell(state, ThisGame(), LifeOf(sky));
}

// g_mutex held.
void RefreshOpen() {
  const logic::RunState& state = State();
  // The games' list once a second (a string copy per card per frame otherwise).
  const Clock::time_point now = Clock::now();
  if (g_cache.built && g_file.generation == g_cache.generation && now - g_cache.games_checked < std::chrono::seconds(1)) {
    return;
  }
  g_cache.games_checked = now;
  std::string games = REXCVAR_GET(portal_menu_games);
  if (g_cache.built && g_file.generation == g_cache.generation && games == g_cache.games) return;
  const std::string& open = state.open;
  g_cache.open_keys.clear();
  if (!state.nuzlocke) {
    for (const std::string_view name : logic::StartersOf(ThisGame())) g_cache.open_keys.insert(logic::NameKey(name));
  }
  // A run file from before the fix keeps Imaginators' gem code names ("WeedWhacker" for Ambush).
  for (const std::string& name : logic::SplitList(open)) {
    const std::string_view sensei = logic::SenseiOfGemCode(name);
    g_cache.open_keys.insert(logic::NameKey(sensei.empty() ? std::string_view(name) : sensei));
  }
  g_cache.sidekicks_are_minis = logic::SidekicksAreMinis(games);
  g_cache.generation = g_file.generation;
  g_cache.games = std::move(games);
  g_cache.built = true;
}

// The items, traps and crystals the menu can put on (SetExtras): their names on the cards, and as keys. g_mutex.
std::unordered_map<std::string, std::string> g_extra_names;
std::unordered_set<std::string> g_extras;

std::string ExtraName(const std::string& extra, bool german) {
  const auto it = g_extra_names.find(extra);
  return it != g_extra_names.end() ? it->second : logic::ExtraName(extra, german);
}

// Which ones are locked now, worked out again only when the run or the game changed: every card asks in every frame.
// g_mutex held, UI thread.
bool ExtraIsLocked(std::string_view extra) {
  static std::vector<std::string_view> locked;  // ExtraOrder's own texts
  static std::string games;
  static uint64_t generation = 0;
  static size_t story = 0;  // the game tells its levels when it has read them, maybe later than the first card asks
  static bool built = false;
  RefreshOpen();
  if (!built || generation != g_file.generation || games != g_cache.games || story != g_story.size()) {
    const std::string game = ThisGame();
    logic::RunState state = g_file.state;
    // The switch came on in the middle of the run.
    if (g_file.readable && logic::CatchUpExtras(state, game, g_story, g_extras)) {
      Write(state);
      REXLOG_INFO("Run: items, traps and crystals for the levels finished before: {} free", logic::SplitList(state.extras).size());
    }
    locked.clear();
    for (const std::string_view name : logic::ExtraOrder(game)) {
      if (logic::ExtraLocked(g_file.state, game, name)) locked.push_back(name);
    }
    generation = g_file.generation;
    games = g_cache.games;
    story = g_story.size();
    built = true;
  }
  return std::find(locked.begin(), locked.end(), extra) != locked.end();
}

bool CharacterLocked(const portal::SkylanderInfo& figure);  // Locked without ExtraLocked

// SetCrystalClassProvider (any thread), and per class number its Senseis' names and its name once
// the provider knew them (the game's class table doesn't change while it runs; UI thread).
std::mutex g_crystal_mutex;
CrystalClassProvider g_crystal_provider;
struct KnownClass {
  std::vector<std::string> senseis;  // CharacterName
  std::string name_en;
  std::string name_de;
};
std::unordered_map<uint8_t, KnownClass> g_crystal_classes;

// The class of a creation crystal whose Imaginator is locked in this run, else null. UI thread.
const KnownClass* LockedCrystalClass(const portal::SkylanderInfo& sky, const portal::FigureStats* stats) {
  if (!Active() || !stats || !stats->battle_class || sky.category != "Creation Crystals") {
    return nullptr;
  }
  const uint8_t number = *stats->battle_class;
  auto known = g_crystal_classes.find(number);
  if (known == g_crystal_classes.end()) {
    CrystalClassProvider provider;
    {
      std::lock_guard lock(g_crystal_mutex);
      provider = g_crystal_provider;
    }
    if (!provider) return nullptr;
    std::optional<CrystalClass> found = provider(number);
    // Nothing yet (the game's files still loading, or a number no class has): free, asked again.
    if (!found || found->senseis.empty()) return nullptr;
    KnownClass entry{{}, std::move(found->name_en), std::move(found->name_de)};
    for (const uint16_t id : found->senseis) {
      if (const portal::SkylanderInfo* sensei = portal::FindSkylander(id, 0)) {
        entry.senseis.emplace_back(portal::CharacterName(*sensei));
      }
    }
    known = g_crystal_classes.emplace(number, std::move(entry)).first;
  }
  std::lock_guard lock(g_mutex);
  RefreshOpen();
  return logic::CrystalLocked(true, known->second.senseis, g_cache.open_keys) ? &known->second : nullptr;
}

}  // namespace

void SetStoryLevels(std::vector<std::string> levels) {
  std::lock_guard lock(g_mutex);
  g_story = std::move(levels);
}

bool Nuzlocke() { return REXCVAR_GET(run_nuzlocke); }
bool Active() { return Nuzlocke() || REXCVAR_GET(run_soul_gems); }
bool AnyRule() { return Active() || REXCVAR_GET(run_team_size) > 0; }

static std::atomic<bool> g_gates_offered{false};
void OfferOpenGates() { g_gates_offered = true; }
bool OpenGatesOffered() { return g_gates_offered; }
bool GatesOpen() {
  return logic::GatesOpenIn(REXCVAR_GET(run_gates_open), Active(), REXCVAR_GET(run_team_size), REXCVAR_GET(run_no_healing));
}

bool InThisGame(const portal::SkylanderInfo& sky) {
  static std::string known;  // whose characters `keys` has
  static std::unordered_set<std::string> keys;
  if (const std::string game = ThisGame(); game != known) {
    known = game;
    keys.clear();
    for (const std::string& name : logic::NuzlockeCandidates(game)) keys.insert(logic::NameKey(name));
  }
  return keys.empty() || keys.contains(logic::NameKey(portal::CharacterName(RunFigure(sky))));
}

namespace {
// The mode file as FollowMode saw it last. UI thread.
std::filesystem::path g_mode_path;
std::string g_mode_text;

void TakeModeFile() {
  const std::filesystem::path path = ProfileFile("game_mode.txt");
  if (path.empty()) return;
  const std::string text = ReadAll(path).value_or(std::string());
  // Only what changed since the last look: a setting changed in the F4 settings stays until the file says otherwise.
  if (path == g_mode_path && text == g_mode_text) return;
  g_mode_path = path;
  g_mode_text = text;
  for (const auto& [name, value] : logic::ParseModeFile(text)) {
    if (rex::cvar::GetFlagByName(name) != value) StoreSetting({}, name, value);
  }
  std::lock_guard lock(g_mutex);
  g_file.checked = {};  // the other kind of run has another file
}

// The run that is on goes: its own rules count, whatever the settings say by now (an older Core of Light or game changed them, a
// settings file by hand, or the mode was another one meanwhile, which takes a limit away). A run from before the rules were in its
// file gets them noted as they are: it goes on as it was.
void KeepToRules() {
  if (!Active()) return;
  const logic::ModeValues now = NowValues();
  logic::ModeValues wanted;
  {
    std::lock_guard lock(g_mutex);
    g_file.checked = {};
    logic::RunState state = State();
    if (!g_file.readable || !logic::RunGoes(state)) return;
    if (logic::KeepRules(state, now)) Write(state);
    wanted = logic::WithRules(now, state);
  }
  if (wanted == now) return;
  const std::filesystem::path path = ProfileFile("game_mode.txt");
  const std::optional<std::string> before = path.empty() ? std::nullopt : ReadAll(path);
  std::string text = before.value_or(std::string());
  for (const auto& [name, value] : wanted) {
    const std::string was = rex::cvar::GetFlagByName(name);
    if (was == value) continue;
    REXLOG_INFO("Run: {} is {} again, not {}: a rule of the run that goes", name, value, was);
    StoreSetting({}, name, value);
    text = logic::SetModeLine(text, name, value);
  }
  // Without the file each game goes by its own settings, and the run's rules by the run's file.
  if (before && text != *before && Replace(path, text)) {
    g_mode_path = path;
    g_mode_text = text;
  }
}
}  // namespace

void FollowMode() {
  TakeModeFile();
  KeepToRules();
}

namespace {

// Before a gem, a finished level or a fall counts. With two games open the other one may have started a new run with other rules
// (or Core of Light changed them) since this menu was open last: this game's old settings would count for it, and with its first
// progress they became the new run's for good. UI thread.
void RulesBeforeProgress() {
  if (!Active()) return;
  bool take = false;
  if (const std::filesystem::path path = ProfileFile("game_mode.txt"); !path.empty()) {
    const std::optional<std::string> text = ReadAll(path);
    std::lock_guard lock(g_mutex);
    g_file.checked = {};
    const logic::RunState& state = State();
    take = text && g_file.readable && logic::RulesCountNow(state, NowValues(), *text);
  }
  if (take) TakeModeFile();  // only what changed since the last look
  KeepToRules();             // a run that goes: the rules in its file, which the other game may have fixed
}

std::mutex g_page_mutex;  // g_page: the menu's thread changes it, a game that closes may store it from another
std::optional<logic::ModePage> g_page;

logic::ModeValues NowValues() {
  logic::ModeValues values;
  for (const std::string_view name : logic::kModeSettings) values.emplace_back(name, rex::cvar::GetFlagByName(name));
  return values;
}

// game_mode.txt with the page's changes: one write, and none when it says so already. g_page_mutex held.
bool WriteModePage(const logic::ModePage& page) {
  const std::filesystem::path path = ProfileFile("game_mode.txt");
  if (path.empty()) return false;
  std::error_code ec;
  const std::optional<std::string> before = ReadAll(path);
  if (!before && std::filesystem::exists(path, ec)) {
    REXLOG_WARN("Run: the game mode can't be read right now, not stored");
    return false;
  }
  const std::string text = page.FileText(before.value_or(std::string()));
  if (text == before.value_or(std::string())) return true;
  return Replace(path, logic::SetModeLine(text, logic::kChallengeTold, "true"));  // whoever chose here knows the page
}

}  // namespace

logic::Mode CurrentMode() { return logic::ModeOf(NowValues()); }

std::string TellChallenge(bool german) {
  std::lock_guard page_lock(g_page_mutex);
  const std::filesystem::path path = ProfileFile("game_mode.txt");
  if (path.empty()) return {};
  std::error_code ec;
  const std::optional<std::string> before = ReadAll(path);
  if (!before && std::filesystem::exists(path, ec)) return {};  // not readable right now: at the next start
  const std::string text = before.value_or(std::string());
  if (!logic::ChallengeUntold(NowValues(), text)) return {};
  const std::string told = logic::SetModeLine(text, logic::kChallengeTold, "true");
  if (!Replace(path, told)) return {};  // or it would say it at every start
  if (path == g_mode_path && text == g_mode_text) g_mode_text = told;  // nothing in it for FollowMode
  REXLOG_INFO("Run: a limit of {} from before makes this a Challenge, the player is told once", REXCVAR_GET(run_team_size));
  return logic::ChallengeText(REXCVAR_GET(run_team_size), german);
}

namespace {
logic::RunState RunOf(bool nuzlocke);
}

void OpenModePage() {
  logic::RunState soul_gems = RunOf(false), nuzlocke = RunOf(true);
  std::lock_guard page_lock(g_page_mutex);
  g_page.emplace(NowValues(), std::move(soul_gems), std::move(nuzlocke));
}

const logic::ModePage* Page() { return g_page ? &*g_page : nullptr; }

void EditModePage(const std::function<void(logic::ModePage&)>& edit) {
  std::lock_guard page_lock(g_page_mutex);
  if (g_page) edit(*g_page);
}

PageStored CloseModePage() {
  std::lock_guard page_lock(g_page_mutex);
  if (!g_page) return PageStored::kUnchanged;
  logic::ModePage page = *std::exchange(g_page, std::nullopt);
  page.CancelSetup();  // a new run that wasn't started
  const logic::ModeValues changes = page.Changes();
  if (changes.empty()) return PageStored::kUnchanged;
  // Turned on: everybody starts healthy, whatever an earlier time with it left in the file. Not when it only comes back with a
  // run that waited, or a look at another mode would heal everybody.
  if (page.TurnsOn("run_no_healing") && !page.fixed()) HealthStartOver();
  for (const auto& [name, value] : changes) {
    if (rex::cvar::GetFlagByName(name) != value) StoreSetting({}, name, value);
  }
  const bool kept = WriteModePage(page);
  if (kept) TakeModeFile();  // as it is now, with what another program changed in it meanwhile
  {
    std::lock_guard lock(g_mutex);
    g_file.checked = {};  // the other kind of run has another file
  }
  if (!page.started()) KeepToRules();  // else NewRun comes now, and the rules are the new run's
  return kept ? PageStored::kKept : PageStored::kNotKept;
}

void KeepModePage() {
  std::lock_guard page_lock(g_page_mutex);
  if (!g_page) return;
  logic::ModePage page = *g_page;
  page.CancelSetup();
  if (page.Changes().empty()) return;
  if (page.TurnsOn("run_no_healing") && !page.fixed()) HealthStartOver();
  if (WriteModePage(page)) REXLOG_INFO("Run: the game mode chosen on the open page is stored");
}

void KeepRun() {
  std::lock_guard lock(g_mutex);
  if (!g_file.unsaved) return;
  if (TimeOf(g_file.path) == g_file.time) return Store(1);
  GiveUp();  // another game wrote it since: its run is the newer one, State() reads it
}

namespace {

// The run of the kind that isn't on, for the page before it is closed: from its file, looked at once a second.
logic::RunState WaitingRun(bool nuzlocke) {
  struct Seen {
    std::filesystem::path path;
    Clock::time_point checked{};
    logic::RunState state;
  };
  static Seen seen;  // UI thread
  const Clock::time_point now = Clock::now();
  if (seen.state.nuzlocke == nuzlocke && seen.checked != Clock::time_point{} && now - seen.checked < std::chrono::seconds(1)) {
    return seen.state;
  }
  seen.checked = now;
  const std::filesystem::path path = RunFileOf(nuzlocke);
  std::optional<std::string> text = path.empty() ? std::nullopt : ReadAll(path);
  if (text && !logic::IsWholeRunText(*text)) {
    if (std::optional<std::string> copy = ReadAll(CopyOf(path)); copy && logic::IsWholeRunText(*copy)) text = std::move(copy);
  }
  seen.state = logic::ViewOf(logic::ParseRunState(text.value_or(std::string())), ThisGame());
  seen.state.nuzlocke = nuzlocke;
  return seen.state;
}

// The run of that kind, whether its mode is on or not.
logic::RunState RunOf(bool nuzlocke) {
  if (!Active() || Nuzlocke() != nuzlocke) return WaitingRun(nuzlocke);
  std::lock_guard lock(g_mutex);
  return State();
}

}  // namespace

run_way_text::PageState CurrentPageState() {
  run_way_text::PageState out;
  out.values = g_page ? g_page->values() : NowValues();
  out.game = ThisGame();
  if (g_page && g_page->setup()) {
    out.stage = run_way_text::Stage::kSetup;
    return out;  // the new run has no numbers yet
  }
  const logic::Mode mode = logic::ModeOf(out.values);
  if (mode != logic::Mode::kSoulGems && mode != logic::Mode::kNuzlocke) return out;
  out.run = run_way_text::NumbersOf(RunOf(mode == logic::Mode::kNuzlocke), out.game, out.values);
  if (g_page ? g_page->fixed() : out.run.goes) out.stage = run_way_text::Stage::kFixed;
  return out;
}

void SetPlayable(const std::vector<std::string>& characters) {
  std::unordered_set<std::string> keys;
  for (const std::string& name : characters) keys.insert(logic::NameKey(name));
  std::lock_guard lock(g_mutex);
  if (keys == g_playable) return;
  g_playable = std::move(keys);
  g_file.state.only = g_playable;
}

void SetExtras(const std::vector<std::pair<std::string, std::string>>& names) {
  std::lock_guard lock(g_mutex);
  g_extra_names.clear();
  g_extras.clear();
  for (const auto& [extra, name] : names) {
    g_extra_names.emplace(extra, name);
    g_extras.insert(logic::NameKey(extra));
  }
}

bool Fallen(const portal::SkylanderInfo& figure) {
  if (!Nuzlocke()) return false;
  const portal::SkylanderInfo& sky = RunFigure(figure);
  std::lock_guard lock(g_mutex);
  const logic::RunState& state = State();
  return (!state.fallen.empty() && logic::ListHas(state.fallen, portal::CharacterName(sky))) || LifeFell(state, sky);
}

std::string FallName(const portal::SkylanderInfo& figure) {
  const portal::SkylanderInfo& sky = RunFigure(figure);
  if (!REXCVAR_GET(run_versions_apart)) return std::string(portal::CharacterName(sky));
  std::lock_guard lock(g_mutex);
  return LifeOf(sky);
}

bool FallenHere(const portal::SkylanderInfo& figure) {
  if (!Nuzlocke()) return false;
  const portal::SkylanderInfo& sky = RunFigure(figure);
  std::lock_guard lock(g_mutex);
  const logic::RunState& state = State();
  const std::string_view name = portal::CharacterName(sky);
  // The version first: with the last of them the character is gone in this game only, whatever the version is.
  if (LifeFell(state, sky)) return logic::VersionFellHere(state, ThisGame(), LifeOf(sky));
  return !state.away.empty() && logic::ListHas(state.fallen, name) &&
         logic::ListHas(logic::WholeOf(state, ThisGame()).open, name);
}

logic::Grave GraveOf(const portal::SkylanderInfo& figure) {
  if (!Nuzlocke()) return {};
  const portal::SkylanderInfo& sky = RunFigure(figure);
  std::lock_guard lock(g_mutex);
  const logic::RunState& state = State();
  return logic::GraveOf(state, LifeFell(state, sky) ? std::string_view(LifeOf(sky)) : portal::CharacterName(sky));
}

// A trap or a crystal that is locked is shown so: it isn't somebody who could be in the run.
bool Hidden(const portal::SkylanderInfo& sky) { return Nuzlocke() && CharacterLocked(sky) && !Fallen(sky); }

namespace {

logic::PackWay PackRule() { return logic::PackWayOf(REXCVAR_GET(run_packs), REXCVAR_GET(run_shop)); }

bool PackIsLocked(const portal::SkylanderInfo& sky) {
  if (PackRule() == logic::PackWay::kOpen) return false;
  const std::string_view pack = logic::PackOf(sky);
  if (pack.empty()) return false;
  std::lock_guard lock(g_mutex);
  return logic::PackLocked(State(), ThisGame(), pack, PackRule(), g_story);
}

}  // namespace

bool ExtraLocked(const portal::SkylanderInfo& sky) {
  if (!Active()) return false;
  if (PackIsLocked(sky)) return true;
  if (!REXCVAR_GET(run_items_locked)) return false;
  const std::string_view extra = logic::ExtraOf(sky);
  if (extra.empty()) return false;
  std::lock_guard lock(g_mutex);
  return ExtraIsLocked(extra);
}

static std::string PacksNow(const logic::RunState& state, uint32_t user) {
  return "packs/" + std::to_string(user) + "/" + std::to_string(state.redrawn);
}

std::vector<std::string> Packs(uint32_t user) {
  if (!Nuzlocke()) return {};
  const std::string game = ThisGame();
  std::lock_guard lock(g_mutex);
  logic::RunState state = State();
  if (game.empty() || !g_file.readable) return {};
  const std::string before = state.packs;
  if (!logic::DealPacks(state, game, user, Luck(state, PacksNow(state, user)))) return {};
  if (state.packs != before) Write(state);  // kept, so leaving the game doesn't deal new ones
  return logic::SplitList(state.packs);
}

std::string OpenPack(uint32_t user, size_t index) {
  std::string name;
  Change([&](logic::RunState& state) {
    ChooseWay(state);
    return !(name = logic::OpenPack(state, user, index)).empty();
  }, "a pack opened", {});
  if (!name.empty()) REXLOG_INFO("Run: {} came out of the pack", name);
  return name;
}

uint32_t RedrawsLeft() {
  std::lock_guard lock(g_mutex);
  const uint32_t used = State().redrawn, allowed = uint32_t(std::max(REXCVAR_GET(run_redraw), 0));
  return allowed > used ? allowed - used : 0;
}

bool RedrawPacks(uint32_t user) {
  const std::string game = ThisGame();
  return Change([&](logic::RunState& state) {
    return logic::RedrawPacks(state, game, user, uint32_t(std::max(REXCVAR_GET(run_redraw), 0)),
                              Luck(state, PacksNow(state, user) + "/again"));
  }, "three new packs", {});
}

FellHow Fell(const portal::SkylanderInfo& figure, std::string_view place, uint32_t level) {
  if (!Nuzlocke() || !InPlay() || logic::IsVersusLevel(dev::CurrentLevel())) return FellHow::kNot;
  const portal::SkylanderInfo& sky = RunFigure(figure);
  if (KeyOf(sky).empty()) return FellHow::kNot;
  RulesBeforeProgress();
  const std::string_view name = portal::CharacterName(sky);
  const std::string game = ThisGame();
  std::string life;
  {
    std::lock_guard lock(g_mutex);
    if (LifeFell(State(), sky)) return FellHow::kNot;  // one that fell before costs no second chance
    if (REXCVAR_GET(run_versions_apart) && !game.empty()) life = LifeOf(sky);
  }
  if (REXCVAR_GET(run_second_chance) &&
      Change([&](logic::RunState& state) { return logic::TakeSecondChance(state, name); }, "fell and stays, the second chance", name)) {
    return FellHow::kSaved;
  }
  const std::string here = REXCVAR_GET(run_fall_here) ? game : std::string();
  if (!Change([&](logic::RunState& state) {
        return life.empty() ? logic::Fall(state, name, place, level, here)
                            : logic::FallVersion(state, game, name, life, place, level, !here.empty());
      }, here.empty() ? "fell and is out of the run" : "fell and is out in this game", life.empty() ? name : std::string_view(life))) {
    return FellHow::kNot;
  }
  return here.empty() ? FellHow::kGone : FellHow::kGoneHere;
}

std::vector<std::string> TeamMembers(uint32_t user) {
  std::lock_guard lock(g_mutex);
  g_teams.Follow(dev::CurrentLevel(), dev::LevelVisits());
  return g_teams.Members(user);
}

bool NobodyPlaysHere() {
  if (!Nuzlocke()) return false;
  static uint64_t generation = UINT64_MAX;  // UI thread; the list is empty and asks in every frame
  static bool nobody = false;
  const std::string game = ThisGame();
  std::lock_guard lock(g_mutex);
  const logic::RunState& state = State();
  static size_t playable = 0;  // SetPlayable may come after the first look
  if (generation == g_file.generation && playable == state.only.size()) return nobody;
  generation = g_file.generation;
  playable = state.only.size();
  const std::vector<std::string> here = logic::NuzlockeCandidates(game, state.only), alive = logic::SplitList(state.open);
  nobody = !alive.empty() && std::ranges::none_of(here, [&](const std::string& name) { return logic::ListHas(state.open, name); });
  return nobody;
}

Standing CurrentStanding() {
  Standing out;
  if (!Nuzlocke()) return out;
  std::lock_guard lock(g_mutex);
  const logic::RunState& state = State();
  out.alive = logic::SplitList(state.open);
  out.fallen = logic::SplitList(state.fallen);
  if (!state.versions.empty()) {
    for (std::string& life : logic::FallenVersions(state, ThisGame())) out.fallen.push_back(std::move(life));
  }
  out.levels = logic::SplitList(state.done).size();
  out.lost = logic::RunLost(state, REXCVAR_GET(run_shop) &&
                                       logic::ShopOpensIn(state, REXCVAR_GET(run_shop_every), ThisGame(), g_story) == 0);
  out.lost_here = out.lost && !logic::WholeOf(state, ThisGame()).open.empty();
  out.begun = logic::RunBegun(state);
  out.gems = state.gems;
  return out;
}

namespace {

bool CharacterLocked(const portal::SkylanderInfo& figure) {
  if (!Active()) return false;
  const portal::SkylanderInfo& sky = RunFigure(figure);
  const std::string& key = KeyOf(sky);
  if (key.empty()) return false;
  std::lock_guard lock(g_mutex);
  RefreshOpen();
  // A Mini's toy (a sidekick figure, a Mini, a variant of one) is a companion in the games with
  // sidekicks, free like the traps and vehicles.
  if (!g_cache.sidekicks_are_minis) {
    auto mini = g_cache.mini_of.find(&sky);
    if (mini == g_cache.mini_of.end()) mini = g_cache.mini_of.emplace(&sky, logic::IsMiniToy(sky)).first;
    if (mini->second) return false;
  }
  return !g_cache.open_keys.contains(key) || (Nuzlocke() && LifeFell(State(), sky));
}

}  // namespace

bool Locked(const portal::SkylanderInfo& sky) { return ExtraLocked(sky) || CharacterLocked(sky); }

bool LockedMessage(const portal::SkylanderInfo& sky, bool german, std::string& why) {
  if (ExtraLocked(sky)) {
    std::lock_guard lock(g_mutex);
    if (const std::string pack(logic::PackOf(sky)); !pack.empty()) {
      why = run_way_text::PackLockedText(pack, PackRule(), logic::PackOpensIn(State(), ThisGame(), pack), german);
      return true;
    }
    const std::string extra = ExtraName(std::string(logic::ExtraOf(sky)), german);
    why = german ? fmt::format("{} ist noch gesperrt: Schaff neue Level.", extra)
                 : texts::Fill(texts::T("{} is still locked: finish new levels."), {extra});
    return true;
  }
  if (!CharacterLocked(sky)) return false;
  std::string name(portal::CharacterName(RunFigure(sky)));
  if (Nuzlocke()) {
    bool fell = false, begun = true;
    {
      std::lock_guard lock(g_mutex);
      begun = logic::RunBegun(State());
      const portal::SkylanderInfo& figure = RunFigure(sky);
      if (LifeFell(State(), figure)) {
        fell = true;
        name = LifeOf(figure);
      } else {
        fell = logic::ListHas(State().fallen, name);
      }
    }
    if (fell) {
      why = german ? fmt::format("{} ist in diesem Durchlauf gefallen.", name)
                   : texts::Fill(texts::T("{} fell in this run."), {name});
    } else if (!begun) {
      why = run_way_text::kChooseFirst.In(german);
    } else {
      why = run_way_text::With(run_way_text::kNotInRun, german, {name});
    }
    return true;
  }
  // What brings this one: a Skylander with a Soul Gem in this game by it, the others by levels, four in Spyro's Adventure by
  // either. The choice after a level and the shop have somebody with a Soul Gem too (run_logic.cpp DealChoice).
  std::string game;
  {
    std::lock_guard lock(g_mutex);
    game = ThisGame();
  }
  const bool gem = logic::HasSoulGem(game, name), pick = REXCVAR_GET(run_level_pick);
  run_way_text::LockedWays ways;
  ways.game = game;
  ways.gem = gem || logic::GemOrLevels(game, name);
  ways.random_gem = gem && GemsAreRandom();
  ways.levels = pick || (!gem && REXCVAR_GET(run_level_random));
  ways.shop = REXCVAR_GET(run_shop);
  why = run_way_text::LockedText(name, ways, german);
  return true;
}

void SetCrystalClassProvider(CrystalClassProvider provider) {
  std::lock_guard lock(g_crystal_mutex);
  g_crystal_provider = std::move(provider);
}

bool CrystalLocked(const portal::SkylanderInfo& sky, const portal::FigureStats* stats) {
  return ExtraLocked(sky) || LockedCrystalClass(sky, stats) != nullptr;
}

bool CrystalLockedMessage(const portal::SkylanderInfo& sky, const portal::FigureStats* stats, bool german,
                          std::string& why) {
  if (ExtraLocked(sky)) return LockedMessage(sky, german, why);
  const KnownClass* c = LockedCrystalClass(sky, stats);
  if (!c) return false;
  // A Sensei comes free by its Soul Gem or, without one in this game, with a first level finish.
  why = german ? fmt::format("Dieser Imaginator ist noch gesperrt: Schalte zuerst einen {}-Sensei frei.", c->name_de)
               : texts::Fill(texts::T("This Imaginator is still locked: unlock a {} Sensei first."), {texts::T(c->name_en, c->name_de)});
  return true;
}

bool InPlay() { return !logic::IsHubLevel(dev::CurrentLevel()); }

bool KeepsTiredOut() { return REXCVAR_GET(run_team_size) > 0 || Active(); }

bool TeamRefuses(uint32_t user, const portal::SkylanderInfo& lead, bool german, std::string& why) {
  const int32_t size = REXCVAR_GET(run_team_size);
  if (size <= 0) return false;
  const std::string key = logic::NameKey(portal::CharacterName(lead));
  std::lock_guard lock(g_mutex);
  g_teams.Follow(dev::CurrentLevel(), dev::LevelVisits());
  if (!g_teams.Refuses(user, key, size_t(size))) return false;
  why = logic::TeamFullText(size, german, Active() && logic::RunGoes(State()));
  return true;
}

void Placed(uint32_t user, const portal::SkylanderInfo& lead) {
  const int32_t size = REXCVAR_GET(run_team_size);
  const std::string key = logic::NameKey(portal::CharacterName(lead));
  std::lock_guard lock(g_mutex);
  g_teams.Follow(dev::CurrentLevel(), dev::LevelVisits());
  if (g_teams.Add(user, key) && size > 0) {
    REXLOG_INFO("Run: player {}'s team in {}: {} of {}", user + 1, g_teams.level(), g_teams.Count(user), size);
  }
  const std::string_view crystal = logic::ExtraOf(lead);
  if (crystal.empty() || !Active() || !REXCVAR_GET(run_items_locked)) return;
  logic::RunState state = State();
  const std::string game = ThisGame();
  // The levels finished before the switch came on first: a list with only the crystal would look as if they had counted.
  logic::CatchUpExtras(state, game, g_story, g_extras);
  if (g_file.readable && logic::FirstCrystal(state, game, crystal)) {
    Write(state);
    REXLOG_INFO("Run: {} is the run's first crystal", crystal);
  }
}

bool GemsAreRandom() { return !Nuzlocke() && REXCVAR_GET(run_soul_gems) && REXCVAR_GET(run_gem_random); }

std::vector<GemContent> GemContents(uint64_t& generation, uint32_t& seed) {
  std::vector<GemContent> out;
  if (!GemsAreRandom()) return out;
  const std::string game = ThisGame();
  std::lock_guard lock(g_mutex);
  const logic::RunState& now = State();
  if (game.empty() || !g_file.readable) return out;
  if (now.seed == 0) {
    logic::RunState state = now;
    logic::SeedGems(state, game, Luck(state, "gems"));
    Write(state);
    REXLOG_INFO("Run: who is in which Soul Gem is drawn");
  } else if (generation == g_file.generation) {
    return out;
  }
  generation = g_file.generation;
  seed = g_file.state.seed;
  const std::vector<std::string> gems = logic::GemSkylanders(game);
  std::vector<std::string> joins = logic::GemJoiners(g_file.state, game);
  for (size_t i = 0; i < gems.size(); ++i) {
    out.push_back({gems[i], std::move(joins[i]), logic::ListHas(g_file.state.gems_opened, logic::LevelKey(game, gems[i]))});
  }
  return out;
}

namespace {
using RunClock = std::chrono::steady_clock;
bool g_gem_waits = false;  // GemWaits
// The level LevelFinished had last, and when: some games tell of a gem in the save that is written at the level's end.
std::string g_level_ended;
RunClock::time_point g_level_ended_at{};

// Who a gem brings into `state`; "" when nobody.
std::string OpenInto(logic::RunState& state, std::string_view game, std::string_view gem) {
  if (!state.nuzlocke) return logic::OpenGem(state, game, gem, GemsAreRandom(), Luck(state, "gems"));
  return logic::FindGem(state, game, gem) ? std::string(gem) : std::string();
}
}  // namespace

bool Untold() { return g_untold; }
bool GemWaits() { return g_gem_waits; }

std::string SoulGemFound(std::string_view skylander, bool from_save) {
  g_gem_waits = g_untold = false;
  if (!Active() || logic::NameKey(skylander).empty()) return {};
  // A movie in a hub can be one watched again; a gem's bit in the save comes only from a pickup (Swap
  // Force has two gems in its hub, Woodburrow).
  if (const std::string level = dev::CurrentLevel(); !from_save && logic::IsHubLevel(level)) {
    REXLOG_INFO("Run: {}'s Soul Gem in {} not counted (a hub, the gems are found in levels)", skylander,
                level.empty() ? std::string("no level yet") : level);
    return {};
  }
  RulesBeforeProgress();
  std::lock_guard lock(g_mutex);
  logic::RunState state = StateForNews();
  if (!g_file.readable) {
    REXLOG_WARN("Run: {}'s Soul Gem isn't counted yet, the run file can't be read right now", skylander);
    g_untold = true;
    return {};
  }
  ChooseWay(state);
  if (const std::string game = ThisGame(); REXCVAR_GET(run_gem_finish) && !game.empty()) {
    const bool just_ended = logic::NameKey(logic::GemLevel(game, skylander)) == logic::NameKey(g_level_ended) &&
                            RunClock::now() - g_level_ended_at < std::chrono::seconds(30);
    logic::RunState tried = state;
    const std::string would = just_ended ? std::string() : OpenInto(tried, game, skylander);
    if (!would.empty() && logic::WaitGem(state, game, skylander)) {
      g_gem_waits = true;
      Write(state);
      REXLOG_INFO("Run: {}'s Soul Gem waits for the end of {}, finished before in this run", skylander,
                  logic::GemLevel(game, skylander));
      return {};
    }
  }
  std::string joins;
  if (state.nuzlocke) {
    // Always its own Skylander: which one a gem has is what the player plans with there.
    if (!logic::FindGem(state, ThisGame(), skylander)) {
      if (state.gems) {
        REXLOG_INFO("Run: {}'s Soul Gem brings nobody ({})", skylander,
                    logic::ListHas(state.fallen, skylander) ? "fallen"
                    : logic::ListHas(state.open, skylander) ? "in the run already"
                                                            : "not a Skylander this run can bring");
      }
      return {};
    }
    joins = std::string(skylander);
  } else {
    const std::string opened = state.gems_opened;
    joins = logic::OpenGem(state, ThisGame(), skylander, GemsAreRandom(), Luck(state, "gems"));
    if (joins.empty() && state.gems_opened == opened) return {};
  }
  Write(state);
  REXLOG_INFO("Run: {}'s Soul Gem found{}, {} free in this run", skylander,
              joins.empty() ? std::string(", nobody in it")
              : logic::NameKey(joins) == logic::NameKey(skylander) ? std::string()
                                                                   : ", " + joins + " in it",
              logic::SplitList(state.open).size());
  return joins;
}

namespace {
bool g_only_gems = false;  // OnlyGemsBring
uint32_t g_level_coins = 0;  // LevelCoins
std::vector<logic::LevelStars> g_saved_stars;  // the last written slot's (StarsSaved)

logic::StarRules StarsNow() {
  return {.shards = REXCVAR_GET(run_star_shards) && REXCVAR_GET(run_shop), .more = REXCVAR_GET(run_stars_more)};
}
}  // namespace

bool OnlyGemsBring() { return g_only_gems; }
uint32_t LevelCoins() { return g_level_coins; }

logic::SavedStars StarsSaved(std::vector<logic::LevelStars> stars) {
  g_untold = false;
  if (!REXCVAR_GET(run_stars_offered)) return {};
  g_saved_stars = std::move(stars);
  const std::string game = ThisGame();
  if (!Active() || game.empty()) return {};
  std::lock_guard lock(g_mutex);
  logic::RunState state = StateForNews();
  if (!g_file.readable) {
    REXLOG_WARN("Run: the save's stars aren't counted yet, the run file can't be read right now");
    g_untold = true;
    return {};
  }
  const std::string before = state.stars;
  logic::SavedStars got = logic::TakeSavedStars(state, game, g_saved_stars, StarsNow(), Luck(state, "saved" + Now(state, game)));
  if (state.stars == before) return {};
  Write(state);
  REXLOG_INFO("Run: the save has {} new stars{}: {} Light Shards, {} back{}", got.fresh, got.fresh ? "" : " (older than the run's count)",
              got.coins, got.back.size(), got.more ? ", one more to choose" : "");
  return got;
}

std::vector<std::string> LevelFinished(std::string_view level, uint32_t stars, uint32_t all_stars, bool german) {
  std::vector<std::string> freed;
  g_only_gems = g_untold = false;
  g_level_coins = 0;
  if (!Active()) return freed;
  RulesBeforeProgress();
  const std::string game = ThisGame();
  std::lock_guard lock(g_mutex);
  logic::RunState state = StateForNews();
  if (!g_file.readable) {
    REXLOG_WARN("Run: {} finished, not counted yet, the run file can't be read right now", level);
    g_untold = true;
    return freed;
  }
  if (game.empty()) return freed;
  g_level_ended = std::string(level);
  g_level_ended_at = RunClock::now();
  if (const std::vector<std::string> gems = logic::TakeWaiting(state, game, level); !gems.empty()) {
    for (const std::string& gem : gems) {
      std::string joins = OpenInto(state, game, gem);
      REXLOG_INFO("Run: {}'s Soul Gem counts now, {} is finished: {}", gem, level, joins.empty() ? "nobody in it" : joins);
      if (!joins.empty()) freed.push_back(std::move(joins));
    }
    Write(state);
  }
  const auto take_stars = [&] {
    if (!REXCVAR_GET(run_stars_offered)) return;
    // Saved before the level counted (Stormy Stronghold ends well before it is left).
    for (const logic::LevelStars& saved : g_saved_stars) {
      if (logic::NameKey(saved.level) == logic::NameKey(level)) stars |= saved.stars, all_stars |= saved.all;
    }
    const logic::StarGain got = logic::TakeStars(state, game, level, stars, all_stars, StarsNow(),
                                                 Luck(state, "stars/" + logic::LevelKey(game, level) + "/" + std::to_string(stars)));
    if (got.fresh == 0) return;
    Write(state);
    g_level_coins += got.coins;
    REXLOG_INFO("Run: {}: {} new stars{}, {} Light Shards{}{}", level, got.fresh, got.all ? ", all of them" : "", got.coins,
                got.back.empty() ? "" : ", back: ", got.back);
    if (!got.back.empty()) freed.push_back(got.back);
  };
  if (!logic::FirstFinish(game, level, state.done)) {
    take_stars();
    return freed;
  }
  ChooseWay(state);
  const logic::RunRules rules{.random = REXCVAR_GET(run_level_random),
                              .pick = REXCVAR_GET(run_level_pick),
                              .shop = REXCVAR_GET(run_shop),
                              .seller = REXCVAR_GET(run_seller),
                              .missed = REXCVAR_GET(run_shop_missed),
                              .gem_random = GemsAreRandom(),
                              .packs = PackRule() == logic::PackWay::kShop};
  std::vector<std::string> extras;
  if (REXCVAR_GET(run_items_locked)) {
    logic::CatchUpExtras(state, game, g_story, g_extras);
    extras = logic::FinishExtras(state, game, level, g_story, g_extras);
  }
  const uint32_t coins = state.coins;
  std::vector<std::string> packs = logic::LockedPacks(state, game, PackRule(), g_story);
  freed = logic::FinishLevel(state, game, level, g_story, rules, Luck(state, "level/" + logic::LevelKey(game, level)));
  std::erase_if(packs, [&](const std::string& pack) { return logic::PackLocked(state, game, pack, PackRule(), g_story); });
  g_level_coins = state.coins - coins;
  g_only_gems = freed.empty() && rules.random && !rules.pick && !rules.shop && logic::OnlyGemsLeft(state, game);
  Write(state);
  take_stars();
  REXLOG_INFO("Run: {} finished for the first time: {} freed, {} to choose, {} coins", level, freed.size(), state.picks,
              state.coins);
  if (!extras.empty()) REXLOG_INFO("Run: free now too: {} ({} items, traps or crystals)", extras[0], extras.size());
  for (std::string& pack : packs) {
    REXLOG_INFO("Run: the adventure pack {} is open now", pack);
    freed.push_back(std::move(pack));
  }
  // More than two names wouldn't fit beside the Skylanders'.
  for (std::string& told : logic::ExtrasTold(extras, [&](const std::string& extra) { return ExtraName(extra, german); }, german)) {
    freed.push_back(std::move(told));
  }
  return freed;
}

namespace {

std::vector<std::string> MissedForShop(const logic::RunState& state, const std::string& game) {
  return REXCVAR_GET(run_shop_missed) ? logic::MissedGems(state, game, GemsAreRandom()) : std::vector<std::string>();
}

// 0: the shop is there (run_shop_every).
uint32_t ShopIn(const logic::RunState& state) {
  return logic::ShopOpensIn(state, REXCVAR_GET(run_shop_every), ThisGame(), g_story);
}

}  // namespace

Choices CurrentChoices() {
  Choices out;
  if (!Active()) return out;
  const std::string game = ThisGame();
  std::lock_guard lock(g_mutex);
  logic::RunState state = State();
  // The offer was dealt in another game, or a Skylander of it came free some other way: made to fit, and kept, so it is
  // the same the next time.
  if (state.picks > 0 && !game.empty() && g_file.readable) {
    const std::string before = state.offer;
    logic::RefreshOffer(state, game, Luck(state, "offer" + Now(state, game)));
    if (state.offer != before) Write(state);
  }
  // The shop's stock too (the seller's: SellerWares).
  if (!game.empty() && g_file.readable) {
    const std::string before = state.shop, now = Now(state, game);
    logic::RefreshPacks(state, game, logic::PackWayNow(state, game, PackRule(), g_story), Luck(state, "pack" + now));
    if (REXCVAR_GET(run_shop) && !REXCVAR_GET(run_seller)) {
      logic::RefreshShop(state, game, Luck(state, "shop" + now), MissedForShop(state, game));
    }
    if (state.shop != before) Write(state);
  }
  out.offer = logic::SplitList(state.offer);
  out.waiting = state.picks;
  out.coins = state.coins;
  if (REXCVAR_GET(run_shop)) {
    out.shop_in = ShopIn(state);
    if (out.shop_in == 0) out.shop = logic::SplitList(state.shop);
  }
  return out;
}

bool TakeOffer(std::string_view skylander) {
  const std::string game = ThisGame();
  return Change([&](logic::RunState& state) { return logic::TakeOffer(state, game, skylander, Luck(state, "chosen" + Now(state, game) + "/" + state.offer)); },
                "chosen after a level", skylander);
}

bool DeclineOffer() {
  const std::string game = ThisGame();
  const bool shop = REXCVAR_GET(run_shop);
  return Change([&](logic::RunState& state) { return logic::DeclineOffer(state, game, Luck(state, "chosen" + Now(state, game) + "/" + state.offer), shop); },
                shop ? "coins instead of a Skylander" : "nobody chosen after a level", {});
}

bool ShopOpen() {
  if (!Active() || !REXCVAR_GET(run_shop)) return false;
  std::lock_guard lock(g_mutex);
  return ShopIn(State()) == 0;
}

bool Buy(std::string_view skylander) {
  if (!ShopOpen()) return false;
  return Change([&](logic::RunState& state) { return logic::Buy(state, skylander); }, "bought in the shop", skylander);
}

std::vector<SellerWare> SellerWares() {
  std::vector<SellerWare> out;
  if (!ShopOpen()) return out;
  const std::string game = ThisGame();
  std::lock_guard lock(g_mutex);
  logic::RunState state = State();
  // Dealt in another game, or a ware came free some other way: made to fit and kept, as the offer in CurrentChoices.
  if (!game.empty() && g_file.readable) {
    const std::string before = state.shop, now = Now(state, game);
    logic::RefreshPacks(state, game, logic::PackWayNow(state, game, PackRule(), g_story), Luck(state, "pack" + now));
    logic::RefreshWares(state, game, Luck(state, "shop" + now), MissedForShop(state, game));
    if (state.shop != before) Write(state);
  }
  for (std::string& name : logic::SplitList(state.shop)) {
    const bool gem = logic::HasSoulGem(game, name);
    out.push_back({std::move(name), gem});
  }
  return out;
}

portal::Element SellerElement() {
  if (!Active() || !REXCVAR_GET(run_shop)) return portal::Element::kNone;
  std::lock_guard lock(g_mutex);
  const logic::SellerTheme* theme = logic::ThemeNamed(State().theme);
  return theme ? theme->element : portal::Element::kNone;
}

bool AnyLevelFinished() {
  if (!Active()) return false;
  std::lock_guard lock(g_mutex);
  return !State().done.empty();
}

uint32_t LuckFor(logic::Mode mode) {
  if (mode != logic::Mode::kSoulGems && mode != logic::Mode::kNuzlocke) return 0;
  return RunOf(mode == logic::Mode::kNuzlocke).luck;
}

void NewRun(uint32_t luck) {
  HealthStartOver();
  std::lock_guard lock(g_mutex);
  logic::RunState fresh;
  fresh.luck = luck ? luck : NewLuck();
  Write(fresh);
  if (Nuzlocke()) {
    REXLOG_INFO("Run: a new Nuzlocke run for all six games, three packs");
  } else {
    REXLOG_INFO("Run: a new run for all six games, only the starters ({})",
                ThisGame().empty() ? "every game's" : ThisGame());
  }
}

bool Begun(logic::Mode mode) {
  if (mode != logic::Mode::kSoulGems && mode != logic::Mode::kNuzlocke) return false;
  return logic::RunBegun(RunOf(mode == logic::Mode::kNuzlocke));
}

bool UnderWay() { return Begun(CurrentMode()); }

size_t FoundCount() {
  std::lock_guard lock(g_mutex);
  return logic::SplitList(State().open).size();
}

}  // namespace skylanders::run
