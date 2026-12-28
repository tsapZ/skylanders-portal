#include "portal/run_logic.h"

#include <algorithm>
#include <bit>
#include <array>
#include <cctype>
#include <charconv>
#include <iterator>
#include <unordered_map>
#include <utility>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"
#include "portal/texts.h"

namespace skylanders::portal::run {
namespace {

// Each game's starter pack.
struct Starters {
  std::string_view game;
  std::array<std::string_view, 3> names;
};
constexpr Starters kStarters[] = {
    {"Spyro's Adventure", {"Spyro", "Gill Grunt", "Trigger Happy"}},
    {"Giants", {"Tree Rex", "Jet-Vac", "Cynder"}},
    {"Swap Force", {"Wash Buckler", "Blast Zone", "Stealth Elf"}},
    {"Trap Team", {"Snap Shot", "Food Fight", ""}},
    {"SuperChargers", {"Spitfire", "Hot Streak", ""}},
    {"Imaginators", {"King Pen", "Golden Queen", ""}},
};

}  // namespace

std::string NameKey(std::string_view name) {
  std::string key;
  for (const char c : name) {
    const auto u = static_cast<unsigned char>(c);
    if (std::isalnum(u)) key.push_back(static_cast<char>(std::tolower(u)));
  }
  return key;
}

bool IsHubLevel(std::string_view level) {
  const std::string key = NameKey(level);
  return key.empty() || key.find("hub") != std::string::npos || key.starts_with("townstate") ||
         key == "academy" || key.find("overland") != std::string::npos;
}

bool IsVersusLevel(std::string_view level) { return NameKey(level).starts_with("pvp"); }

std::vector<std::string_view> StartersOf(std::string_view game) {
  std::vector<std::string_view> out;
  for (const Starters& s : kStarters) {
    // No game known (portal_menu_games empty): every game's starters, so a run never starts with none.
    if (!game.empty() && s.game != game) continue;
    for (const std::string_view name : s.names) {
      if (!name.empty()) out.push_back(name);
    }
  }
  return out;
}

std::string WithStarters(std::string_view open, std::string_view game) {
  std::string out(open);
  if (game.empty()) return out;
  for (const std::string_view name : StartersOf(game)) {
    if (!ListHas(out, name)) out = ListAdd(out, name);
  }
  return out;
}

bool IsStarter(std::string_view game, std::string_view character) {
  const std::string key = NameKey(character);
  if (key.empty()) return false;
  for (const std::string_view name : StartersOf(game)) {
    if (NameKey(name) == key) return true;
  }
  return false;
}

std::vector<std::string> SplitList(std::string_view list) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start <= list.size()) {
    const size_t end = list.find(';', start);
    const std::string_view part = list.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
    if (!part.empty()) out.emplace_back(part);
    if (end == std::string_view::npos) break;
    start = end + 1;
  }
  return out;
}

bool ListHas(std::string_view list, std::string_view name) {
  const std::string key = NameKey(name);
  if (key.empty()) return false;
  for (const std::string& item : SplitList(list)) {
    if (NameKey(item) == key) return true;
  }
  return false;
}

std::string ListAdd(std::string_view list, std::string_view name) {
  std::string out(list);
  if (!out.empty()) out += ';';
  out += name;
  return out;
}

bool FirstFinish(std::string_view game, std::string_view level, std::string_view done) {
  return !IsHubLevel(level) && !ListHas(done, LevelKey(game, level));
}

std::string PickReward(const std::vector<std::string>& candidates, std::string_view open, uint32_t random) {
  std::vector<const std::string*> left;
  for (const std::string& name : candidates) {
    if (NameKey(name).empty() || ListHas(open, name)) continue;
    // Each character once, also when the list has it twice (two spellings of one name).
    if (std::any_of(left.begin(), left.end(), [&](const std::string* n) { return NameKey(*n) == NameKey(name); })) {
      continue;
    }
    left.push_back(&name);
  }
  // The number gives each name a place of its own and the first one wins: with somebody more or less in the list (a
  // figure only one of two players has) the same number still brings the same Skylander, unless it is that one's.
  const auto place = [&](const std::string* name) {
    uint64_t x = 0xCBF29CE484222325ull ^ random;
    for (const char c : NameKey(*name)) x = (x ^ uint8_t(c)) * 0x100000001B3ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
  };
  const auto first = std::min_element(left.begin(), left.end(),
                                      [&](const std::string* a, const std::string* b) { return place(a) < place(b); });
  return first == left.end() ? std::string() : **first;
}

size_t RewardCount(size_t left, size_t levels_left) {
  if (levels_left == 0) return left;
  return (left + levels_left - 1) / levels_left;
}

namespace {

// A line's number; 0 for anything else (the file can be edited by hand).
uint32_t Number(std::string_view text) {
  uint32_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  return error == std::errc() && end == text.data() + text.size() ? value : 0;
}

}  // namespace

RunState ParseRunState(std::string_view text) {
  RunState state;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(start, end - start);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.starts_with("open=")) state.open = std::string(line.substr(5));
    if (line.starts_with("done=")) state.done = std::string(line.substr(5));
    if (line.starts_with("coins=")) state.coins = std::min(Number(line.substr(6)), kMaxCoins);
    if (line.starts_with("picks=")) state.picks = std::min<uint32_t>(Number(line.substr(6)), 99);
    if (line.starts_with("offer=")) state.offer = std::string(line.substr(6));
    if (line.starts_with("shop=")) state.shop = std::string(line.substr(5));
    if (line.starts_with("theme=")) state.theme = std::string(line.substr(6));
    if (line.starts_with("seed=")) state.seed = Number(line.substr(5));
    if (line.starts_with("luck=")) state.luck = Number(line.substr(5));
    if (line.starts_with("gems=")) state.gems_opened = std::string(line.substr(5));
    if (line.starts_with("gemwait=")) state.gems_waiting = std::string(line.substr(8));
    if (line.starts_with("fallen=")) state.fallen = std::string(line.substr(7));
    if (line.starts_with("graves=")) state.graves = std::string(line.substr(7));
    if (line.starts_with("away=")) state.away = std::string(line.substr(5));
    if (line.starts_with("chances=")) state.chances = std::min<uint32_t>(Number(line.substr(8)), 99);
    if (line.starts_with("versions=")) state.versions = std::string(line.substr(9));
    if (line.starts_with("extras=")) state.extras = std::string(line.substr(7));
    if (line.starts_with("bought=")) state.bought = std::string(line.substr(7));
    if (line.starts_with("stars=")) state.stars = std::string(line.substr(6));
    if (line.starts_with("packs=")) state.packs = std::string(line.substr(6));
    if (line.starts_with("starters=")) state.starters = std::min<uint32_t>(Number(line.substr(9)), 99);
    if (line.starts_with("redrawn=")) state.redrawn = std::min<uint32_t>(Number(line.substr(8)), 99);
    if (line.starts_with("way=")) state.gems = line.substr(4) == "gems";
    if (line.starts_with("rules=")) state.rules = std::string(line.substr(6));
    start = end + 1;
  }
  return state;
}

std::string FormatRunState(const RunState& state) {
  std::string out = "open=" + state.open + "\ndone=" + state.done + "\n";
  if (state.coins) out += "coins=" + std::to_string(state.coins) + "\n";
  if (state.picks) out += "picks=" + std::to_string(state.picks) + "\n";
  if (!state.offer.empty()) out += "offer=" + state.offer + "\n";
  if (!state.shop.empty()) out += "shop=" + state.shop + "\n";
  if (!state.theme.empty()) out += "theme=" + state.theme + "\n";
  if (state.seed) out += "seed=" + std::to_string(state.seed) + "\n";
  if (state.luck) out += "luck=" + std::to_string(state.luck) + "\n";
  if (!state.gems_opened.empty()) out += "gems=" + state.gems_opened + "\n";
  if (!state.gems_waiting.empty()) out += "gemwait=" + state.gems_waiting + "\n";
  if (!state.fallen.empty()) out += "fallen=" + state.fallen + "\n";
  if (!state.graves.empty()) out += "graves=" + state.graves + "\n";
  if (!state.away.empty()) out += "away=" + state.away + "\n";
  if (state.chances) out += "chances=" + std::to_string(state.chances) + "\n";
  if (!state.versions.empty()) out += "versions=" + state.versions + "\n";
  if (!state.extras.empty()) out += "extras=" + state.extras + "\n";
  if (!state.bought.empty()) out += "bought=" + state.bought + "\n";
  if (!state.stars.empty()) out += "stars=" + state.stars + "\n";
  if (!state.packs.empty()) out += "packs=" + state.packs + "\n";
  if (state.starters) out += "starters=" + std::to_string(state.starters) + "\n";
  if (state.redrawn) out += "redrawn=" + std::to_string(state.redrawn) + "\n";
  if (state.gems) out += "way=gems\n";
  if (!state.rules.empty()) out += "rules=" + state.rules + "\n";
  return out;
}

bool IsWholeRunText(std::string_view text) {
  return text.starts_with("open=") && text.find("\ndone=") != std::string_view::npos && text.back() == '\n';
}

std::string LevelKey(std::string_view game, std::string_view level) {
  return std::string(game) + "/" + std::string(level);
}

namespace {

constexpr std::string_view kGameOrder[] = {"Spyro's Adventure", "Giants",        "Swap Force",
                                           "Trap Team",         "SuperChargers", "Imaginators"};

int GameRank(std::string_view game) {
  for (size_t i = 0; i < std::size(kGameOrder); ++i) {
    if (kGameOrder[i] == game) return int(i);
  }
  return -1;
}

// The catalog's kinds that are the run's Skylanders: the characters and their other versions.
bool IsRunCategory(std::string_view category) {
  for (const std::string_view c : {"Cores", "Giants", "Swappers", "Trap Masters", "SuperChargers", "Senseis",
                                   "Villain Senseis", "LightCores", "Eon's Elite", "Variants", "Chase Variants",
                                   "Sensei Variants", "Villain Variants", "Minis"}) {
    if (c == category) return true;
  }
  return false;
}

// Each run character's first game (its earliest entry's), by NameKey; built once. The Minis count from
// Trap Team on, their first game as figures of their own (Core of Light #71, 2026-12-02: they started
// unlocked; the sidekick figures before it are companions, IsMiniSidekick). Left out: the vehicles
// (a gold Tomb Buggy comes back as a variant) and the two Nintendo-only SuperChargers, which the Xbox
// 360 games don't take.
const std::unordered_map<std::string, int>& HomeGames() {
  static const std::unordered_map<std::string, int> homes = [] {
    std::vector<std::string> not_run = {NameKey("Hammer Slam Bowser"), NameKey("Turbo Charge Donkey Kong")};
    for (const SkylanderInfo& sky : AllSkylanders()) {
      for (const std::string_view kind : {"Vehicles", "Vehicle Variants"}) {
        if (sky.category == kind) not_run.push_back(NameKey(CharacterName(sky)));
      }
    }
    std::unordered_map<std::string, int> out;
    for (const SkylanderInfo& sky : AllSkylanders()) {
      if (!IsRunCategory(sky.category)) continue;
      const std::string key = NameKey(CharacterName(sky));
      const int rank = GameRank(sky.game);
      if (key.empty() || rank < 0 || std::find(not_run.begin(), not_run.end(), key) != not_run.end()) continue;
      const auto [it, added] = out.emplace(key, rank);
      if (!added) it->second = std::min(it->second, rank);
    }
    return out;
  }();
  return homes;
}

int HomeRank(std::string_view character) {
  const auto it = HomeGames().find(NameKey(character));
  return it != HomeGames().end() ? it->second : -1;
}

// The Minis' characters, by NameKey: no game has a Soul Gem for them (Trap Team's are toys 450-485,
// its movies soulGem_450 ... soulGem_485; the Minis are toys 502-543).
bool IsMini(std::string_view character) {
  static const std::vector<std::string> minis = [] {
    std::vector<std::string> out;
    for (const SkylanderInfo& sky : AllSkylanders()) {
      if (sky.category == "Minis") out.push_back(NameKey(CharacterName(sky)));
    }
    return out;
  }();
  const std::string key = NameKey(character);
  return !key.empty() && std::find(minis.begin(), minis.end(), key) != minis.end();
}

}  // namespace

