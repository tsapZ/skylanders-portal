#include "portal/run_logic.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <iterator>
#include <utility>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"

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
  return left.empty() ? std::string() : *left[random % left.size()];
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
    if (line.starts_with("seed=")) state.seed = Number(line.substr(5));
    if (line.starts_with("gems=")) state.gems = std::string(line.substr(5));
    if (line.starts_with("fallen=")) state.fallen = std::string(line.substr(7));
    if (line.starts_with("graves=")) state.graves = std::string(line.substr(7));
    if (line.starts_with("packs=")) state.packs = std::string(line.substr(6));
    if (line.starts_with("starters=")) state.starters = std::min<uint32_t>(Number(line.substr(9)), 99);
    if (line.starts_with("redrawn=")) state.redrawn = std::min<uint32_t>(Number(line.substr(8)), 99);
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
  if (state.seed) out += "seed=" + std::to_string(state.seed) + "\n";
  if (!state.gems.empty()) out += "gems=" + state.gems + "\n";
  if (!state.fallen.empty()) out += "fallen=" + state.fallen + "\n";
  if (!state.graves.empty()) out += "graves=" + state.graves + "\n";
  if (!state.packs.empty()) out += "packs=" + state.packs + "\n";
  if (state.starters) out += "starters=" + std::to_string(state.starters) + "\n";
  if (state.redrawn) out += "redrawn=" + std::to_string(state.redrawn) + "\n";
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
const std::vector<std::pair<std::string, int>>& HomeGames() {
  static const std::vector<std::pair<std::string, int>> homes = [] {
    std::vector<std::string> not_run = {NameKey("Hammer Slam Bowser"), NameKey("Turbo Charge Donkey Kong")};
    for (const SkylanderInfo& sky : AllSkylanders()) {
      for (const std::string_view kind : {"Vehicles", "Vehicle Variants"}) {
        if (sky.category == kind) not_run.push_back(NameKey(CharacterName(sky)));
      }
    }
    std::vector<std::pair<std::string, int>> out;
    for (const SkylanderInfo& sky : AllSkylanders()) {
      if (!IsRunCategory(sky.category)) continue;
      const std::string key = NameKey(CharacterName(sky));
      const int rank = GameRank(sky.game);
      if (key.empty() || rank < 0 || std::find(not_run.begin(), not_run.end(), key) != not_run.end()) continue;
      auto it = std::find_if(out.begin(), out.end(), [&](const auto& h) { return h.first == key; });
      if (it == out.end()) out.emplace_back(key, rank);
      else it->second = std::min(it->second, rank);
    }
    return out;
  }();
  return homes;
}

