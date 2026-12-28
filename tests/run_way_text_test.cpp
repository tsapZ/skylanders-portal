// run_way_text: the page "Game mode" in words, its rows and groups, and a run's messages.

#include <algorithm>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "portal/run_logic.h"
#include "portal/run_way_text.h"
#include "test_util.h"

using namespace skylanders::portal::run;
using namespace skylanders::run_way_text;

namespace {

size_t Letters(std::string_view text) {
  return size_t(std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}
bool Has(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

// Every setting as a new profile has it, with `on` turned on.
ModeValues Values(std::initializer_list<std::string_view> on = {}) {
  ModeValues values;
  for (const std::string_view name : kModeSettings) {
    const bool is = name == "run_level_random" || std::find(on.begin(), on.end(), name) != on.end();
    values.emplace_back(name, name == "run_redraw" ? "1" : name == "run_team_size" ? "0" : is ? "true" : "false");
  }
  return values;
}
void Set(ModeValues& values, std::string_view name, std::string_view value) {
  for (auto& [key, now] : values) {
    if (key == name) now = value;
  }
}
PageState State(ModeValues values, std::string_view game = "Spyro's Adventure") {
  PageState state;
  state.values = std::move(values);
  state.game = game;
  return state;
}
const ModeValues kGemRun = Values({"run_soul_gems"}), kNuz = Values({"run_nuzlocke"});

using enum PageRow;
constexpr PageRow kRuleRows[] = {kWay, kGemRandom, kGemFinish, kLevelRandom, kPick, kStarsMore, kRedraw, kShop, kShopEvery, kStarShards, kShopMissed, kSeller, kItemsLocked, kPacks, kFallHere, kSecondChance,
                              kVersionsApart, kTeamSize, kNoHealing, kGatesOpen};
constexpr PageRow kGroups[] = {kNewSkylanders, kShardsAndShop, kLockedAtFirst, kWhenOneFalls, kExtraRules};

using Rows = std::vector<PageRow>;

void TestFirstPage() {
  const Offers now;
  CHECK(FirstPage(Values(), now) == Rows{kMode});  // the normal game has no rules
  ModeValues challenge = ChangeMode(Values(), Mode::kChallenge);
  CHECK((FirstPage(challenge, now) == Rows{kMode, kTeamSize, kRunCode}));
  CHECK((FirstPage(challenge, {.no_healing = true}) == Rows{kMode, kExtraRules, kRunCode}));
  // The gates: in a Challenge and in every run, where the game can open them.
  CHECK((GroupRows(kExtraRules, challenge, {.gates = true}) == Rows{kTeamSize, kGatesOpen}));
  CHECK((GroupRows(kExtraRules, kGemRun, {.gates = true}) == Rows{kTeamSize, kGatesOpen}));
  CHECK((GroupRows(kExtraRules, kNuz, {.no_healing = true, .gates = true}) == Rows{kTeamSize, kNoHealing, kGatesOpen}));
  CHECK((GroupRows(kExtraRules, kNuz, now) == Rows{kTeamSize}) && GroupRows(kExtraRules, Values(), {.gates = true}).empty());
  // A group with one row left is that row.
  CHECK((FirstPage(kGemRun, now) == Rows{kMode, kNewSkylanders, kShardsAndShop, kLockedAtFirst, kTeamSize, kRunCode, kNewRun}));
  CHECK((FirstPage(kNuz, now) == Rows{kMode, kNewSkylanders, kShardsAndShop, kLockedAtFirst, kWhenOneFalls, kTeamSize, kRunCode, kNewRun}));
  // Nine rows at most, whatever is on and offered.
  ModeValues all = kNuz;
  for (auto& [name, value] : all) {
    if (value == "false" && name != "run_soul_gems") value = "true";
  }
  CHECK(FirstPage(all, {true, true, true}).size() == 9);
  // The seller: a group also with the shop off, or it would come and go with that switch.
  CHECK((GroupRows(kShardsAndShop, kGemRun, {.seller = true}) == Rows{kShop}));
  CHECK(std::ranges::count(FirstPage(kGemRun, {.seller = true}), kShardsAndShop) == 1);
  const ModeValues shop = Values({"run_soul_gems", "run_shop"});
  CHECK((GroupRows(kShardsAndShop, shop, {.seller = true}) == Rows{kShop, kShopEvery, kShopMissed, kSeller}));
  CHECK((GroupRows(kShardsAndShop, shop, now) == Rows{kShop, kShopEvery, kShopMissed}));
  CHECK(FirstPage(shop, now)[1] == kOpenShop);
  CHECK((GroupRows(kNewSkylanders, kGemRun, now) == Rows{kGemRandom, kGemFinish, kLevelRandom, kPick}));
  CHECK((GroupRows(kNewSkylanders, kGemRun, {.gem_random = false}) == Rows{kGemFinish, kLevelRandom, kPick}));
  CHECK((GroupRows(kNewSkylanders, kNuz, now) == Rows{kWay, kLevelRandom, kPick, kRedraw}));
  CHECK(GroupRows(kShop, shop, now).empty());
  CHECK((GroupRows(kShardsAndShop, shop, {.stars = true}) == Rows{kShop, kShopEvery, kStarShards, kShopMissed}));
  CHECK((GroupRows(kNewSkylanders, kNuz, {.stars = true}) == Rows{kWay, kLevelRandom, kPick, kStarsMore, kRedraw}));
}

// The page while a run goes, and the one of a new run.
void TestStages() {
  const Offers now, all{true, true, true, true};
  const ModeValues shop = Values({"run_soul_gems", "run_shop"});
  CHECK((FirstPage(kGemRun, now, Stage::kFixed) == Rows{kMode, kRules, kRunCode, kNewRun}));
  CHECK((FirstPage(shop, now, Stage::kFixed) == Rows{kMode, kOpenShop, kRules, kRunCode, kNewRun}));
  // The seller is another way to the shop, no rule.
  CHECK((FirstPage(shop, all, Stage::kFixed) == Rows{kMode, kOpenShop, kSeller, kRules, kRunCode, kNewRun}));
  for (const ModeValues& values : {kGemRun, shop, kNuz, Values({"run_nuzlocke", "run_nuzlocke_gems", "run_shop"})}) {
    // The list has every rule there is on the open page, each once.
    Rows open;
    for (const PageRow group : kGroups) {
      for (const PageRow row : GroupRows(group, values, all)) {
        if (row != kSeller) open.push_back(row);
      }
    }
    CHECK(GroupRows(kRules, values, all) == open);
    PageState state = State(values);
    for (const PageRow row : open) CHECK(!RowFixed(row, state));
    state.stage = Stage::kFixed;
    for (const PageRow row : open) CHECK(RowFixed(row, state));
    for (const PageRow row : {kMode, kOpenShop, kSeller, kRules, kRunCode, kNewRun}) CHECK(!RowFixed(row, state));
    state.stage = Stage::kSetup;
    for (const PageRow row : open) CHECK(!RowFixed(row, state));
    // A new run: the same groups, no mode and no shop, Start at the end.
    Rows setup = FirstPage(values, all, Stage::kSetup), page = FirstPage(values, all);
    CHECK(setup.back() == kStartRun && page.back() == kNewRun);
    std::erase_if(page, [](PageRow row) { return row == kMode || row == kOpenShop || row == kNewRun; });
    setup.pop_back();
    CHECK(setup == page);
  }

  PageState state = State(kNuz);
  state.stage = Stage::kFixed;
  state.run.begun = state.run.goes = state.run.first_taken = true;
  CHECK(RowInfo(kMode, state, false) == kNuzlockeInfo.In(false));  // the numbers stand in the row
  CHECK(!Has(RowInfo(kRedraw, state, false), "next run"));
  // Nothing brings anybody: only a new run changes that.
  Set(state.values, "run_level_random", "false");
  for (const bool german : {false, true}) CHECK(Letters(ModeHint(state)->In(german)) <= 50);
  CHECK(Has(ModeHint(state)->In(false), "new run") && !Has(ModeHint(state)->In(false), "turn on"));
  CHECK(std::string(kFixed.In(false)) == "Fixed until you start a new run.");
}

// Every row has a name, a setting that exists where it needs one, and a text that fits, in both languages and every mode.
void TestEveryRow() {
  std::vector<PageRow> rows(std::begin(kRuleRows), std::end(kRuleRows));
  rows.insert(rows.end(), std::begin(kGroups), std::end(kGroups));
  rows.insert(rows.end(), {kMode, kOpenShop, kRunCode, kNewRun, kRules, kStartRun});
  for (const PageRow row : rows) {
    const RowKind kind = KindOf(row);
    const bool setting = kind == RowKind::kSwitch || kind == RowKind::kSteps;
    CHECK(setting == !SettingOf(row).empty());
    if (setting) CHECK(std::ranges::count(kModeSettings, SettingOf(row)) == 1);
    for (const ModeValues& values : {Values(), ChangeMode(Values(), Mode::kChallenge), kGemRun, kNuz,
                                     Values({"run_nuzlocke", "run_nuzlocke_gems", "run_shop", "run_level_pick"})}) {
      for (const std::string_view game : {"", "Spyro's Adventure", "Giants", "Swap Force", "Trap Team", "SuperChargers", "Imaginators"}) {
        const PageState state = State(values, game);
        for (const bool german : {false, true}) {
          CHECK(!RowLabel(row, values, german).empty());
          const std::string info = RowInfo(row, state, german);
          CHECK(!info.empty() && !Has(info, "%") && !Has(info, "\xE2\x80\x94"));
          CHECK(Letters(info) <= (row == kGemRandom ? 220 : row == kGatesOpen ? 110 : row == kTeamSize ? 60 : 50));
          CHECK(setting || kind == RowKind::kGroup ? !RowValue(row, values, german).empty() : RowValue(row, values, german).empty());
        }
        if (row != kTeamSize) continue;
        CHECK(RowLabel(row, values, true) != RowLabel(row, values, false));
      }
    }
  }
  // What a player reads never says coins.
  for (const PageRow row : rows) {
    for (const bool german : {false, true}) {
      const std::string text = RowLabel(row, kGemRun, german) + RowInfo(row, State(kGemRun), german);
      CHECK(!Has(text, "coin") && !Has(text, "Coin") && !Has(text, "nzen"));
    }
  }
}

void TestInfos() {
  // Random after a level: one in a Nuzlocke run by levels, those without a gem where gems bring the others.
  CHECK(RowInfo(kLevelRandom, State(kNuz), false) == "Each new level brings one");
  CHECK(RowInfo(kLevelRandom, State(kGemRun), false) == "New levels bring those without a Soul Gem");
  CHECK(!RowIdle(kLevelRandom, State(kNuz)));
  const PageState picks = State(Values({"run_nuzlocke", "run_level_pick"}));
  CHECK(RowIdle(kLevelRandom, picks) && Has(RowInfo(kLevelRandom, picks, false), "Not used"));
  const PageState gem_picks = State(Values({"run_soul_gems", "run_level_pick"}));
  CHECK(!RowIdle(kLevelRandom, gem_picks) && Has(RowInfo(kLevelRandom, gem_picks, false), "You choose first"));
  // Light Shards only with the shop that takes them.
  CHECK(RowInfo(kPick, gem_picks, false) == "You choose who joins");
  CHECK(Has(RowInfo(kPick, State(Values({"run_soul_gems", "run_shop"})), true), "Lichtsplitter"));

  // The way.
  PageState way = State(kNuz);
  CHECK(RowInfo(kWay, way, false) == "Levels bring them, Soul Gems don't");
  Set(way.values, "run_nuzlocke_gems", "true");
  CHECK(RowInfo(kLevelRandom, way, false) == "New levels bring those without a Soul Gem");
  CHECK(RowInfo(kWay, way, false) == "Soul Gems bring theirs, new levels the others");
  CHECK(RowValue(kWay, way.values, false) == "Soul Gems");

  // Used up, or over for this run.
  PageState used = State(kNuz);
  CHECK(Has(RowInfo(kRedraw, used, false), "three others") && Has(RowInfo(kSecondChance, used, false), "next one"));
  used.run.first_taken = used.run.chance_used = true;
  CHECK(Has(RowInfo(kRedraw, used, false), "next run") && Has(RowInfo(kSecondChance, used, false), "Already used"));

  // By the game.
  CHECK(Has(RowInfo(kItemsLocked, State(kGemRun, "Trap Team"), false), "Water and Life"));
  CHECK(Has(RowInfo(kItemsLocked, State(kGemRun, "Imaginators"), false), "Crystals"));
  CHECK(!Has(RowInfo(kItemsLocked, State(kGemRun, "Giants"), false), "Trap"));

  // The mixed up gems: says what is on and off, with two Skylanders of this game who have a gem and are no starters.
  for (const std::string_view game : {"", "Spyro's Adventure", "Giants", "Swap Force", "Trap Team", "SuperChargers", "Imaginators"}) {
    const std::string text = RowInfo(kGemRandom, State(kGemRun, game), false);
    CHECK(text.starts_with("On: ") && Has(text, "Off: "));
    const std::string_view of = game.empty() ? std::string_view("Spyro's Adventure") : game;
    size_t named = 0;
    for (const std::string& name : GemSkylanders(of)) named += Has(text, " " + name + " may") || Has(text, " " + name + ",") ? 1 : 0;
    CHECK(named >= 2);
  }

  ModeValues challenge = ChangeMode(Values(), Mode::kChallenge);
  CHECK(Has(RowInfo(kMode, State(challenge), false), "a few per level"));
  Set(challenge, "run_no_healing", "true");
  CHECK(Has(RowInfo(kMode, State(challenge), false), "own rules"));
}

void TestHowItStands() {
  RunState file;
  const ModeValues off{{"run_shop", "false"}}, on{{"run_shop", "true"}};
  CHECK(!NumbersOf(file, "Spyro's Adventure", off).begun);
  file.open = "Bash;Zap";
  file.done = "Spyro's Adventure/Level_1";
  file.coins = 75;
  PageState state = State(kGemRun);
  state.run = NumbersOf(file, state.game, on);
  // With the three starters, whom the file doesn't name.
  CHECK(state.run.begun && state.run.in_run == 5 && state.run.levels == 1 && state.run.shards == 75);
  CHECK(NumbersText(state, false) == "5 in the run, 1 level finished");
  CHECK(NumbersText(state, true) == "5 dabei, 1 Level geschafft");
  CHECK(RowInfo(kMode, state, false) == std::string(kSoulGemRunInfo.In(false)) + "\n5 in the run, 1 level finished");
  CHECK(RowInfo(kOpenShop, state, false) == "You have 75 Light Shards");

  // Nothing brings anybody any more: said, not forbidden.
  CHECK(!ModeHint(state));
  Set(state.values, "run_level_random", "false");
  CHECK(ModeHint(state) && Has(ModeHint(state)->In(false), "Only Soul Gems"));
  Set(state.values, "run_shop", "true");
  CHECK(!ModeHint(state));
  PageState nuzlocke = State(kNuz);
  CHECK(!ModeHint(nuzlocke) && !ModeHint(State(Values())));
  Set(nuzlocke.values, "run_level_random", "false");
  CHECK(ModeHint(nuzlocke) && Has(ModeHint(nuzlocke)->In(false), "Nobody new joins"));
  CHECK(RowInfo(kWay, nuzlocke, false) == ModeHint(nuzlocke)->In(false));

  // Everyone fell.
  RunState lost;
  lost.nuzlocke = true;
  lost.starters = 1;
  lost.fallen = "Bash;Zap";
  lost.shop = "Boomer";
  lost.coins = 200;
  CHECK(!NumbersOf(lost, "Spyro's Adventure", {{"run_shop", "true"}}).lost);
  nuzlocke.run = NumbersOf(lost, nuzlocke.game, {{"run_shop", "false"}});  // the shop was switched off since: nobody can be bought
  CHECK(nuzlocke.run.lost && !nuzlocke.run.lost_here && nuzlocke.run.first_taken);
  CHECK(RowInfo(kMode, nuzlocke, false) == "Run over: everyone fell. Start a new run\n0 in the run, 2 fallen");
  // In one game only.
  RunState here;
  here.nuzlocke = true;
  here.open = "Bash";
  CHECK(Fall(here, "Bash", {}, 0, "Giants"));
  nuzlocke.run = NumbersOf(here, "Giants", {{"run_shop", "false"}});
  CHECK(nuzlocke.run.lost && nuzlocke.run.lost_here && Has(ModeHint(nuzlocke)->In(false), "in this game"));
}

void TestGroupsInShort() {
  CHECK(RowValue(kNewSkylanders, kGemRun, false) == "Soul Gems, levels" && RowValue(kNewSkylanders, kNuz, false) == "Finished levels");
  ModeValues nobody = kNuz;
  Set(nobody, "run_level_random", "false");
  CHECK(RowValue(kNewSkylanders, nobody, false) == "Nobody" && RowValue(kNewSkylanders, nobody, true) == "Niemand");
  Set(nobody, "run_shop", "true");
  CHECK(RowValue(kNewSkylanders, nobody, false) == "Only the shop");
  CHECK(RowValue(kWhenOneFalls, kNuz, false) == "Gone in all six games");
  CHECK(RowValue(kWhenOneFalls, Values({"run_nuzlocke", "run_fall_here", "run_second_chance"}), false) == "Only this game, second chance");
  ModeValues extra = kNuz;
  CHECK(RowValue(kExtraRules, extra, false) == "None" && RowValue(kTeamSize, extra, false) == "No limit");
  Set(extra, "run_team_size", "3");
  Set(extra, "run_no_healing", "true");
  CHECK(RowValue(kExtraRules, extra, false) == "At most 3, no healing");
  CHECK(RowValue(kExtraRules, extra, true) == "H\xC3\xB6" "chstens 3, keine Heilung");
  CHECK(RowValue(kRedraw, extra, false) == "1x" && RowValue(kShop, extra, false) == "Off");
  Set(extra, "run_redraw", "0");
  CHECK(RowValue(kRedraw, extra, true) == "Nie");
  // A code's rules, a line each; what isn't offered on the page is told all the same.
  const std::string rules = RulesText(extra, false);
  CHECK(Has(rules, "New ones by: Finished levels\n") && rules.ends_with("Different Skylanders per level: at most 3\nNo healing: On"));
  CHECK(!Has(rules, "Soul Gem: ") && RulesText(Values(), false).empty());
  CHECK(!Has(rules, "Elemental Gates"));
  Set(extra, "run_gates_open", "true");
  CHECK(RulesText(extra, false).ends_with("\nElemental Gates open for everyone: On"));
  CHECK(RowValue(kExtraRules, extra, false) == "At most 3, no healing, gates open");
  CHECK(Has(RowInfo(kGatesOpen, State(kNuz, "Trap Team"), false), "Trap Masters") && !Has(RowInfo(kGatesOpen, State(kNuz), false), "Trap"));
}

void TestMessages() {
  CHECK(With(kNowOn, true, {"Nuzlocke"}) == "An ist: Nuzlocke" && With(kDrawAgain, false, {"1"}) == "Draw again (1 left)");
  CHECK(With({"%s and %s", "%s"}, false, {"100%s", "b"}) == "100%s and b");  // a value is never read as a place
  CHECK(NameList({}, false).empty() && NameList({"A"}, false) == "A" && NameList({"A", "B", "C"}, true) == "A, B und C");

  CHECK(StartText(State(kGemRun), false) ==
        "Soul Gem run: you start with Spyro, Gill Grunt and Trigger Happy. Soul Gems and new levels bring the others.");
  PageState only_gems = State(kGemRun, "");
  Set(only_gems.values, "run_level_random", "false");
  CHECK(StartText(only_gems, false) == "Soul Gem run: you start with the starters. Soul Gems bring the others.");

  // What a new run costs: the gems only where gems bring somebody.
  const std::string gems = NewRunText(State(kGemRun), false), levels = NewRunText(State(kNuz), false);
  CHECK(Has(gems, "Your saves and figures stay.") && Has(gems, "new save") && !Has(levels, "Soul Gems") && Has(levels, "Light Shards"));
  CHECK(!Has(NewRunText(State(kGemRun, "SuperChargers"), false), "new save"));  // one file for all its saves

  CHECK(LevelShardsText(25, 75, false, false) == "Level finished: 25 Light Shards for you, now you have 75.");
  CHECK(NewStarsText(1, 10, 85, {}, false) == "One new star: 10 Light Shards for you, now you have 85.");
  CHECK(NewStarsText(3, 50, 125, {"Eruptor"}, false) ==
        "3 new stars: 50 Light Shards for you, now you have 125. Eruptor is back.");
  CHECK(NewStarsText(2, 0, 0, {"Eruptor"}, true) == "2 neue Sterne. Eruptor ist wieder da.");
  CHECK(NewStarsText(3, 0, 40, {}, true).empty());
  CHECK(ShardsText(1, false) == "You have 1 Light Shard." && ShardsText(50, true) == "Du hast 50 Lichtsplitter.");
  // The seller in the games' own shops.
  CHECK(ShardsLeftText(0, false) == "You have 0 Light Shards left." && ShardsLeftText(1, false) == "You have 1 Light Shard left.");
  CHECK(ShardsLeftText(170, true) == "Du hast noch 170 Lichtsplitter.");
  CHECK(ShardsMissingText(25, false) == "Not enough Light Shards: 25 more needed.");
  CHECK(ShardsMissingText(25, true) == "Zu wenig Lichtsplitter: Es fehlen noch 25.");
  CHECK(ShardsMissingText(1, true) == "Zu wenig Lichtsplitter: Es fehlt noch 1.");
  CHECK(WareText("Magic", 100, false) == "Magic Skylander. Joins your run for 100 Light Shards.");
  CHECK(WareText("Magie", 100, true) == "Element Magie. Kommt f\xC3\xBCr 100 Lichtsplitter mit.");
  CHECK(WareText("Undead", 1, false) == "Undead Skylander. Joins your run for 1 Light Shard.");

  LockedWays ways;
  ways.game = "Spyro's Adventure";
  ways.gem = true;
  CHECK(LockedText("Stealth Elf", ways, false) == "Stealth Elf is still locked: find the Soul Gem.");
  ways.shop = true;
  CHECK(LockedText("Stealth Elf", ways, false) == "Stealth Elf is still locked: find the Soul Gem or look in the shop.");
  CHECK(LockedText("Stealth Elf", ways, true) == "Stealth Elf ist noch gesperrt: Finde den Seelenstein oder schau in den Shop.");
  ways.levels = true;
  CHECK(LockedText("Bash", ways, false) == "Bash is still locked: find the Soul Gem, finish new levels or look in the shop.");
  ways.game = "SuperChargers";
  ways.levels = ways.shop = false;
  CHECK(LockedText("Fiesta", ways, false) == "Fiesta is still locked: buy the Soul Gem in the Academy.");
  ways.gem = false;
  CHECK(Has(LockedText("Fiesta", ways, false), "Options > Game mode"));

  CHECK(Has(CodeQuestion(Mode::kSoulGems, true).In(false), "deleted") && !Has(CodeQuestion(Mode::kSoulGems, false).In(false), "deleted"));
  CHECK(Has(CodeQuestion(Mode::kChallenge, true).In(false), "next level"));
}

}  // namespace

int main() {
  TestFirstPage();
  TestStages();
  TestEveryRow();
  TestInfos();
  TestHowItStands();
  TestGroupsInShort();
  TestMessages();
  return Finish("run_way_text");
}