bool GemOrLevels(std::string_view game, std::string_view character) {
  if (GameRank(game) != 0) return false;
  const std::string key = NameKey(character);
  return key == "bash" || key == "zap" || key == "drobot" || key == "boomer";
}

bool HasSoulGem(std::string_view game, std::string_view character) {
  const int rank = GameRank(game);
  if (rank < 0 || HomeRank(character) != rank || IsMini(character)) return false;
  // Dark Spyro has none; CharacterName names its figure Spyro, a starter.
  return !GemOrLevels(game, character);
}

bool IsRunCharacter(const SkylanderInfo& sky) {
  return IsRunCategory(sky.category) && HomeRank(CharacterName(sky)) >= 0;
}

bool IsMiniSidekick(const SkylanderInfo& sky) {
  return sky.category == "Sidekicks" && IsMini(CharacterName(sky));
}

bool IsMiniToy(const SkylanderInfo& sky) {
  return IsMini(CharacterName(sky));
}

bool SidekicksAreMinis(std::string_view games) {
  const int trap_team = GameRank("Trap Team");
  for (const std::string& game : SplitList(games)) {
    if (GameRank(game) >= trap_team) return true;
  }
  return false;
}

std::string_view SenseiOfGemCode(std::string_view name) {
  // Each SoulGem_<code> tracker in permanent.pak's LooseData/CollectibleTrackers.igz points to
  // "<design>_AbilityUpgrades", and the design is the toy's Soulgem_S6xx_<design>, S6xx the toy id
  // in the catalog (debug kit igz_gem_refs.py). Barrage, with no handle, is the one Sensei left
  // (Flarewolf, S620). The Senseis whose gems carry their own names need no entry.
  static constexpr std::pair<std::string_view, std::string_view> kCodes[] = {
      {"Cyclone", "Air Strike"},        {"Atmosfear", "Wild Storm"},   {"Boulderella", "Barbella"},
      {"Barrage", "Flarewolf"},         {"Aquamarine", "Tidepool"},    {"CopyCat", "Mysticat"},
      {"Scapegoat", "Buckshot"},        {"ScreenShot", "Ro-Bow"},      {"AwesomeBlossom", "Boom Bloom"},
      {"WeedWhacker", "Ambush"},        {"GrimCleaver", "Chopscotch"}, {"Viper", "Pit Boss"},
      {"FlashDash", "Aurora"},          {"DarkStar", "Starcast"},      {"KaosSensei", "Kaos"},
      {"Cortex", "Dr. Neo Cortex"},
  };
  const std::string key = NameKey(name);
  for (const auto& [code, sensei] : kCodes) {
    if (NameKey(code) == key) return sensei;
  }
  return {};
}

namespace {

// The characters a run can have, each once, in the catalog's order. Made once: CharacterName compares every figure with
// every character's name, and an opened Soul Gem asks for the lists below several times.
const std::vector<std::string>& RunCharacters() {
  static const std::vector<std::string> list = [] {
    std::vector<std::string> out;
    std::unordered_set<std::string> seen;
    for (const SkylanderInfo& sky : AllSkylanders()) {
      if (!IsRunCategory(sky.category)) continue;
      const std::string_view name = CharacterName(sky);
      if (!name.empty() && seen.insert(NameKey(name)).second) out.emplace_back(name);
    }
    return out;
  }();
  return list;
}

}  // namespace

std::vector<std::string> RewardCandidates(std::string_view game) {
  std::vector<std::string> out;
  const int rank = GameRank(game);
  if (rank < 0) return out;
  for (const std::string& name : RunCharacters()) {
    const int home = HomeRank(name);
    if (home < 0 || home > rank || HasSoulGem(game, name) || IsStarter(game, name)) continue;
    out.push_back(name);
  }
  return out;
}

// SuperChargers sells eight Soul Gems of Skylanders an older game brought (its new versions of them): 18 gems in its save,
// 10 of its own characters (where_hook.cpp there, kGemMovies). HasSoulGem says no to them, as levels free them too.
bool HasRemadeGem(std::string_view game, std::string_view character) {
  static constexpr std::string_view kRemade[] = {"Trigger Happy", "Eruptor",      "Gill Grunt",  "Jet-Vac",
                                                 "Pop Fizz",      "Roller Brawl", "Stealth Elf", "Terrafin"};
  if (GameRank(game) != GameRank("SuperChargers")) return false;
  return std::any_of(std::begin(kRemade), std::end(kRemade),
                     [&](std::string_view name) { return NameKey(name) == NameKey(character); });
}

std::vector<std::string> GemSkylanders(std::string_view game) {
  std::vector<std::string> out;
  const int rank = GameRank(game);
  if (rank < 0) return out;
  for (const std::string& name : RunCharacters()) {
    // Every character Spyro's Adventure brought has one, HasSoulGem's four exceptions too.
    if (!HasSoulGem(game, name) && !HasRemadeGem(game, name) && (rank != 0 || HomeRank(name) != 0 || IsMini(name))) continue;
    out.push_back(name);
  }
  return out;
}