int HomeRank(std::string_view character) {
  const std::string key = NameKey(character);
  for (const auto& [k, rank] : HomeGames()) {
    if (k == key) return rank;
  }
  return -1;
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

bool HasSoulGem(std::string_view game, std::string_view character) {
  const int rank = GameRank(game);
  if (rank < 0 || HomeRank(character) != rank || IsMini(character)) return false;
  if (rank == 0) {
    const std::string key = NameKey(character);
    // Theirs are in Level_019, Level_006, Level_034 and Level_014; see the header for why they count as none here.
    // Dark Spyro has none; CharacterName names its figure Spyro, a starter.
    for (const std::string_view none : {"bash", "zap", "drobot", "boomer"}) {
      if (key == none) return false;
    }
  }
  return true;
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

std::vector<std::string> GemSkylanders(std::string_view game) {
  std::vector<std::string> out;
  const int rank = GameRank(game);
  if (rank < 0) return out;
  for (const std::string& name : RunCharacters()) {
    // Every character Spyro's Adventure brought has one, HasSoulGem's four exceptions too.
    if (!HasSoulGem(game, name) && (rank != 0 || HomeRank(name) != 0 || IsMini(name))) continue;
    out.push_back(name);
  }
  return out;
}

namespace {

// A shuffle that is the same with every compiler (std::shuffle and the distributions aren't): SplitMix64.
void Shuffle(std::vector<std::string>& list, uint64_t& state) {
  for (size_t i = list.size(); i > 1; --i) {
    uint64_t z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    std::swap(list[i - 1], list[size_t((z ^ (z >> 31)) % i)]);
  }
}

}  // namespace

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

void SeedGems(RunState& state, const Random& draw) {
  while (state.seed == 0) {
    state.seed = draw();
    if (state.seed == 0) continue;
    // The switch came on in the middle of a run: who is in it by a Soul Gem came out of the own one.
    for (const std::string_view g : kGameOrder) {
      for (const std::string& name : SplitList(state.open)) {
        if (HasSoulGem(g, name) && !IsStarter(g, name)) state.gems = ListAdd(state.gems, LevelKey(g, name));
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
    if (ListHas(state.gems, LevelKey(game, gems[i]))) continue;
    if (free(deal.of_gem[i])) {
      out[i] = deal.of_gem[i];
    } else if (next != deal.spare.end()) {
      out[i] = *next;
    }
  }
  return out;
}

std::string OpenGem(RunState& state, std::string_view game, std::string_view gem, bool random, const Random& draw) {
  const std::vector<std::string> gems = GemSkylanders(game);
  const auto place = std::find_if(gems.begin(), gems.end(), [&](const std::string& n) { return NameKey(n) == NameKey(gem); });
  std::string joins;
  if (place == gems.end() || (!random && state.seed == 0)) {
    // As it always was: a gem brings its own Skylander.
    if (IsStarter(game, gem) || ListHas(state.open, gem)) return {};
    joins = std::string(gem);
  } else {
    SeedGems(state, draw);
    const std::string key = LevelKey(game, *place);
    // One gem can tell twice: its movie and the save, or a second save slot.
    if (ListHas(state.gems, key)) return {};
    state.gems = ListAdd(state.gems, key);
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

// Who this run can still bring in `game`, by its rules.
std::vector<std::string> Candidates(const RunState& state, std::string_view game) {
  return state.nuzlocke ? NuzlockeCandidates(game, state.only) : RewardCandidates(game);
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

// The element of a character's first figure in the catalog.
Element ElementOfCharacter(std::string_view name) {
  const std::string key = NameKey(name);
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (IsRunCategory(sky.category) && NameKey(CharacterName(sky)) == key) return FigureElement(sky);
  }
  return Element::kNone;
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

bool Fall(RunState& state, std::string_view name, std::string_view place, uint32_t level) {
  if (!state.nuzlocke || !ListHas(state.open, name)) return false;
  for (const std::string& item : SplitList(state.open)) {
    // The list's own spelling, whatever the caller's.
    if (NameKey(item) != NameKey(name)) continue;
    state.fallen = ListAdd(state.fallen, item);
    if (place.empty() && !level) continue;
    std::string grave = item + "|";
    for (const char c : place) grave += c == ';' || c == '|' || c == '\n' || c == '\r' ? ' ' : c;  // the list's own signs
    state.graves += (state.graves.empty() ? "" : ";") + grave + "|" + std::to_string(level);
  }
  state.open = Without(state.open, name);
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

bool RunLost(const RunState& state) {
  // Not while the shop could still bring someone.
  const std::vector<std::string> stock = SplitList(state.coins >= kShopPrice ? std::string_view(state.shop) : std::string_view());
  return state.nuzlocke && state.open.empty() && !state.fallen.empty() && state.picks == 0 &&
         std::all_of(stock.begin(), stock.end(), [&](const std::string& n) { return ListHas(state.fallen, n); });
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

void RefreshOffer(RunState& state, std::string_view game, const Random& random) {
  if (state.picks == 0) {
    state.offer.clear();
    return;
  }
  state.offer = Deal(Candidates(state, game), Taken(state), state.offer, kOfferSize, random);
  if (state.offer.empty()) state.picks = 0;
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
  size_t levels_left = 0;
  for (const std::string& name : story) {
    if (IsHubLevel(name)) continue;  // never finished
    levels_left += ListHas(state.done, LevelKey(game, name)) ? 0 : 1;
  }
  const size_t count =
      // A Nuzlocke run brings one per level, as Pokemon's one catch per area.
      story.empty() || state.nuzlocke ? std::min<size_t>(left, 1) : RewardCount(left, std::max<size_t>(levels_left, 1));
  // Choices not made yet stay open and count among the Skylanders still to come.
  const size_t choices = !rules.pick ? 0 : rules.random ? std::min<size_t>(count, 1) : count;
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
    state.shop = Deal(candidates, Taken(state), {}, kShopSize, random);
  }
  return freed;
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

bool DeclineOffer(RunState& state, std::string_view game, const Random& random) {
  if (state.picks == 0) return false;
  --state.picks;
  state.coins = std::min(state.coins + kCoinsDeclined, kMaxCoins);
  state.offer.clear();
  RefreshOffer(state, game, random);
  return true;
}

bool Buy(RunState& state, std::string_view name) {
  if (!ListHas(state.shop, name) || state.coins < kShopPrice || ListHas(Taken(state), name)) return false;
  std::string stock;
  for (const std::string& item : SplitList(state.shop)) {
    if (NameKey(item) == NameKey(name)) state.open = ListAdd(state.open, item);
    else stock = ListAdd(stock, item);
  }
  state.shop = std::move(stock);
  state.coins -= kShopPrice;
  return true;
}

void Teams::Follow(std::string_view level) {
  if (followed_ && level == level_) return;
  followed_ = true;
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