namespace {

// SplitMix64: the same with every compiler (std::shuffle and the distributions aren't).
uint64_t NextNumber(uint64_t& state) {
  uint64_t z = (state += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

void Shuffle(std::vector<std::string>& list, uint64_t& state) {
  for (size_t i = list.size(); i > 1; --i) std::swap(list[i - 1], list[size_t(NextNumber(state) % i)]);
}

}  // namespace

Random LuckOf(uint32_t luck, std::string_view what) {
  uint64_t state = 0xCBF29CE484222325ull;  // FNV-1a
  for (const char c : what) state = (state ^ uint8_t(c)) * 0x100000001B3ull;
  state ^= uint64_t(luck) << 32 | luck;
  return [state]() mutable { return uint32_t(NextNumber(state) >> 32); };
}

GemDeal DealGems(uint32_t seed, std::string_view game) {
  GemDeal out;
  // Each game its own deal from the one seed of the run.
  uint64_t state = uint64_t(seed) << 8 | uint64_t(GameRank(game) + 1);
  for (const std::string& name : GemSkylanders(game)) out.of_gem.push_back(IsStarter(game, name) ? std::string() : name);
  Shuffle(out.of_gem, state);
  for (const std::string& name : out.of_gem) {
    if (!name.empty()) out.spare.push_back(name);
  }
  std::vector<std::string> others = RewardCandidates(game);
  Shuffle(others, state);
  for (std::string& name : others) {
    if (std::none_of(out.spare.begin(), out.spare.end(), [&](const std::string& n) { return NameKey(n) == NameKey(name); })) {
      out.spare.push_back(std::move(name));
    }
  }
  return out;
}

void SeedGems(RunState& state, std::string_view game, const Random& draw) {
  while (state.seed == 0) {
    state.seed = state.luck ? state.luck : draw();
    if (state.seed == 0) continue;
    // The switch came on in the middle of a run: who is in it by a Soul Gem came out of the own one. Not in a game the run was
    // never in: a level of another one brought that Skylander, and their gem there is still to be found.
    const std::vector<std::string> done = SplitList(state.done);
    for (const std::string_view g : kGameOrder) {
      if (g != game && std::none_of(done.begin(), done.end(), [&](const std::string& key) { return key.starts_with(LevelKey(g, {})); })) {
        continue;
      }
      for (const std::string& name : SplitList(state.open)) {
        if (HasSoulGem(g, name) && !IsStarter(g, name)) state.gems_opened = ListAdd(state.gems_opened, LevelKey(g, name));
      }
    }
  }
}

std::vector<std::string> GemJoiners(const RunState& state, std::string_view game) {
  const std::vector<std::string> gems = GemSkylanders(game);
  std::vector<std::string> out(gems.size());
  if (state.seed == 0) return out;
  const GemDeal deal = DealGems(state.seed, game);
  const auto free = [&](const std::string& name) {
    return !name.empty() && !IsStarter(game, name) && !ListHas(state.open, name);
  };
  const auto next = std::find_if(deal.spare.begin(), deal.spare.end(), free);
  for (size_t i = 0; i < gems.size(); ++i) {
    if (ListHas(state.gems_opened, LevelKey(game, gems[i]))) continue;
    if (free(deal.of_gem[i])) {
      out[i] = deal.of_gem[i];
    } else if (next != deal.spare.end()) {
      out[i] = *next;
    }
  }
  return out;
}

namespace {

struct LevelGems {
  std::string_view level;
  std::string_view gems[3];
};
// Spyro's Adventure: the save's Soul Gem counts per level (where_hook.cpp there, kGemLevels). Giants: the level select's own
// lists. Swap Force: the map files. Trap Team: the preview pictures in each level's archive. Imaginators: the map files and the
// collectibles of each chapter in the Skylanders wiki, both agreeing; its adventure packs' gems aren't here.
constexpr LevelGems kSpyroGems[] = {
    {"Level_000", {"Flameslinger", "Cynder"}},     {"Level_001", {"Prism Break"}},   {"Level_002", {"Trigger Happy", "Hex"}},
    {"Level_003", {"Slam Bam"}},                   {"Level_006", {"Zap"}},           {"Level_008", {"Terrafin"}},
    {"Level_009", {"Zook"}},                       {"Level_010", {"Double Trouble"}}, {"Level_014", {"Wham-Shell", "Boomer"}},
    {"Level_017", {"Stealth Elf"}},                {"Level_018", {"Sonic Boom"}},    {"Level_019", {"Lightning Rod", "Bash"}},
    {"Level_021", {"Stump Smash"}},                {"Level_023", {"Spyro"}},         {"Level_024", {"Eruptor"}},
    {"Level_025", {"Voodood"}},                    {"Level_026", {"Warnado"}},       {"Level_027", {"Chop Chop"}},
    {"Level_032", {"Whirlwind"}},                  {"Level_034", {"Drill Sergeant", "Drobot"}}, {"Level_036", {"Ghost Roaster"}},
    {"Level_037", {"Dino-Rang", "Ignitor"}},       {"Level_038", {"Gill Grunt"}},    {"Level_039", {"Wrecking Ball"}},
    {"Level_040", {"Camo"}},                       {"Level_046", {"Sunburn"}},
};
constexpr LevelGems kGiantsGems[] = {
    {"Level_213_Tutotial", {"Shroomboom"}},      {"Level_214_Tutotial_2", {"Hot Head"}},
    {"Level_201", {"Hot Dog"}},                  {"Level_205_PirateCards", {"Swarm"}},
    {"Level_208_Ice", {"Thumpback"}},            {"Level_209_GiantRobot", {"Bouncer"}},
    {"Level_210_TheVillage", {"Pop Fizz"}},      {"Level_206", {"Crusher"}},
    {"Level_215_Enter_Arkus", {"Ninjini"}},      {"Level_212_Defend_the_Ship", {"Fright Rider"}},
    {"Level_203_The_Machine", {"Sprocket"}},     {"Level_200", {"Tree Rex"}},
    {"Level_204_Choices", {"Eye-Brawl"}},        {"Level_202_ArkeyanCopter", {"Jet-Vac"}},
    {"Level_207_Arkus_Adventure", {"Chill"}},    {"Level_211_Final_Level", {"Flashwing"}},
};
constexpr LevelGems kSwapForceGems[] = {
    {"tutorial_b", {"Pop Thorn", "Magna Charge"}},
    {"ww1", {"Countdown", "Rattle Shake", "Slobber Tooth"}},
    {"ww2", {"Bumble Blast", "Zoo Lou", "Free Ranger"}},
    {"ww3", {"Star Strike", "Roller Brawl"}},
    {"brn1", {"Wind-Up", "Grilla Drilla", "Grim Creeper"}},
    {"brn2", {"Boom Jet", "Night Shift", "Scorp"}},
    {"brn3", {"Rip Tide", "Fire Kraken", "Wash Buckler"}},
    {"fg1", {"Dune Bug", "Spy Rise"}},
    {"fg3", {"Trap Shadow", "Fryno"}},
    {"winterkeep02", {"Rubble Rouser", "Stink Bomb"}},
    {"verdant1", {"Blast Zone", "Freeze Blade", "Scratch"}},
    {"outlands01", {"Punk Shock", "Doom Stone"}},
};
constexpr LevelGems kTrapTeamGems[] = {
    {"Level_300_BirdCage", {"Snap Shot", "Funny Bone"}},
    {"Level_301_The_Machine", {"Ka-Boom"}},
    {"Level_302_Chompywurm", {"Tuff Luck"}},
    {"Level_303_DOTA", {"Enigma", "Cobra Cadabra"}},
    {"Level_304_Water_Wave", {"Lob-Star", "Deja Vu"}},
    {"Level_305_WilikinFactory", {"Fling Kong", "Head Rush"}},
    {"Level_306_Copter", {"Chopper"}},
    {"Level_307_clockworks", {"Thunderbolt", "Rocky Roll"}},
    {"Level_308_NiteLite", {"Knight Mare"}},
    {"Level_309_Sewers", {"Echo", "High Five"}},
    {"Level_310_DreamLand", {"Wildfire", "Bat Spin"}},
    {"Level_311_Arkeyan_Mechanism", {"Fist Bump", "Krypt King"}},
    {"Level_312_Starlands", {"Blastermind"}},
    {"Level_313_Tutorial", {"Blades", "Jawbreaker", "Spotlight"}},
    {"Level_314_Tutorial_2", {"Food Fight", "Blackout"}},
    {"Level_316_PirateFortress", {"Gusto", "Wallop", "Bushwhack"}},
    {"Level_318_DOTAFortress", {"Torch", "Flip Wreck", "Tread Head"}},
    {"Level_319_Pyramid", {"Short Cut"}},
    {"Level_320_ElementOfLight", {"Knight Light"}},
    {"Level_326_SciFi", {"Trail Blazer", "Gearshift"}},
};
constexpr LevelGems kImaginatorsGems[] = {
    {"level_500", {"Chain Reaction", "Pain-Yatta"}}, {"level_501", {"Dr. Krankcase", "Mysticat"}},
    {"level_502", {"Bad Juju", "Flare Wolf"}},       {"level_503", {"Blaster-Tron", "Starcast"}},
    {"level_504", {"Chopscotch", "Pit Boss"}},       {"level_505", {"Tidepool"}},
    {"level_506", {"Grave Clobber"}},                {"level_508", {"Ambush", "Barbella"}},
    {"level_509", {"Ember", "Tri-Tip"}},             {"level_510", {"Kaos"}},
};

std::span<const LevelGems> GemsByLevel(std::string_view game) {
  switch (GameRank(game)) {
    case 0: return kSpyroGems;
    case 1: return kGiantsGems;
    case 2: return kSwapForceGems;
    case 3: return kTrapTeamGems;
    case 5: return kImaginatorsGems;
    default: return {};
  }
}

}  // namespace

std::string_view GemLevel(std::string_view game, std::string_view gem) {
  const std::string key = NameKey(gem);
  for (const LevelGems& level : GemsByLevel(game)) {
    for (const std::string_view name : level.gems) {
      if (!name.empty() && NameKey(name) == key) return level.level;
    }
  }
  return {};
}

std::vector<std::string> MissedGems(const RunState& state, std::string_view game, bool random) {
  std::vector<std::string> out;
  if (state.nuzlocke) return out;
  const std::vector<std::string> gems = GemSkylanders(game);
  const std::vector<std::string> joins = random ? GemJoiners(state, game) : std::vector<std::string>();
  for (size_t i = 0; i < gems.size(); ++i) {
    const std::string_view level = GemLevel(game, gems[i]);
    if (level.empty() || !ListHas(state.done, LevelKey(game, level))) continue;
    const std::string key = LevelKey(game, gems[i]);
    if (ListHas(state.gems_opened, key) || ListHas(state.gems_waiting, key)) continue;
    // Without a seed yet nobody knows who is in a gem: its own Skylander, as the switch wasn't on until now.
    const std::string& name = random && state.seed != 0 ? joins[i] : gems[i];
    if (name.empty() || IsStarter(game, name) || ListHas(state.open, name)) continue;
    if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(name);
  }
  return out;
}

bool WaitGem(RunState& state, std::string_view game, std::string_view gem) {
  const std::string_view level = GemLevel(game, gem);
  if (level.empty() || !ListHas(state.done, LevelKey(game, level))) return false;
  const std::string key = LevelKey(game, gem);
  if (ListHas(state.gems_opened, key)) return false;
  // One gem can tell twice: its movie and the save.
  if (!ListHas(state.gems_waiting, key)) state.gems_waiting = ListAdd(state.gems_waiting, key);
  return true;
}

std::vector<std::string> TakeWaiting(RunState& state, std::string_view game, std::string_view level) {
  std::vector<std::string> out;
  std::string left;
  const std::string prefix = LevelKey(game, {});
  for (const std::string& key : SplitList(state.gems_waiting)) {
    const std::string gem = key.starts_with(prefix) ? key.substr(prefix.size()) : std::string();
    if (!gem.empty() && NameKey(GemLevel(game, gem)) == NameKey(level)) {
      out.push_back(gem);
    } else {
      left = ListAdd(left, key);
    }
  }
  state.gems_waiting = std::move(left);
  return out;
}

std::string OpenGem(RunState& state, std::string_view game, std::string_view gem, bool random, const Random& draw) {
  const std::vector<std::string> gems = GemSkylanders(game);
  const auto place = std::find_if(gems.begin(), gems.end(), [&](const std::string& n) { return NameKey(n) == NameKey(gem); });
  std::string joins;
  // Imaginators' ten gems of a battle class (Bowslinger, ...): no Skylander of that name, so nobody joins.
  if (place == gems.end() && HomeRank(gem) < 0) return {};
  if (place == gems.end() || (!random && state.seed == 0)) {
    // As it always was: a gem brings its own Skylander.
    if (IsStarter(game, gem) || ListHas(state.open, gem)) return {};
    joins = std::string(gem);
  } else {
    SeedGems(state, game, draw);
    const std::string key = LevelKey(game, *place);
    // One gem can tell twice: its movie and the save, or a second save slot.
    if (ListHas(state.gems_opened, key)) return {};
    state.gems_opened = ListAdd(state.gems_opened, key);
    const GemDeal deal = DealGems(state.seed, game);
    const auto free = [&](const std::string& name) {
      return !name.empty() && !IsStarter(game, name) && !ListHas(state.open, name);
    };
    joins = random ? deal.of_gem[size_t(place - gems.begin())] : *place;
    // A starter's gem brings nobody with the switch off; everyone else's always somebody while there is one.
    if (!free(joins) && (random || !IsStarter(game, *place))) {
      const auto next = std::find_if(deal.spare.begin(), deal.spare.end(), free);
      joins = next == deal.spare.end() ? std::string() : *next;
    }
    if (!free(joins)) return {};
  }
  state.open = ListAdd(state.open, joins);
  // The run was played in this game: its starters stay free in the games after it (WithStarters).
  state.open = WithStarters(state.open, game);
  return joins;
}

std::vector<std::string> NuzlockeCandidates(std::string_view game, const std::unordered_set<std::string>& only) {
  std::vector<std::string> out;
  std::unordered_set<std::string> seen;
  const int rank = GameRank(game);
  if (rank < 0) return out;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (!IsRunCategory(sky.category)) continue;
    const std::string_view name = CharacterName(sky);
    const int home = HomeRank(name);
    if (name.empty() || home < 0 || home > rank) continue;
    if (!only.empty() && !only.contains(NameKey(name))) continue;
    if (seen.insert(NameKey(name)).second) out.emplace_back(name);
  }
  return out;
}

namespace {

// Who the levels, the choices and the shop can still bring in `game`, by the run's rules.
std::vector<std::string> Candidates(const RunState& state, std::string_view game) {
  if (!state.nuzlocke) return RewardCandidates(game);
  std::vector<std::string> out = NuzlockeCandidates(game, state.only);
  // By Soul Gems: only those without one here. No starters are left out, a Nuzlocke run has none.
  if (state.gems) std::erase_if(out, [&](const std::string& name) { return HasSoulGem(game, name); });
  return out;
}

// Who can't come any more: in the run already, or fallen in it.
std::string Taken(const RunState& state) {
  std::string out = state.open;
  for (const std::string& name : SplitList(state.fallen)) out = ListAdd(out, name);
  return out;
}

std::string Without(std::string_view list, std::string_view name) {
  std::string out;
  for (const std::string& item : SplitList(list)) {
    if (NameKey(item) != NameKey(name)) out = ListAdd(out, item);
  }
  return out;
}

// The element of a character's first figure in the catalog; the list is built once.
Element ElementOfCharacter(std::string_view name) {
  static const std::unordered_map<std::string, Element> elements = [] {
    std::unordered_map<std::string, Element> out;
    for (const SkylanderInfo& sky : AllSkylanders()) {
      if (IsRunCategory(sky.category)) out.emplace(NameKey(CharacterName(sky)), FigureElement(sky));
    }
    return out;
  }();
  const auto it = elements.find(NameKey(name));
  return it != elements.end() ? it->second : Element::kNone;
}

}  // namespace

bool DealPacks(RunState& state, std::string_view game, uint32_t player, const Random& random) {
  if (!state.nuzlocke || player >= Teams::kPlayers || (state.starters >> player) & 1) return false;
  const std::vector<std::string> candidates = NuzlockeCandidates(game, state.only);
  std::string taken = Taken(state);
  std::vector<Element> elements;
  // The packs dealt before, without those nobody could open here.
  const std::vector<std::string> before = SplitList(state.packs);
  state.packs.clear();
  for (const std::string& name : before) {
    if (elements.size() >= kPacks || ListHas(taken, name) ||
        std::none_of(candidates.begin(), candidates.end(),
                     [&](const std::string& c) { return NameKey(c) == NameKey(name); })) {
      continue;
    }
    elements.push_back(ElementOfCharacter(name));
    taken = ListAdd(taken, name);
    state.packs = ListAdd(state.packs, name);
  }
  while (elements.size() < kPacks) {
    // Another element than the packs before it, while there is one.
    std::vector<std::string> fresh;
    for (const std::string& name : candidates) {
      if (std::find(elements.begin(), elements.end(), ElementOfCharacter(name)) == elements.end()) fresh.push_back(name);
    }
    std::string name = PickReward(fresh, taken, random());
    if (name.empty()) name = PickReward(candidates, taken, random());
    if (name.empty()) break;
    elements.push_back(ElementOfCharacter(name));
    taken = ListAdd(taken, name);
    state.packs = ListAdd(state.packs, name);
  }
  return !state.packs.empty();
}

bool RedrawPacks(RunState& state, std::string_view game, uint32_t player, uint32_t allowed, const Random& random) {
  if (state.packs.empty() || state.redrawn >= allowed) return false;
  state.packs.clear();
  ++state.redrawn;
  return DealPacks(state, game, player, random);
}

std::string OpenPack(RunState& state, uint32_t player, size_t index) {
  const std::vector<std::string> packs = SplitList(state.packs);
  if (index >= packs.size() || player >= Teams::kPlayers || (state.starters >> player) & 1) return {};
  if (ListHas(Taken(state), packs[index])) return {};
  state.open = ListAdd(state.open, packs[index]);
  state.packs.clear();
  state.starters |= 1u << player;
  return packs[index];
}

bool RunBegun(const RunState& state) {
  return state.starters != 0 || !state.open.empty() || !state.fallen.empty() || !state.done.empty();
}

bool RunGoes(const RunState& state) {
  // A Nuzlocke run's first Skylanders, one a player, come out of the packs; anybody else came by progress.
  const size_t first = state.nuzlocke ? size_t(std::popcount(state.starters)) : 0;
  return !state.done.empty() || !state.fallen.empty() || !state.away.empty() || !state.versions.empty() || state.chances > 0 ||
         !state.gems_opened.empty() || SplitList(state.open).size() > first;
}

void ChooseWay(RunState& state, bool gems) {
  if (state.nuzlocke && !RunGoes(state)) state.gems = gems;
}

bool FindGem(RunState& state, std::string_view game, std::string_view name) {
  if (!state.nuzlocke) {
    if (NameKey(name).empty() || IsStarter(game, name) || ListHas(state.open, name)) return false;
    // The run was played in this game: its starters stay free in the games after it.
    state.open = WithStarters(ListAdd(state.open, name), game);
    return true;
  }
  if (!state.gems || ListHas(Taken(state), name)) return false;
  for (const std::string& candidate : NuzlockeCandidates(game, state.only)) {
    if (NameKey(candidate) != NameKey(name)) continue;
    state.open = ListAdd(state.open, candidate);
    return true;
  }
  return false;
}

namespace {

// The name in "<game>/<name>" when it is one of `game`'s ("": any game's); no game or character has a '/'.
std::string_view AwayName(std::string_view item, std::string_view game) {
  const size_t slash = item.find('/');
  if (slash == std::string_view::npos || (!game.empty() && NameKey(item.substr(0, slash)) != NameKey(game))) return {};
  return item.substr(slash + 1);
}

// Where `name` fell, for its page in the menu; nothing when neither is known.
void AddGrave(RunState& state, std::string_view name, std::string_view place, uint32_t level) {
  if (place.empty() && !level) return;
  std::string grave = std::string(name) + "|";
  for (const char c : place) grave += c == ';' || c == '|' || c == '\n' || c == '\r' ? ' ' : c;  // the list's own signs
  state.graves += (state.graves.empty() ? "" : ";") + grave + "|" + std::to_string(level);
}

}  // namespace

RunState ViewOf(RunState state, std::string_view game) {
  if (game.empty()) return state;
  for (const std::string& item : SplitList(state.away)) {
    const std::string_view name = AwayName(item, game);
    if (name.empty() || !ListHas(state.open, name)) continue;
    state.open = Without(state.open, name);
    state.fallen = ListAdd(state.fallen, name);
  }
  return state;
}

RunState WholeOf(RunState state, std::string_view game) {
  if (game.empty()) return state;
  for (const std::string& item : SplitList(state.away)) {
    const std::string_view name = AwayName(item, game);
    if (name.empty() || !ListHas(state.fallen, name)) continue;
    state.fallen = Without(state.fallen, name);
    state.open = ListAdd(state.open, name);
  }
  return state;
}

bool TakeSecondChance(RunState& state, std::string_view name) {
  if (!state.nuzlocke || state.chances > 0 || !ListHas(state.open, name)) return false;
  ++state.chances;
  return true;
}

bool Fall(RunState& state, std::string_view name, std::string_view place, uint32_t level, std::string_view here) {
  if (!state.nuzlocke || !ListHas(state.open, name)) return false;
  for (const std::string& item : SplitList(state.open)) {
    // The list's own spelling, whatever the caller's.
    if (NameKey(item) != NameKey(name)) continue;
    state.fallen = ListAdd(state.fallen, item);
    if (!here.empty()) {
      state.away = ListAdd(state.away, std::string(here) + "/" + item);
    } else {
      // Gone everywhere now: not back in the file for a game it fell in before.
      std::string rest;
      for (const std::string& other : SplitList(state.away)) {
        if (NameKey(AwayName(other, {})) != NameKey(name)) rest = ListAdd(rest, other);
      }
      state.away = std::move(rest);
    }
    AddGrave(state, item, place, level);
  }
  state.open = Without(state.open, name);
  return true;
}

std::string LifeOf(const SkylanderInfo& sky) {
  const std::string_view character = CharacterName(sky);
  if (character.empty() || GetSwapperHalf(sky) != SwapperHalf::kNone || sky.category == "Sidekicks") return std::string(character);
  if (sky.category == "Chase Variants") {
    // The figure it is a recolour of: its toy id in the same game ("Metallic Blue Chop Chop" is the Series 2 one).
    for (const SkylanderInfo& other : AllSkylanders()) {
      if (other.id == sky.id && other.game == sky.game && other.category != "Chase Variants" && other.category != "Variants" &&
          IsRunCategory(other.category)) {
        return LifeOf(other);
      }
    }
    return std::string(character);
  }
  return DisplayName(sky.name);
}

namespace {

// Every life, its character and the first game with a figure of it. Made once: CharacterName and LifeOf go through the
// catalog, and the menu's page "Game mode" asks for the fallen versions in every frame.
struct Life {
  std::string name, character;
  int home;
};
const std::vector<Life>& Lives() {
  static const std::vector<Life> lives = [] {
    std::vector<Life> out;
    for (const SkylanderInfo& sky : AllSkylanders()) {
      const int home = GameRank(sky.game);
      if (home < 0 || !IsRunCharacter(sky)) continue;
      const std::string_view character = CharacterName(sky);
      std::string name = LifeOf(sky);
      const auto same = std::find_if(out.begin(), out.end(), [&](const Life& l) { return l.name == name && l.character == character; });
      if (same != out.end()) {
        same->home = std::min(same->home, home);
      } else {
        out.push_back({std::move(name), std::string(character), home});
      }
    }
    return out;
  }();
  return lives;
}

}  // namespace

std::vector<std::string> LivesIn(std::string_view game, std::string_view character) {
  std::vector<std::string> out;
  const int rank = GameRank(game);
  for (const Life& life : Lives()) {
    if (life.home <= rank && life.character == character) out.push_back(life.name);
  }
  return out;
}

namespace {

// Whether `life` fell on its own in `game` (""  : in all six).
bool VersionIn(const RunState& state, std::string_view game, std::string_view life) {
  for (const std::string& item : SplitList(state.versions)) {
    const size_t slash = item.find('/');
    if (slash == std::string::npos || NameKey(std::string_view(item).substr(0, slash)) != NameKey(game)) continue;
    if (NameKey(std::string_view(item).substr(slash + 1)) == NameKey(life)) return true;
  }
  return false;
}

}  // namespace

bool VersionFell(const RunState& state, std::string_view game, std::string_view life) {
  if (state.versions.empty() || life.empty()) return false;
  return VersionIn(state, {}, life) || (!game.empty() && VersionIn(state, game, life));
}

bool VersionFellHere(const RunState& state, std::string_view game, std::string_view life) {
  return !game.empty() && !life.empty() && VersionIn(state, game, life) && !VersionIn(state, {}, life);
}

std::vector<std::string> FallenVersions(const RunState& state, std::string_view game) {
  std::vector<std::string> out;
  for (const std::string& item : SplitList(state.versions)) {
    const size_t slash = item.find('/');
    if (slash == std::string::npos) continue;
    std::string life = item.substr(slash + 1);
    if (!VersionFell(state, game, life) || std::find(out.begin(), out.end(), life) != out.end()) continue;
    const std::vector<Life>& lives = Lives();
    const auto known = std::find_if(lives.begin(), lives.end(), [&](const Life& l) { return l.name == life; });
    if (known == lives.end() || !ListHas(state.fallen, known->character)) out.push_back(std::move(life));
  }
  return out;
}

bool FallVersion(RunState& state, std::string_view game, std::string_view character, std::string_view life,
                 std::string_view place, uint32_t level, bool here) {
  if (!state.nuzlocke || life.empty() || !ListHas(state.open, character) || VersionFell(state, game, life)) return false;
  state.versions = ListAdd(state.versions, std::string(here ? game : std::string_view()) + "/" + std::string(life));
  AddGrave(state, life, place, level);
  // Every game without a version left has lost the character, also when the last one fell in another game: it would stand in
  // the run there with nobody to put on, and that run could never be lost.
  std::vector<std::string_view> gone;
  bool everywhere = true;
  for (const std::string_view other : kGameOrder) {
    const std::vector<std::string> lives = LivesIn(other, character);
    if (lives.empty()) continue;  // not a Skylander of that game
    if (std::all_of(lives.begin(), lives.end(), [&](const std::string& l) { return VersionFell(state, other, l); })) {
      gone.push_back(other);
    } else {
      everywhere = false;
    }
  }
  if (everywhere && !gone.empty()) {
    Fall(state, character);  // none left in any game
    return true;
  }
  for (const std::string_view other : gone) {
    const std::string item = std::string(other) + "/" + std::string(character);
    if (other == game) {
      Fall(state, character, {}, 0, game);
    } else if (!ListHas(state.away, item)) {
      state.away = ListAdd(state.away, item);
    }
  }
  return true;
}

Grave GraveOf(const RunState& state, std::string_view name) {
  Grave out;
  for (const std::string& item : SplitList(state.graves)) {
    const size_t first = item.find('|'), last = item.rfind('|');
    if (first == std::string::npos || last == first || NameKey(item.substr(0, first)) != NameKey(name)) continue;
    out.place = item.substr(first + 1, last - first - 1);
    out.level = Number(std::string_view(item).substr(last + 1));
  }
  return out;
}

bool RunLost(const RunState& state, bool shop) {
  // Not while the shop could still bring someone.
  const bool can_buy = shop && state.coins >= kShopPrice;
  const std::vector<std::string> stock = SplitList(can_buy ? std::string_view(state.shop) : std::string_view());
  return state.nuzlocke && state.open.empty() && !state.fallen.empty() && state.picks == 0 &&
         std::all_of(stock.begin(), stock.end(), [&](const std::string& n) { return IsPack(n) || ListHas(state.fallen, n); });
}

namespace {
size_t LevelsLeft(const RunState& state, std::string_view game, const std::vector<std::string>& story);  // below
}  // namespace

uint32_t ShopOpensIn(const RunState& state, int every, std::string_view game, const std::vector<std::string>& story) {
  if (every <= 1 || (!story.empty() && LevelsLeft(state, game, story) == 0)) return 0;
  const uint32_t step = uint32_t(std::min(every, kMostShopEvery));
  const uint32_t levels = uint32_t(SplitList(state.done).size());
  return levels > 0 && levels % step == 0 ? 0 : step - levels % step;
}

int NextShopEvery(int every, int step) {
  const int now = std::clamp(every, 1, kMostShopEvery) - 1;
  return ((now + step) % kMostShopEvery + kMostShopEvery) % kMostShopEvery + 1;
}

std::vector<std::pair<std::string, std::string>> ParseModeFile(std::string_view text) {
  std::vector<std::pair<std::string, std::string>> out;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(start, end - start);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    start = end + 1;
    const size_t equals = line.find('=');
    if (equals == std::string_view::npos || equals + 1 == line.size()) continue;
    const std::string_view name = line.substr(0, equals);
    if (std::find(std::begin(kModeSettings), std::end(kModeSettings), name) == std::end(kModeSettings)) continue;
    std::erase_if(out, [&](const auto& entry) { return entry.first == name; });
    out.emplace_back(name, line.substr(equals + 1));
  }
  return out;
}

std::string SetModeLine(std::string_view text, std::string_view name, std::string_view value) {
  const std::string wanted = std::string(name) + "=" + std::string(value);
  std::string out;
  bool done = false;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(start, end - start);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    start = end + 1;
    if (line.size() > name.size() && line.starts_with(name) && line[name.size()] == '=') {
      if (!done) out += wanted + "\n";  // a second line of the same name goes
      done = true;
    } else {
      out += std::string(line) + "\n";
    }
  }
  if (!done) out += wanted + "\n";
  return out;
}

namespace {

std::string_view ValueOf(const ModeValues& values, std::string_view name) {
  const auto it = std::find_if(values.begin(), values.end(), [&](const auto& entry) { return entry.first == name; });
  return it != values.end() ? std::string_view(it->second) : std::string_view();
}

void SetValue(ModeValues& values, std::string_view name, std::string_view value) {
  const auto it = std::find_if(values.begin(), values.end(), [&](const auto& entry) { return entry.first == name; });
  if (it != values.end()) it->second = value;
  else values.emplace_back(name, value);
}

// run_team_size as 0 to 6; anything else is no limit.
int TeamSizeOf(const ModeValues& values) {
  const std::string_view text = ValueOf(values, "run_team_size");
  return text.size() == 1 && text[0] >= '1' && text[0] <= '6' ? text[0] - '0' : 0;
}

}  // namespace

std::vector<bool> VersionsToList(const std::vector<bool>& owned, const std::vector<bool>& fallen) {
  std::vector<bool> list = owned;
  bool any = false, alive = false;
  for (size_t i = 0; i < owned.size(); ++i) {
    any = any || owned[i];
    alive = alive || (owned[i] && !fallen[i]);
  }
  for (size_t i = 0; i < owned.size() && !alive; ++i) {
    if (!fallen[i]) list[i] = any = alive = true;
  }
  if (!any && !list.empty()) list[0] = true;
  return list;
}

bool IsRunRule(std::string_view name, bool nuzlocke) {
  if (name == "run_soul_gems" || name == "run_nuzlocke" || name == "run_seller") return false;
  // What the other kind of run alone goes by: this one leaves it as the player has it.
  for (const std::string_view other : {"run_nuzlocke_gems", "run_redraw", "run_fall_here", "run_second_chance", "run_versions_apart"}) {
    if (name == other) return nuzlocke;
  }
  for (const std::string_view other : {"run_gem_random", "run_shop_missed"}) {
    if (name == other) return !nuzlocke;
  }
  return std::find(std::begin(kModeSettings), std::end(kModeSettings), name) != std::end(kModeSettings);
}

ModeValues WithRules(ModeValues values, const RunState& run) {
  if (!RunGoes(run)) return values;
  for (const std::string& rule : SplitList(run.rules)) {
    const size_t equals = rule.find('=');
    if (equals == std::string::npos || equals + 1 == rule.size()) continue;
    const std::string_view name = std::string_view(rule).substr(0, equals);
    if (IsRunRule(name, run.nuzlocke)) SetValue(values, name, std::string_view(rule).substr(equals + 1));
  }
  if (run.nuzlocke) SetValue(values, "run_nuzlocke_gems", run.gems ? "true" : "false");
  return values;
}

bool KeepRules(RunState& state, const ModeValues& values) {
  if (!RunGoes(state)) return false;
  const std::vector<std::string> known = SplitList(state.rules);
  const std::string before = state.rules;
  for (const auto& [name, value] : values) {
    if (value.empty() || !IsRunRule(name, state.nuzlocke)) continue;
    const std::string start = name + "=";
    if (std::any_of(known.begin(), known.end(), [&](const std::string& rule) { return rule.starts_with(start); })) continue;
    const std::string now = name == "run_nuzlocke_gems" ? (state.gems ? "true" : "false") : value;
    state.rules += (state.rules.empty() ? "" : ";") + start + now;
  }
  return state.rules != before;
}

bool KeepRulesFrom(RunState& state, const RunState& before, const ModeValues& values) {
  if (state.nuzlocke && RunGoes(state) && !RunGoes(before)) state.gems = ValueOf(values, "run_nuzlocke_gems") == "true";
  return KeepRules(state, values);
}

bool RulesCountNow(const RunState& state, const ModeValues& now, std::string_view text) {
  const ModeValues file = ParseModeFile(text);
  if (file.empty() || RunGoes(state)) return false;
  ModeValues then = now;
  for (const auto& [name, value] : file) SetValue(then, name, value);
  return ModeOf(then) == ModeOf(now);
}

Mode ModeOf(const ModeValues& values) {
  if (ValueOf(values, "run_nuzlocke") == "true") return Mode::kNuzlocke;
  if (ValueOf(values, "run_soul_gems") == "true") return Mode::kSoulGems;
  return TeamSizeOf(values) > 0 || ValueOf(values, "run_no_healing") == "true" ? Mode::kChallenge : Mode::kNormal;
}

Mode NextMode(Mode now, bool nuzlocke) {
  switch (now) {
    case Mode::kNormal: return Mode::kChallenge;
    case Mode::kChallenge: return Mode::kSoulGems;
    case Mode::kSoulGems: return nuzlocke ? Mode::kNuzlocke : Mode::kNormal;
    case Mode::kNuzlocke: break;
  }
  return Mode::kNormal;
}

ModeValues ChangeMode(ModeValues values, Mode to) {
  const Mode from = ModeOf(values);
  SetValue(values, "run_soul_gems", to == Mode::kSoulGems ? "true" : "false");
  SetValue(values, "run_nuzlocke", to == Mode::kNuzlocke ? "true" : "false");
  if (to == Mode::kNormal || (from == Mode::kChallenge && to != Mode::kChallenge)) {
    SetValue(values, "run_team_size", "0");
    SetValue(values, "run_no_healing", "false");
  }
  if (to == Mode::kChallenge && ModeOf(values) == Mode::kNormal) SetValue(values, "run_team_size", std::to_string(kChallengeLimit));
  return values;
}

int NextTeamSize(const ModeValues& values, int step) {
  const Mode mode = ModeOf(values);
  const bool none = mode == Mode::kSoulGems || mode == Mode::kNuzlocke || ValueOf(values, "run_no_healing") == "true";
  const int size = TeamSizeOf(values);
  if (none) return ((size + step) % 7 + 7) % 7;
  if (size == 0) return step > 0 ? 1 : 6;
  return ((size - 1 + step) % 6 + 6) % 6 + 1;
}

ModeValues SetNoHealing(ModeValues values, bool on) {
  const Mode from = ModeOf(values);
  SetValue(values, "run_no_healing", on ? "true" : "false");
  if (from == Mode::kChallenge && ModeOf(values) == Mode::kNormal) SetValue(values, "run_team_size", std::to_string(kChallengeLimit));
  return values;
}

namespace {

std::string WhereToChange(bool german) {
  return german ? " \xC3\x84ndern: Optionen > Spielmodus." : texts::T(" Change it: Options > Game mode.");
}

}  // namespace

std::string TeamFullText(int size, bool german, bool fixed) {
  const std::string most = std::to_string(size), where = fixed ? std::string() : WhereToChange(german);
  if (german) return "H\xC3\xB6" "chstens " + most + (size == 1 ? "" : " verschiedene") + " Skylander pro Level." + where;
  return texts::Fill(texts::T(size == 1 ? "At most %s Skylander per level." : "At most %s different Skylanders per level."), {most}) + where;
}

bool ChallengeUntold(const ModeValues& values, std::string_view text) {
  if (ModeOf(values) != Mode::kChallenge || TeamSizeOf(values) == 0) return false;
  const std::string line = std::string(kChallengeTold) + "=";
  return !text.starts_with(line) && text.find("\n" + line) == std::string_view::npos;
}

std::string ChallengeText(int size, bool german) {
  const std::string most = std::to_string(size);
  if (german) return "Herausforderung ist an: h\xC3\xB6" "chstens " + most + " Skylander pro Level." + WhereToChange(true);
  return texts::Fill(texts::T(size == 1 ? "Challenge is on: at most %s Skylander per level." : "Challenge is on: at most %s Skylanders per level."),
                     {most}) +
         WhereToChange(false);
}

ModePage::ModePage(ModeValues opened, RunState soul_gems, RunState nuzlocke)
    : soul_gems_(std::move(soul_gems)), nuzlocke_(std::move(nuzlocke)), opened_(std::move(opened)) {
  soul_gems_.nuzlocke = false;
  nuzlocke_.nuzlocke = true;
  now_ = Kept(opened_);
}

ModeValues ModePage::Kept(ModeValues values) const {
  const Mode mode = ModeOf(values);
  if (mode == Mode::kSoulGems) return WithRules(std::move(values), soul_gems_);
  if (mode == Mode::kNuzlocke) return WithRules(std::move(values), nuzlocke_);
  return values;
}

bool ModePage::fixed() const {
  if (setup_ || started_) return false;
  return (mode() == Mode::kSoulGems && RunGoes(soul_gems_)) || (mode() == Mode::kNuzlocke && RunGoes(nuzlocke_));
}

bool ModePage::Held(std::string_view name) const { return fixed() && IsRunRule(name, mode() == Mode::kNuzlocke); }

void ModePage::Setup() {
  if (!setup_) before_ = now_;
  setup_ = true;
}

void ModePage::Setup(const ModeValues& code) {
  Setup();
  for (const auto& [name, value] : code) SetValue(now_, name, value);
}

void ModePage::CancelSetup() {
  if (setup_) now_ = before_;
  setup_ = false;
}

void ModePage::Start() {
  if (!setup_) return;
  setup_ = false;
  started_ = true;
}

bool ModePage::On(std::string_view name) const { return ValueOf(now_, name) == "true"; }

int ModePage::Number(std::string_view name) const { return int(run::Number(ValueOf(now_, name))); }

void ModePage::Set(std::string_view name, std::string_view value) {
  if (!Held(name)) SetValue(now_, name, value);
}

void ModePage::SwitchNoHealing() {
  if (!Held("run_no_healing")) now_ = SetNoHealing(now_, !On("run_no_healing"));
}

void ModePage::Take(const ModeValues& values) {
  CancelSetup();
  for (const auto& [name, value] : values) SetValue(now_, name, value);
}

void ModePage::StepMode(bool nuzlocke) {
  const Mode to = NextMode(mode(), nuzlocke);
  now_ = Kept(to == ModeOf(opened_) ? opened_ : ChangeMode(opened_, to));
}

ModeValues ModePage::Changes() const {
  const bool other_mode = ModeOf(opened_) != ModeOf(now_);
  ModeValues out;
  for (const auto& [name, value] : now_) {
    const bool of_mode = name == "run_soul_gems" || name == "run_nuzlocke" || name == "run_team_size" || name == "run_no_healing";
    if (value != ValueOf(opened_, name) || (other_mode && of_mode)) out.emplace_back(name, value);
  }
  return out;
}

bool ModePage::TurnsOn(std::string_view name) const { return On(name) && ValueOf(opened_, name) != "true"; }

std::string ModePage::FileText(std::string_view before) const {
  const ModeValues changes = Changes();
  std::string text(before);
  if (changes.empty()) return text;
  for (const auto& [name, value] : ParseModeFile(before).empty() ? now_ : changes) text = SetModeLine(text, name, value);
  return text;
}

std::string Deal(const std::vector<std::string>& candidates, std::string_view open, std::string_view keep, size_t count,
                 const Random& random) {
  std::string out;
  size_t dealt = 0;
  for (const std::string& name : SplitList(keep)) {
    const bool known = std::any_of(candidates.begin(), candidates.end(),
                                   [&](const std::string& c) { return NameKey(c) == NameKey(name); });
    if (dealt >= count || !known || ListHas(open, name) || ListHas(out, name)) continue;
    out = ListAdd(out, name);
    ++dealt;
  }
  while (dealt < count) {
    // PickReward leaves out what is free; the ones dealt already count as free here.
    std::string taken(open);
    for (const std::string& name : SplitList(out)) taken = ListAdd(taken, name);
    const std::string name = PickReward(candidates, taken, random());
    if (name.empty()) break;
    out = ListAdd(out, name);
    ++dealt;
  }
  return out;
}

namespace {

// Those with a Soul Gem in `game`, the starters left out.
std::vector<std::string> GemHolders(std::string_view game) {
  std::vector<std::string> out;
  std::unordered_set<std::string> seen;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    const std::string_view name = CharacterName(sky);
    if (IsRunCharacter(sky) && HasSoulGem(game, name) && !IsStarter(game, name) && seen.insert(NameKey(name)).second) {
      out.emplace_back(name);
    }
  }
  return out;
}

// Whether a Skylander with a Soul Gem is still missing in a Soul Gem run.
bool GemHolderLeft(const RunState& state, std::string_view game) {
  if (state.nuzlocke) return false;
  const std::string taken = Taken(state);
  const std::vector<std::string> holders = GemHolders(game);
  return std::any_of(holders.begin(), holders.end(), [&](const std::string& name) { return !ListHas(taken, name); });
}

// What a player can choose or buy: first those no Soul Gem brings, the places left go to the ones with a gem. Spyro's
// Adventure has only four without one, so after four levels there was nobody to choose and nothing to buy (a player, 2026-12-26).
std::string DealChoice(const RunState& state, std::string_view game, std::string_view keep, size_t count, const Random& random) {
  const std::string taken = Taken(state);
  std::vector<std::string> candidates = Candidates(state, game);
  const std::string first = Deal(candidates, taken, keep, count, random);
  if (state.nuzlocke || SplitList(first).size() >= count) return first;
  std::string kept = first;
  for (const std::string& name : SplitList(keep)) kept = ListAdd(kept, name);
  for (std::string& name : GemHolders(game)) candidates.push_back(std::move(name));
  return Deal(candidates, taken, kept, count, random);
}

// `count` for the shop without a seller: of `keep` those who still fit (in `game`, not in the run by now), then the missed gems,
// then as ever.
std::string PlainStock(const RunState& state, std::string_view game, std::string_view keep, size_t count,
                       const std::vector<std::string>& missed, const Random& random) {
  std::vector<std::string> known = Candidates(state, game);
  for (std::string& name : GemHolders(game)) known.push_back(std::move(name));
  known.insert(known.end(), missed.begin(), missed.end());
  RunState rest = state;  // with the ones dealt here, so nobody comes twice
  std::string stock;
  const auto add = [&](const std::string& name) {
    stock = ListAdd(stock, name);
    rest.open = ListAdd(rest.open, name);
  };
  const auto left = [&] { return count - std::min(count, SplitList(stock).size()); };
  for (const std::string& name : SplitList(keep)) {
    const bool here = std::any_of(known.begin(), known.end(), [&](const std::string& k) { return NameKey(k) == NameKey(name); });
    if (left() > 0 && here && !ListHas(Taken(rest), name)) add(name);
  }
  if (left() > 0) {
    for (const std::string& name : SplitList(Deal(missed, Taken(rest), {}, left(), random))) add(name);
  }
  if (left() > 0) {
    for (const std::string& name : SplitList(DealChoice(rest, game, {}, left(), random))) add(name);
  }
  return stock;
}

}  // namespace

bool OnlyGemsLeft(const RunState& state, std::string_view game) {
  const std::string taken = Taken(state);
  const std::vector<std::string> candidates = Candidates(state, game);
  return GemHolderLeft(state, game) &&
         std::all_of(candidates.begin(), candidates.end(), [&](const std::string& name) { return ListHas(taken, name); });
}

void RefreshOffer(RunState& state, std::string_view game, const Random& random) {
  if (state.picks == 0) {
    state.offer.clear();
    return;
  }
  state.offer = DealChoice(state, game, state.offer, kOfferSize, random);
  if (state.offer.empty()) state.picks = 0;
}

namespace {

// The story levels of `game` not finished in this run yet.
size_t LevelsLeft(const RunState& state, std::string_view game, const std::vector<std::string>& story) {
  size_t left = 0;
  for (const std::string& name : story) {
    if (IsHubLevel(name)) continue;  // never finished
    left += ListHas(state.done, LevelKey(game, name)) ? 0 : 1;
  }
  return left;
}

// The items by toy id; their variants (the platinum chest, the golden cannon, the legendary hand) are the same item.
constexpr std::pair<uint16_t, std::string_view> kItemExtras[] = {
    {200, "Anvil Rain"},        {201, "Hidden Treasure"}, {202, "Healing Elixir"},
    {203, "Ghost Swords"},      {204, "Time Twister"},    {205, "Sky-Iron Shield"},
    {206, "Winged Boots"},      {207, "Sparx Dragonfly"}, {208, "Dragonfire Cannon"},
    {209, "Scorpion Striker Catapult"},                   {230, "Hand of Fate"},
    {231, "Piggy Bank"},        {232, "Rocket Ram"},      {233, "Tiki Speaky"},
    {3200, "Battle Hammer"},    {3201, "Sky Diamond"},    {3202, "Platinum Sheep"},
    {3203, "Groove Machine"},   {3204, "UFO Hat"},        {3302, "Fiery Forge"},
    {3303, "Arkeyan Crossbow"},
};

// `german`: how the German games begin both words ("Erd-Falle", "Erdkreationskristall"; Imaginators' texts).
struct ElementExtras {
  Element element;
  std::string_view trap, crystal, german;
};
// texts: 1, 2
constexpr ElementExtras kElementExtras[] = {
    {Element::kMagic, "Magic Trap", "Magic Creation Crystal", "Magie"},
    {Element::kWater, "Water Trap", "Water Creation Crystal", "Wasser"},
    {Element::kAir, "Air Trap", "Air Creation Crystal", "Luft"},
    {Element::kUndead, "Undead Trap", "Undead Creation Crystal", "Gespenster"},
    {Element::kTech, "Tech Trap", "Tech Creation Crystal", "Technologie"},
    {Element::kFire, "Fire Trap", "Fire Creation Crystal", "Feuer"},
    {Element::kEarth, "Earth Trap", "Earth Creation Crystal", "Erd"},
    {Element::kLife, "Life Trap", "Life Creation Crystal", "Lebens"},
    {Element::kDark, "Dark Trap", "Dark Creation Crystal", "Schatten"},
    {Element::kLight, "Light Trap", "Light Creation Crystal", "Licht"},
    {Element::kKaos, "Kaos Trap", "", "Kaos"},
};

// Gold and speed first, what fights for the player later, healing last. A game's own new items come in between.
constexpr std::string_view kSpyroExtras[] = {
    "Hidden Treasure", "Winged Boots",    "Anvil Rain",   "Sparx Dragonfly",
    "Ghost Swords",    "Sky-Iron Shield", "Time Twister", "Healing Elixir",
};
constexpr std::string_view kGiantsExtras[] = {
    "Hidden Treasure",   "Winged Boots",    "Anvil Rain",   "Sparx Dragonfly", "Ghost Swords", "Scorpion Striker Catapult",
    "Dragonfire Cannon", "Sky-Iron Shield", "Time Twister", "Healing Elixir",
};
constexpr std::string_view kSwapForceExtras[] = {
    "Hidden Treasure",   "Sky Diamond",       "Winged Boots",   "UFO Hat",
    "Anvil Rain",        "Fiery Forge",       "Sparx Dragonfly", "Ghost Swords",
    "Scorpion Striker Catapult", "Battle Hammer", "Dragonfire Cannon", "Sky-Iron Shield",
    "Groove Machine",    "Time Twister",      "Platinum Sheep", "Arkeyan Crossbow",
    "Healing Elixir",
};
// The traps by the order the villains appear in (the number in the game's villain list, character/Init_Setup): air, earth,
// tech, fire, ..., Kaos in the last level. Tech long before Time Town, whose texts have a gate for Dr. Krankcase.
constexpr std::string_view kTrapTeamExtras[] = {
    "Air Trap",        "Earth Trap",       "Hidden Treasure", "Tech Trap",      "Fire Trap",       "Winged Boots",
    "Magic Trap",      "Undead Trap",      "Piggy Bank",      "Dark Trap",      "Light Trap",      "Anvil Rain",
    "Sky Diamond",     "Kaos Trap",        "Sparx Dragonfly", "Ghost Swords",   "Battle Hammer",   "Tiki Speaky",
    "Scorpion Striker Catapult", "Dragonfire Cannon", "Fiery Forge", "Arkeyan Crossbow", "Rocket Ram", "Sky-Iron Shield",
    "Groove Machine",  "Time Twister",     "Platinum Sheep",  "UFO Hat",        "Hand of Fate",    "Healing Elixir",
};
constexpr std::string_view kSuperChargersExtras[] = {
    "Hidden Treasure", "Sky Diamond",      "Piggy Bank",      "Winged Boots",   "Anvil Rain",      "Sky-Iron Shield",
    "Ghost Swords",    "Battle Hammer",    "Healing Elixir",  "Platinum Sheep", "Tiki Speaky",     "Rocket Ram",
    "Scorpion Striker Catapult", "Dragonfire Cannon", "Time Twister", "Fiery Forge", "Hand of Fate", "Arkeyan Crossbow",
    "Groove Machine",  "Sparx Dragonfly",  "UFO Hat",
};
// The crystals and the chests first: the older games' items only bring gold here.
constexpr std::string_view kImaginatorsExtras[] = {
    "Hidden Treasure",        "Magic Creation Crystal", "Bronze Mystery Chest",  "Water Creation Crystal",
    "Winged Boots",           "Fire Creation Crystal",  "Life Creation Crystal", "Silver Mystery Chest",
    "Earth Creation Crystal", "Air Creation Crystal",   "Gold Mystery Chest",    "Tech Creation Crystal",
    "Undead Creation Crystal", "Light Creation Crystal", "Dark Creation Crystal", "Blue Chest",
    "Anvil Rain",             "Sparx Dragonfly",        "Ghost Swords",          "Sky-Iron Shield",
    "Time Twister",           "Healing Elixir",         "Dragonfire Cannon",     "Scorpion Striker Catapult",
    "Sky Diamond",            "Battle Hammer",          "Fiery Forge",           "Groove Machine",
    "Platinum Sheep",         "Arkeyan Crossbow",       "Piggy Bank",            "Tiki Speaky",
    "Rocket Ram",             "Hand of Fate",           "UFO Hat",
};

bool IsCrystal(std::string_view extra) { return extra.ends_with(" Creation Crystal"); }

bool HasCrystal(const RunState& state) {
  return std::any_of(std::begin(kElementExtras), std::end(kElementExtras),
                     [&](const ElementExtras& e) { return ListHas(state.extras, e.crystal); });
}

bool InOrder(std::string_view game, std::string_view extra) {
  const auto order = ExtraOrder(game);
  return !extra.empty() && std::find(order.begin(), order.end(), extra) != order.end();
}

// The next ones locked in `game` are free from now on: this level's share of what is left, with `levels_left` levels to go
// (this one counted). `can` as in FinishExtras.
std::vector<std::string> FreeExtras(RunState& state, std::string_view game, size_t levels_left,
                                    const std::unordered_set<std::string>& can) {
  std::vector<std::string> freed;
  size_t left = 0;
  for (const std::string_view extra : ExtraOrder(game)) left += ListHas(state.extras, extra) ? 0 : 1;
  const size_t count = RewardCount(left, std::max<size_t>(levels_left, 1));
  // Which crystal comes first is the player's choice, not the list's: none before that, but with the last level.
  const bool crystals = HasCrystal(state) || count == left;
  for (const bool only_can : {true, false}) {
    for (const std::string_view extra : ExtraOrder(game)) {
      if (freed.size() >= count) return freed;
      if (ListHas(state.extras, extra) || (!crystals && IsCrystal(extra))) continue;
      if (only_can && !can.empty() && !can.contains(NameKey(extra))) continue;
      state.extras = ListAdd(state.extras, extra);
      freed.emplace_back(extra);
    }
  }
  return freed;
}

}  // namespace

std::string_view ExtraOf(const SkylanderInfo& sky) {
  if (sky.category == "Items") {
    for (const auto& [id, name] : kItemExtras) {
      if (id == sky.id) return name;
    }
    for (const std::string_view chest : {"Bronze Mystery Chest", "Silver Mystery Chest", "Gold Mystery Chest", "Blue Chest"}) {
      if (sky.name.starts_with(chest)) return chest;
    }
    return {};
  }
  const bool trap = sky.category == "Traps";
  // The unreleased crystals too ("Corrupted Air Acorn 1").
  if (!trap && sky.category != "Creation Crystals" && (sky.id < 680 || sky.id > 689)) return {};
  const Element element = trap ? TrapElement(sky) : FigureElement(sky);
  for (const ElementExtras& e : kElementExtras) {
    if (e.element == element) return trap ? e.trap : e.crystal;
  }
  return {};
}

std::string ExtraName(std::string_view extra, bool german) {
  for (const ElementExtras& e : kElementExtras) {
    if (!german || extra.empty()) break;
    if (extra == e.trap) return std::string(e.german) + "-Falle";
    if (extra == e.crystal) return std::string(e.german) + "kreationskristall";
  }
  return german ? std::string(extra) : texts::T(std::string(extra));
}

std::vector<std::string> ExtrasTold(const std::vector<std::string>& extras,
                                    const std::function<std::string(const std::string&)>& name, bool german) {
  std::vector<std::string> told, traps, crystals, items;
  for (const std::string& extra : extras) {
    (IsCrystal(extra) ? crystals : extra.ends_with(" Trap") ? traps : items).push_back(extra);
  }
  const auto tell = [&](const std::vector<std::string>& some, size_t by_name, const char* en, const char* de) {
    if (some.size() > by_name) {
      told.push_back(std::to_string(some.size()) + " " + texts::Pick(german, en, de));
      return;
    }
    for (const std::string& extra : some) told.push_back(name(extra));
  };
  const size_t few = extras.size() <= 2 ? 2 : 1;
  tell(crystals, 2, "creation crystals", "Kreationskristalle");
  tell(traps, 2, "traps", "Fallen");
  tell(items, few, "magic items", "magische Objekte");
  return told;
}

std::span<const std::string_view> ExtraOrder(std::string_view game) {
  switch (GameRank(game)) {
    case 0: return kSpyroExtras;
    case 1: return kGiantsExtras;
    case 2: return kSwapForceExtras;
    case 3: return kTrapTeamExtras;
    case 4: return kSuperChargersExtras;
    case 5: return kImaginatorsExtras;
    default: return {};
  }
}

bool ExtraLocked(const RunState& state, std::string_view game, std::string_view extra) {
  if (!InOrder(game, extra) || ListHas(state.extras, extra)) return false;
  return !IsCrystal(extra) || HasCrystal(state);
}

std::vector<std::string> FinishExtras(RunState& state, std::string_view game, std::string_view level,
                                      const std::vector<std::string>& story, const std::unordered_set<std::string>& can) {
  if (game.empty() || !FirstFinish(game, level, state.done)) return {};
  // A game that doesn't tell its levels: one each.
  return FreeExtras(state, game, story.empty() ? ExtraOrder(game).size() : LevelsLeft(state, game, story), can);
}

bool CatchUpExtras(RunState& state, std::string_view game, const std::vector<std::string>& story,
                   const std::unordered_set<std::string>& can) {
  const std::string prefix = LevelKey(game, {});
  std::vector<std::string> levels;
  RunState then = state;  // the run before them
  then.done.clear();
  for (const std::string& level : SplitList(state.done)) {
    if (level.starts_with(prefix)) {
      levels.push_back(level.substr(prefix.size()));
    } else {
      then.done = ListAdd(then.done, level);
    }
  }
  if (game.empty() || levels.empty()) return false;
  if (!story.empty() && LevelsLeft(state, game, story) == 0) return !FreeExtras(state, game, 1, can).empty();
  if (!state.extras.empty()) return false;
  for (const std::string& level : levels) {
    FinishExtras(then, game, level, story, can);
    then.done = ListAdd(then.done, LevelKey(game, level));
  }
  state.extras = then.extras;
  return !state.extras.empty();
}

bool FirstCrystal(RunState& state, std::string_view game, std::string_view extra) {
  if (!IsCrystal(extra) || !InOrder(game, extra) || HasCrystal(state)) return false;
  state.extras = ListAdd(state.extras, extra);
  return true;
}

namespace {

constexpr std::pair<uint16_t, std::string_view> kAdventurePacks[] = {
    {300, "Dragon's Peak"},     {301, "Empire of Ice"},      {302, "Pirate Seas"},
    {303, "Darklight Crypt"},   {305, "Mirror of Mystery"},  {306, "Nightmare Express"},
    {307, "Sunscraper Spire"},  {308, "Midnight Museum"},    {310, "Gryphon Park Observatory"},
    {311, "Enchanted Elven Forest"},                         {3300, "Sheep Wreck Island"},
    {3301, "Tower of Time"},
};
// In the order they open by levels.
constexpr std::string_view kFirstPacks[] = {"Pirate Seas", "Darklight Crypt", "Empire of Ice", "Dragon's Peak"};
constexpr std::string_view kSwapForcePacks[] = {"Sheep Wreck Island", "Tower of Time"};
constexpr std::string_view kTrapTeamPacks[] = {"Mirror of Mystery", "Nightmare Express", "Midnight Museum",
                                               "Sunscraper Spire"};
constexpr std::string_view kImaginatorsPacks[] = {"Gryphon Park Observatory", "Enchanted Elven Forest"};

// One of `game`'s packs that isn't in the stock and not bought yet; empty: none left.
std::string DrawPack(const RunState& state, std::string_view game, const Random& random) {
  std::vector<std::string_view> left;
  for (const std::string_view pack : PacksOf(game)) {
    if (!ListHas(state.bought, pack) && !ListHas(state.shop, pack)) left.push_back(pack);
  }
  return left.empty() ? std::string() : std::string(left[random() % left.size()]);
}

// A new stock gives one place to a pack: the last one that isn't the seller's own element, or he would have none of it.
void PutPack(RunState& state, std::string_view game, const Random& random) {
  std::string pack = DrawPack(state, game, random);
  if (pack.empty()) return;
  std::vector<std::string> stock = SplitList(state.shop);
  if (stock.size() < kShopSize) {
    stock.push_back(std::move(pack));
  } else {
    size_t place = stock.size() - 1;
    for (size_t i = stock.size(); !state.theme.empty() && i-- > 0;) {
      if (ElementName(ElementOfCharacter(stock[i])) == state.theme) continue;
      place = i;
      break;
    }
    stock[place] = std::move(pack);
  }
  state.shop.clear();
  for (const std::string& name : stock) state.shop = ListAdd(state.shop, name);
}

}  // namespace

PackWay PackWayOf(int setting, bool shop) {
  if (setting == int(PackWay::kShop)) return shop ? PackWay::kShop : PackWay::kLevels;
  return setting == int(PackWay::kLevels) || setting == int(PackWay::kStory) ? PackWay(setting) : PackWay::kOpen;
}

int NextPackWay(int setting, int step, bool shop) {
  constexpr int kWays = 4;
  int next = int(PackWayOf(setting, shop));
  do {
    next = ((next + step) % kWays + kWays) % kWays;
  } while (!shop && next == int(PackWay::kShop));
  return next;
}

std::string_view PackOf(const SkylanderInfo& sky) {
  if (sky.category != "Items") return {};
  for (const auto& [id, name] : kAdventurePacks) {
    if (id == sky.id) return name;
  }
  return {};
}

bool IsPack(std::string_view name) {
  return std::any_of(std::begin(kAdventurePacks), std::end(kAdventurePacks), [&](const auto& pack) { return pack.second == name; });
}

std::span<const std::string_view> PacksOf(std::string_view game) {
  if (game == "Spyro's Adventure" || game == "Giants") return kFirstPacks;
  if (game == "Swap Force") return kSwapForcePacks;
  if (game == "Trap Team") return kTrapTeamPacks;
  if (game == "Imaginators") return kImaginatorsPacks;
  return {};
}

uint32_t PackOpensIn(const RunState& state, std::string_view game, std::string_view pack) {
  const auto packs = PacksOf(game);
  const auto it = std::find(packs.begin(), packs.end(), pack);
  if (it == packs.end()) return 0;
  const std::string prefix = LevelKey(game, {});
  uint32_t levels = 0;
  for (const std::string& level : SplitList(state.done)) levels += level.starts_with(prefix) ? 1 : 0;
  const uint32_t needs = uint32_t(it - packs.begin() + 1) * kPackEvery;
  return levels >= needs ? 0 : needs - levels;
}

PackWay PackWayNow(const RunState& state, std::string_view game, PackWay way, const std::vector<std::string>& story) {
  return !story.empty() && LevelsLeft(state, game, story) == 0 ? PackWay::kOpen : way;
}

bool PackLocked(const RunState& state, std::string_view game, std::string_view pack, PackWay way,
                const std::vector<std::string>& story) {
  const auto packs = PacksOf(game);
  // A bought one stays the player's, whatever the way becomes.
  if (std::find(packs.begin(), packs.end(), pack) == packs.end() || ListHas(state.bought, pack)) return false;
  switch (PackWayNow(state, game, way, story)) {
    case PackWay::kOpen: return false;
    case PackWay::kShop: return true;
    case PackWay::kLevels: return PackOpensIn(state, game, pack) > 0;
    // A game that doesn't tell its levels: nobody would know when.
    case PackWay::kStory: return !story.empty();
  }
  return false;
}

std::vector<std::string> LockedPacks(const RunState& state, std::string_view game, PackWay way,
                                     const std::vector<std::string>& story) {
  std::vector<std::string> out;
  for (const std::string_view pack : PacksOf(game)) {
    if (PackLocked(state, game, pack, way, story)) out.emplace_back(pack);
  }
  return out;
}

void RefreshPacks(RunState& state, std::string_view game, PackWay way, const Random& random) {
  if (game.empty()) return;
  const auto packs = PacksOf(game);
  std::vector<std::string> stock = SplitList(state.shop);
  state.shop.clear();
  size_t gone = 0;
  for (const std::string& name : stock) {
    const bool stays = !IsPack(name) || (way == PackWay::kShop && !ListHas(state.bought, name) &&
                                         std::find(packs.begin(), packs.end(), name) != packs.end());
    if (stays) state.shop = ListAdd(state.shop, name);
    else ++gone;
  }
  if (gone == 0 || way != PackWay::kShop) return;
  if (const std::string pack = DrawPack(state, game, random); !pack.empty()) state.shop = ListAdd(state.shop, pack);
}

std::vector<std::string> FinishLevel(RunState& state, std::string_view game, std::string_view level,
                                     const std::vector<std::string>& story, const RunRules& rules, const Random& random) {
  std::vector<std::string> freed;
  if (game.empty() || !FirstFinish(game, level, state.done)) return freed;
  // The ones still locked, spread over the story levels not done yet (this one counted).
  const std::vector<std::string> candidates = Candidates(state, game);
  const std::string taken = Taken(state);
  size_t left = 0;
  for (const std::string& name : candidates) left += ListHas(taken, name) ? 0 : 1;
  const size_t levels_left = LevelsLeft(state, game, story);
  const size_t count =
      // A Nuzlocke run brings one per level, as Pokemon's one catch per area; by Soul Gems it goes as in a Soul Gem run.
      story.empty() || (state.nuzlocke && !state.gems) ? std::min<size_t>(left, 1)
                                                       : RewardCount(left, std::max<size_t>(levels_left, 1));
  // Choices not made yet stay open and count among the Skylanders still to come.
  // With nobody left but those with a Soul Gem a level still brings one choice.
  const size_t choices = !rules.pick   ? 0
                         : count == 0  ? (GemHolderLeft(state, game) ? 1 : 0)
                         : rules.random ? std::min<size_t>(count, 1)
                                        : count;
  for (size_t i = choices; rules.random && i < count; ++i) {
    const std::string name = PickReward(candidates, Taken(state), random());
    if (name.empty()) break;
    state.open = ListAdd(state.open, name);
    freed.push_back(name);
  }
  state.done = ListAdd(state.done, LevelKey(game, level));
  // This game's starters stay free later (WithStarters); a Nuzlocke run has none.
  if (!state.nuzlocke) state.open = WithStarters(state.open, game);
  state.picks = uint32_t(std::min<size_t>(state.picks + choices, 99));
  RefreshOffer(state, game, random);
  if (rules.shop) {
    state.coins = std::min(state.coins + kCoinsLevel, kMaxCoins);
    const std::vector<std::string> missed =
        rules.missed ? MissedGems(state, game, rules.gem_random) : std::vector<std::string>();
    if (rules.seller) {
      DealWares(state, game, random, missed);
    } else {
      state.shop = PlainStock(state, game, {}, kShopSize, missed, random);
      state.theme.clear();
    }
    if (rules.packs && PackWayNow(state, game, PackWay::kShop, story) == PackWay::kShop) PutPack(state, game, random);
  }
  return freed;
}

bool ComeBack(RunState& state, std::string_view name) {
  if (!state.nuzlocke || !ListHas(state.fallen, name)) return false;
  std::string character;
  for (const std::string& item : SplitList(state.fallen)) {
    if (NameKey(item) == NameKey(name)) character = item;  // the list's own spelling
  }
  state.fallen = Without(state.fallen, name);
  state.open = ListAdd(state.open, character);
  const auto drop = [](std::string& list, const auto& gone) {
    std::string rest;
    for (const std::string& item : SplitList(list)) {
      if (!gone(item)) rest = ListAdd(rest, item);
    }
    list = std::move(rest);
  };
  drop(state.away, [&](const std::string& item) { return NameKey(AwayName(item, {})) == NameKey(name); });
  const auto its = [&](std::string_view life) {
    return NameKey(life) == NameKey(name) || std::any_of(Lives().begin(), Lives().end(), [&](const Life& l) {
             return NameKey(l.name) == NameKey(life) && NameKey(l.character) == NameKey(name);
           });
  };
  drop(state.versions, [&](const std::string& item) { return its(AwayName(item, {})); });
  drop(state.graves, [&](const std::string& item) { return its(std::string_view(item).substr(0, item.find('|'))); });
  return true;
}

namespace {

// In RunState::stars, once a run counts the stars of a game: every star from then on is new. No level has an empty name.
std::string StarsCounted(std::string_view game) { return LevelKey(game, {}) + ":1"; }

size_t LevelsDone(const RunState& state, std::string_view game) {
  const std::vector<std::string> done = SplitList(state.done);
  return size_t(std::count_if(done.begin(), done.end(), [prefix = LevelKey(game, {})](const std::string& level) {
    return level.starts_with(prefix);
  }));
}

}  // namespace

StarGain TakeStars(RunState& state, std::string_view game, std::string_view level, uint32_t stars, uint32_t all,
                   const StarRules& rules, const Random& random) {
  StarGain out;
  stars &= all;
  if (game.empty() || level.empty() || stars == 0) return out;
  const std::string key = LevelKey(game, level);
  std::string rest;
  uint32_t before = 0;
  for (const std::string& item : SplitList(state.stars)) {
    const size_t colon = item.rfind(':');
    if (colon != std::string::npos && NameKey(item.substr(0, colon)) == NameKey(key)) {
      before |= Number(std::string_view(item).substr(colon + 1)) & all;
    } else {
      rest += (rest.empty() ? "" : ";") + item;
    }
  }
  const uint32_t fresh = stars & ~before, now = stars | before;
  if (fresh == 0) return out;
  state.stars = rest + (rest.empty() ? "" : ";") + key + ":" + std::to_string(now);
  // Other levels finished before: TakeSavedStars has to note their old stars first.
  if (LevelsDone(state, game) <= 1 && !ListHas(state.stars, StarsCounted(game))) {
    state.stars = ListAdd(state.stars, StarsCounted(game));
  }
  out.fresh = uint32_t(std::popcount(fresh));
  out.all = now == all;
  if (rules.shards) {
    const uint32_t had = state.coins;
    state.coins = std::min(state.coins + out.fresh * kCoinsStar + (out.all ? kCoinsAllStars : 0), kMaxCoins);
    out.coins = state.coins - had;
  }
  if (!rules.more || !out.all) return out;
  if (const std::vector<std::string> fallen = SplitList(state.fallen); state.nuzlocke && !fallen.empty()) {
    if (ComeBack(state, fallen.back())) out.back = fallen.back();
  } else {
    state.picks = std::min<uint32_t>(state.picks + 1, 99);
    RefreshOffer(state, game, random);  // nobody left: no choice either
  }
  return out;
}

SavedStars TakeSavedStars(RunState& state, std::string_view game, const std::vector<LevelStars>& save, const StarRules& rules,
                          const Random& random) {
  SavedStars out;
  if (game.empty()) return out;
  const size_t done = LevelsDone(state, game);
  const bool older = !ListHas(state.stars, StarsCounted(game)) && done > 1;
  const std::vector<std::string> counted = SplitList(state.stars);
  for (const LevelStars& level : save) {
    if (!ListHas(state.done, LevelKey(game, level.level))) continue;
    const std::string key = NameKey(LevelKey(game, level.level));
    // A level that was finished with the stars counted already has its entry.
    const bool past = older && std::none_of(counted.begin(), counted.end(), [&](const std::string& item) {
                        return NameKey(item.substr(0, item.rfind(':'))) == key;
                      });
    const uint32_t picks = state.picks;
    StarGain got = TakeStars(state, game, level.level, level.stars, level.all, past ? StarRules{} : rules, random);
    if (past) continue;
    out.fresh += got.fresh;
    out.coins += got.coins;
    if (!got.back.empty()) out.back.push_back(std::move(got.back));
    out.more = out.more || (state.picks > picks && !state.offer.empty());
  }
  if (done > 0 && !ListHas(state.stars, StarsCounted(game))) state.stars = ListAdd(state.stars, StarsCounted(game));
  return out;
}

bool TakeOffer(RunState& state, std::string_view game, std::string_view name, const Random& random) {
  // One that came free in the meantime (a Soul Gem) must not use the choice up; RefreshOffer replaces it.
  if (state.picks == 0 || !ListHas(state.offer, name) || ListHas(Taken(state), name)) return false;
  for (const std::string& offered : SplitList(state.offer)) {
    // The list's own spelling, whatever the caller's.
    if (NameKey(offered) == NameKey(name)) state.open = ListAdd(state.open, offered);
  }
  --state.picks;
  state.offer.clear();
  RefreshOffer(state, game, random);
  return true;
}

bool DeclineOffer(RunState& state, std::string_view game, const Random& random, bool shop) {
  if (state.picks == 0) return false;
  --state.picks;
  if (shop) state.coins = std::min(state.coins + kCoinsDeclined, kMaxCoins);
  state.offer.clear();
  RefreshOffer(state, game, random);
  return true;
}

bool Buy(RunState& state, std::string_view name) {
  if (!ListHas(state.shop, name) || state.coins < kShopPrice || ListHas(Taken(state), name)) return false;
  std::string stock;
  for (const std::string& item : SplitList(state.shop)) {
    if (NameKey(item) != NameKey(name)) stock = ListAdd(stock, item);
    else if (IsPack(item)) state.bought = ListAdd(state.bought, item);
    else state.open = ListAdd(state.open, item);
  }
  state.shop = std::move(stock);
  state.coins -= kShopPrice;
  return true;
}

const SellerTheme* ThemeOf(Element element) {
  for (const SellerTheme& theme : kSellerThemes) {
    if (theme.element == element) return &theme;
  }
  return nullptr;
}

const SellerTheme* ThemeNamed(std::string_view element) {
  if (element.empty()) return nullptr;
  for (const SellerTheme& theme : kSellerThemes) {
    if (ElementName(theme.element) == element) return &theme;
  }
  return nullptr;
}

namespace {

struct Ware {
  std::string name;
  Element element;
};

// What the seller can have in `game` for this run: `gems` with a Soul Gem in the game, `others` without one.
// `missed` among the gems, whoever comes out of them.
void WaresOf(const RunState& state, std::string_view game, const std::vector<std::string>& missed, std::vector<Ware>& gems,
             std::vector<Ware>& others) {
  std::vector<std::string> names = Candidates(state, game);
  if (!state.nuzlocke) {
    // RewardCandidates leaves out those with a Soul Gem in the game.
    for (std::string& name : GemHolders(game)) names.push_back(std::move(name));
  }
  const std::string taken = Taken(state);
  for (const std::string& name : names) {
    if (ListHas(taken, name)) continue;
    const bool gem = HasSoulGem(game, name) || std::find(missed.begin(), missed.end(), name) != missed.end();
    (gem ? gems : others).push_back({name, ElementOfCharacter(name)});
  }
}

// Adds up to `count` of `pool` to `stock`, only of the elements `fits` lets in.
template <typename F>
void AddWares(std::vector<std::string>& stock, const std::vector<Ware>& pool, size_t count, const Random& random, F&& fits) {
  std::vector<std::string> names;
  for (const Ware& ware : pool) {
    if (fits(ware.element)) names.push_back(ware.name);
  }
  std::string taken;
  for (const std::string& name : stock) taken = ListAdd(taken, name);
  for (; count > 0; --count) {
    const std::string name = PickReward(names, taken, random());
    if (name.empty()) return;
    taken = ListAdd(taken, name);
    stock.push_back(name);
  }
}

}  // namespace

void DealWares(RunState& state, std::string_view game, const Random& random, const std::vector<std::string>& missed) {
  state.shop.clear();
  state.theme.clear();
  std::vector<Ware> gems, others, early;
  WaresOf(state, game, missed, gems, others);
  for (const Ware& ware : gems) {
    if (std::find(missed.begin(), missed.end(), ware.name) != missed.end()) early.push_back(ware);
  }
  // The themes there is something for.
  const std::vector<Ware>& first = !early.empty() ? early : gems.empty() ? others : gems;
  std::vector<const SellerTheme*> themes;
  for (const SellerTheme& theme : kSellerThemes) {
    if (std::any_of(first.begin(), first.end(), [&](const Ware& ware) { return ware.element == theme.element; })) {
      themes.push_back(&theme);
    }
  }
  std::vector<std::string> stock;
  const SellerTheme* theme = themes.empty() ? nullptr : themes[random() % themes.size()];
  if (theme) {
    state.theme = std::string(ElementName(theme->element));
    const size_t count = theme->least + random() % (theme->most - theme->least + 1u);
    AddWares(stock, first, count, random, [&](Element element) { return element == theme->element; });
  }
  // The rest of another element; of any when there is nothing else.
  const auto other = [&](Element element) { return !theme || element != theme->element; };
  const auto any = [](Element) { return true; };
  AddWares(stock, early, kShopSize - stock.size(), random, any);
  AddWares(stock, gems, kShopSize - stock.size(), random, other);
  AddWares(stock, others, kShopSize - stock.size(), random, other);
  AddWares(stock, gems, kShopSize - stock.size(), random, any);
  AddWares(stock, others, kShopSize - stock.size(), random, any);
  // The theme's wares aren't always the first ones.
  if (!stock.empty()) std::rotate(stock.begin(), stock.begin() + std::ptrdiff_t(random() % stock.size()), stock.end());
  for (const std::string& name : stock) state.shop = ListAdd(state.shop, name);
}

void RefreshWares(RunState& state, std::string_view game, const Random& random, const std::vector<std::string>& missed) {
  std::vector<std::string> before = SplitList(state.shop);
  // The adventure packs keep their places (RefreshPacks looks after them).
  std::vector<std::string> packs;
  std::copy_if(before.begin(), before.end(), std::back_inserter(packs), IsPack);
  std::erase_if(before, IsPack);
  if (before.empty() || game.empty()) return;
  std::vector<Ware> gems, others;
  WaresOf(state, game, missed, gems, others);
  std::vector<std::string> stock;
  size_t without = 0;
  for (const std::string& name : before) {
    const auto same = [&](const Ware& ware) { return NameKey(ware.name) == NameKey(name); };
    // One without a Soul Gem here may stay only on a place there is no Soul Gem for.
    if (std::any_of(gems.begin(), gems.end(), same)) {
      stock.push_back(name);
    } else if (gems.size() + without < before.size() && std::any_of(others.begin(), others.end(), same)) {
      stock.push_back(name);
      ++without;
    }
  }
  const auto any = [](Element) { return true; };
  AddWares(stock, gems, before.size() - stock.size(), random, any);
  AddWares(stock, others, before.size() - stock.size(), random, any);
  stock.insert(stock.end(), packs.begin(), packs.end());
  state.shop.clear();
  for (const std::string& name : stock) state.shop = ListAdd(state.shop, name);
}

void RefreshShop(RunState& state, std::string_view game, const Random& random, const std::vector<std::string>& missed) {
  std::vector<std::string> before = SplitList(state.shop), packs;
  std::copy_if(before.begin(), before.end(), std::back_inserter(packs), IsPack);
  std::erase_if(before, IsPack);
  if (before.empty() || game.empty()) return;
  std::string keep;
  for (const std::string& name : before) keep = ListAdd(keep, name);
  state.shop = PlainStock(state, game, keep, before.size(), missed, random);
  for (const std::string& pack : packs) state.shop = ListAdd(state.shop, pack);
}

void Teams::Follow(std::string_view level, uint32_t visit) {
  if (followed_ && level == level_ && visit == visit_) return;
  followed_ = true;
  visit_ = visit;
  level_ = level;
  for (auto& team : teams_) team.clear();
}

bool Teams::InPlay() const { return !IsHubLevel(level_); }

bool Teams::Refuses(uint32_t user, std::string_view key, size_t size) const {
  if (size == 0 || user >= kPlayers || key.empty() || !InPlay()) return false;
  const std::vector<std::string>& team = teams_[user];
  if (std::find(team.begin(), team.end(), key) != team.end()) return false;
  return team.size() >= size;
}

bool Teams::Add(uint32_t user, std::string_view key) {
  if (user >= kPlayers || key.empty() || !InPlay()) return false;
  std::vector<std::string>& team = teams_[user];
  if (std::find(team.begin(), team.end(), key) != team.end()) return false;
  team.emplace_back(key);
  return true;
}

size_t Teams::Count(uint32_t user) const { return user < kPlayers ? teams_[user].size() : 0; }

bool CrystalLocked(bool has_class, const std::vector<std::string>& class_senseis,
                   const std::unordered_set<std::string>& open) {
  if (!has_class || class_senseis.empty()) return false;
  return std::none_of(class_senseis.begin(), class_senseis.end(),
                      [&open](const std::string& sensei) { return open.contains(NameKey(sensei)); });
}

}  // namespace skylanders::portal::run
