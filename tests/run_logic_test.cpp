// run_logic: the plain rules of a run (Core of Light #71 / #52) without the menu or ReXGlue.

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"
#include "portal/run_logic.h"
#include "test_util.h"

using namespace skylanders::portal;  // the catalog (the figures the run locks)
using namespace skylanders::portal::run;

namespace {

// 0, 1, 2, ...: a different Skylander each time, the same in every test run.
Random Counting() {
  auto next = std::make_shared<uint32_t>(0);
  return [next] { return (*next)++; };
}

bool Has(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

size_t Locked(std::string_view game, std::string_view open) {
  size_t left = 0;
  for (const std::string& name : RewardCandidates(game)) left += ListHas(open, name) ? 0 : 1;
  return left;
}

// Core of Light #263: a Nuzlocke run.
void TestNuzlocke() {
  const std::string_view game = "Giants";
  const std::vector<std::string> story = {"Level_201", "Level_202", "Level_203"};
  RunState s;
  s.nuzlocke = true;
  // The packs: three different Skylanders of three elements, the same ones until one is opened.
  CHECK(DealPacks(s, game, 0, Counting()));
  const auto packs = SplitList(s.packs);
  CHECK(packs.size() == kPacks);
  CHECK(packs[0] != packs[1] && packs[1] != packs[2] && packs[0] != packs[2]);
  const std::string before = s.packs;
  CHECK(DealPacks(s, game, 0, Counting()) && s.packs == before);
  // Drawn again as often as allowed, not more.
  CHECK(!RedrawPacks(s, game, 0, 0, Counting()) && s.packs == before);
  uint32_t next = 1000;
  CHECK(RedrawPacks(s, game, 0, 1, [&next] { return next += 7; }) && s.redrawn == 1);
  CHECK(!RedrawPacks(s, game, 0, 1, Counting()));
  {
    // Packs dealt for a later game: here only Skylanders this one has.
    RunState other;
    other.nuzlocke = true;
    other.packs = "Snap Shot;Spyro;Wash Buckler";
    CHECK(DealPacks(other, "Spyro's Adventure", 0, Counting()));
    const auto dealt = SplitList(other.packs);
    CHECK(dealt.size() == kPacks && ListHas(other.packs, "Spyro"));
    CHECK(!ListHas(other.packs, "Snap Shot") && !ListHas(other.packs, "Wash Buckler"));
    // The second player first: the first one still has a pack to open, the second none.
    CHECK(!OpenPack(other, 1, 0).empty());
    CHECK(!DealPacks(other, "Spyro's Adventure", 1, Counting()));
    CHECK(DealPacks(other, "Spyro's Adventure", 0, Counting()));
    // Who fell can't be bought back, nor come out of a pack.
    RunState shop;
    shop.nuzlocke = true;
    shop.fallen = "Bash";
    shop.shop = shop.packs = "Bash";
    shop.coins = 500;
    CHECK(!Buy(shop, "Bash") && OpenPack(shop, 0, 0).empty());
    CHECK(RunLost(shop));
    shop.shop = "Bash;Zap";
    CHECK(!RunLost(shop));
    CHECK(RunLost(shop, false));  // the shop switched off since: nobody can buy there
    shop.coins = 0;
    CHECK(RunLost(shop));
    // A file a power cut left.
    CHECK(IsWholeRunText(FormatRunState(shop)) && IsWholeRunText(FormatRunState({})));
    CHECK(!IsWholeRunText("") && !IsWholeRunText("open=Bash") && !IsWholeRunText(std::string(40, '\0')));
  }
  CHECK(OpenPack(s, 0, 3).empty() && s.starters == 0);
  const std::string first = OpenPack(s, 0, 1);
  CHECK(!first.empty() && s.open == first && s.packs.empty() && s.starters == 1);
  CHECK(!DealPacks(s, game, 0, Counting()));  // the first player has one
  RunState two = s;
  CHECK(DealPacks(two, game, 1, Counting()) && !ListHas(two.packs, first));  // the second player's packs

  // One new Skylander per level, no starters for free.
  const auto freed = FinishLevel(s, game, "Level_201", story, {}, Counting());
  CHECK(freed.size() == 1 && SplitList(s.open).size() == 2);
  CHECK(!ListHas(s.open, "Tree Rex") || first == "Tree Rex" || freed[0] == "Tree Rex");
  CHECK(FinishLevel(s, game, "Level_201", story, {}, Counting()).empty());
  // A choice instead.
  RunState pick = s;
  CHECK(FinishLevel(pick, game, "Level_202", story, {true, true, false}, Counting()).empty());
  CHECK(pick.picks == 1 && SplitList(pick.offer).size() == kOfferSize);

  // Fallen: gone, never offered or dealt again, also after the file was read back.
  CHECK(!Fall(s, "Nobody"));
  CHECK(Fall(s, NameKey(first), "Shattered; Island|", 6));
  CHECK(!ListHas(s.open, first) && s.fallen == first && !RunLost(s));
  CHECK(!Fall(s, first));
  RunState back = ParseRunState(FormatRunState(s));
  CHECK(back.fallen == s.fallen && back.starters == 1 && back.redrawn == 1);
  CHECK(GraveOf(back, first).place == "Shattered  Island " && GraveOf(back, first).level == 6);
  CHECK(GraveOf(back, "Nobody").place.empty() && !GraveOf(back, "Nobody").level);
  back.nuzlocke = true;
  for (int i = 0; i < 400; ++i) {
    back.done.clear();
    FinishLevel(back, game, "Level_202", story, {true, false, true}, Counting());
    CHECK(!ListHas(back.shop, first));
  }
  CHECK(!ListHas(back.open, first));
  CHECK(Fall(s, freed[0]) && RunLost(s));
  CHECK(GraveOf(s, freed[0]).place.empty() && GraveOf(s, first).level == 6);
  s.picks = 1;
  CHECK(!RunLost(s));  // a choice still waits

  // Nobody falls in a Soul Gem run.
  RunState gems;
  gems.open = "Bash";
  CHECK(!Fall(gems, "Bash") && gems.open == "Bash" && !DealPacks(gems, game, 0, Counting()));
}

constexpr std::string_view kGames[] = {"Spyro's Adventure", "Giants", "Swap Force", "Trap Team", "SuperChargers", "Imaginators"};

// A Nuzlocke run by finished levels, the default: to the byte what it was before there was a choice.
void TestNuzlockeByLevels() {
  for (const std::string_view game : kGames) {
    std::vector<std::string> story;
    for (int i = 1; i <= 12; ++i) story.push_back("Level_" + std::to_string(100 + i));
    const std::vector<std::string> all = NuzlockeCandidates(game);
    RunState s;
    s.nuzlocke = true;
    s.open = "Bash";
    s.starters = 1;
    const Random random = Counting();
    std::string open = s.open, done;
    uint32_t n = 0;
    for (const std::string& level : story) {
      // One of everyone the game has, those with a Soul Gem too.
      const std::string expected = PickReward(all, open, n++);
      CHECK(FinishLevel(s, game, level, story, {}, random) == std::vector<std::string>{expected});
      open = ListAdd(open, expected);
      done = ListAdd(done, LevelKey(game, level));
      CHECK(!FindGem(s, game, "Chop Chop") && !FindGem(s, game, "Ambush"));  // Soul Gems bring nobody
      CHECK(FormatRunState(s) == "open=" + open + "\ndone=" + done + "\nstarters=1\n");
    }
    // The choice and the shop have everyone too.
    bool reached = false;
    for (uint32_t number = 0; number < 5000 && !reached; ++number) {
      RunState choice;
      choice.nuzlocke = true;
      FinishLevel(choice, game, "Level_101", story, {true, true, true}, [&number] { return number; });
      CHECK(choice.picks == 1 && SplitList(choice.offer).size() == kOfferSize && SplitList(choice.shop).size() == kShopSize);
      reached = ListHas(choice.offer, all.back());
    }
    CHECK(reached);
  }
}

// By Soul Gems.
void TestNuzlockeByGems() {
  for (const std::string_view game : kGames) {
    std::vector<std::string> story;
    for (int i = 1; i <= 12; ++i) story.push_back("Level_" + std::to_string(100 + i));
    story.push_back("Level_Hub");  // never finished, doesn't count
    std::vector<std::string> with_gem, without;
    for (const std::string& name : NuzlockeCandidates(game)) (HasSoulGem(game, name) ? with_gem : without).push_back(name);
    CHECK(with_gem.size() >= 10 && without.size() >= 4);

    // The first Skylander comes from a pack, and the packs have everyone.
    RunState s;
    s.nuzlocke = true;
    CHECK(DealPacks(s, game, 0, Counting()));
    ChooseWay(s, true);
    CHECK(s.gems && SplitList(s.packs).size() == kPacks);
    const std::string first = OpenPack(s, 0, 0);
    CHECK(!first.empty() && s.open == first);

    // Two fall: one with a gem that was found, one without.
    std::string gem = with_gem[1] == first ? with_gem[2] : with_gem[1], fallen_gemless;
    CHECK(FindGem(s, game, NameKey(gem)));  // in any spelling, kept in the catalog's
    CHECK(SplitList(s.open).back() == gem);
    CHECK(!FindGem(s, game, gem) && SplitList(s.open).size() == 2);  // once
    CHECK(Fall(s, gem, "Somewhere", 3));
    CHECK(!FindGem(s, game, gem) && !ListHas(s.open, gem) && ListHas(s.fallen, gem));  // a fallen one's gem: nobody
    // Imaginators' battle class gems and an unknown name.
    CHECK(!FindGem(s, game, "Brawler") && !FindGem(s, game, "toy 999") && !FindGem(s, game, ""));

    const Random random = Counting();
    for (const std::string& level : story) {
      if (IsHubLevel(level)) continue;
      size_t left = 0;
      for (const std::string& name : without) left += ListHas(s.open, name) || ListHas(s.fallen, name) ? 0 : 1;
      size_t levels_left = 0;
      for (const std::string& name : story) levels_left += !IsHubLevel(name) && FirstFinish(game, name, s.done) ? 1 : 0;
      const auto freed = FinishLevel(s, game, level, story, {}, random);
      CHECK(freed.size() == RewardCount(left, levels_left));  // spread as in a Soul Gem run
      for (const std::string& name : freed) CHECK(!HasSoulGem(game, name));
      CHECK(FinishLevel(s, game, level, story, {}, random).empty());  // played again
      if (fallen_gemless.empty() && !freed.empty()) CHECK(Fall(s, fallen_gemless = freed[0]));
    }
    // By the last story level everyone without a gem was there, and the gems bring all the others.
    for (const std::string& name : without) CHECK(ListHas(s.open, name) || name == fallen_gemless);
    for (const std::string& name : with_gem) CHECK(FindGem(s, game, name) == (name != first && name != gem));
    for (const std::string& name : NuzlockeCandidates(game)) CHECK(ListHas(s.open, name) != ListHas(s.fallen, name));
    CHECK(SplitList(s.fallen).size() == 2);

    // The choice of three and the shop: those without a gem, as in a Soul Gem run, and choosing reaches all of them.
    RunState pick;
    pick.nuzlocke = pick.gems = true;
    const Random draw = Counting();
    for (const std::string& level : story) {
      FinishLevel(pick, game, level, story, {false, true, true}, draw);
      for (const std::string& name : SplitList(pick.shop)) CHECK(!HasSoulGem(game, name));
      while (pick.picks > 0) {
        for (const std::string& name : SplitList(pick.offer)) CHECK(!HasSoulGem(game, name));
        CHECK(TakeOffer(pick, game, SplitList(pick.offer).front(), draw));
      }
    }
    CHECK(SplitList(pick.open).size() == without.size());
  }

  // A later game brings those whose gems weren't found in the one before with its levels.
  RunState s;
  s.nuzlocke = s.gems = true;
  FinishLevel(s, "Giants", "Level_201", {"Level_201"}, {}, Counting());
  CHECK(ListHas(s.open, "Chop Chop") && ListHas(s.open, "Cynder") && !ListHas(s.open, "Jet-Vac"));

  // Only who the menu can put on, by a gem too.
  RunState few;
  few.nuzlocke = few.gems = true;
  few.only = {"ambush", "bash"};
  CHECK(!FindGem(few, "Imaginators", "King Pen") && FindGem(few, "Imaginators", "Ambush"));
  // Not a later game's.
  RunState early;
  early.nuzlocke = early.gems = true;
  CHECK(!FindGem(early, "Giants", "Ambush") && FindGem(early, "Giants", "Eye-Brawl") && early.open == "Eye Brawl");

  // A Soul Gem run is as it was: its find brings the starters into the list, a starter's gem nobody.
  RunState gems;
  CHECK(!FindGem(gems, "Giants", "Jet-Vac") && !FindGem(gems, "Giants", "") && gems.open.empty());
  CHECK(FindGem(gems, "Giants", "Hot Dog") && gems.open == "Hot Dog;Tree Rex;Jet-Vac;Cynder");
  CHECK(!FindGem(gems, "Giants", "Hot Dog"));
  CHECK(FormatRunState(gems) == "open=Hot Dog;Tree Rex;Jet-Vac;Cynder\ndone=\n");
}

// How the choice is kept: with the run, from its beginning to its end.
void TestWaySetting() {
  // A run file from before: by finished levels, whatever the setting says by now, and written back as it was.
  const std::string old = "open=Bash\ndone=Giants/Level_201\nstarters=1\n";
  RunState before = ParseRunState(old);
  before.nuzlocke = true;
  CHECK(!before.gems && RunBegun(before));
  ChooseWay(before, true);
  CHECK(!before.gems && FormatRunState(before) == old);
  CHECK(!FindGem(before, "Giants", "Jet-Vac"));
  CHECK(!ParseRunState("way=levels\n").gems && !ParseRunState("way=\n").gems);

  // Before the run goes, packs dealt, opened or not: the setting counts. From its first progress on no more.
  RunState s;
  s.nuzlocke = true;
  CHECK(!RunBegun(s));
  DealPacks(s, "Giants", 0, Counting());
  ChooseWay(s, true);
  ChooseWay(s, false);
  CHECK(!s.gems && !RunBegun(s));
  ChooseWay(s, true);
  CHECK(!OpenPack(s, 0, 0).empty() && RunBegun(s) && !RunGoes(s));
  ChooseWay(s, false);
  CHECK(!s.gems);
  ChooseWay(s, true);
  FinishLevel(s, "Giants", "Level_201", {}, {}, Counting());
  ChooseWay(s, false);
  CHECK(RunGoes(s) && s.gems);
  RunState back = ParseRunState(FormatRunState(s));
  back.nuzlocke = true;
  CHECK(back.gems && FormatRunState(back).ends_with("way=gems\n") && IsWholeRunText(FormatRunState(back)));
  Fall(back, back.open);
  ChooseWay(back, false);
  CHECK(back.gems);  // everyone fell: still that run
  // A Soul Gem run has no such line.
  RunState other;
  ChooseWay(other, true);
  CHECK(!other.gems);

  // The row on the page: its line only, and the file of the profile knows it.
  ModePage page({{"run_soul_gems", "false"}, {"run_nuzlocke", "true"}, {"run_nuzlocke_gems", "false"}});
  page.Switch("run_nuzlocke_gems");
  CHECK(page.On("run_nuzlocke_gems") && page.mode() == Mode::kNuzlocke);
  CHECK(page.FileText("run_nuzlocke=true\n") == "run_nuzlocke=true\nrun_nuzlocke_gems=true\n");
  CHECK(ParseModeFile("run_nuzlocke_gems=true\n").size() == 1);
  page.Switch("run_nuzlocke_gems");
  CHECK(page.Changes().empty());
}

// Fallen in one game only (run_fall_here), and the second chance.
void TestFallHere() {
  const std::string sa = "Spyro's Adventure", giants = "Giants";
  RunState s;
  s.nuzlocke = true;
  s.open = "Spyro;Bash;Tree Rex";
  s.done = "Giants/Level_201";
  // What a file says once `game` wrote it, and what `other` reads from it.
  const auto file = [](const RunState& state, const std::string& game) { return FormatRunState(WholeOf(state, game)); };
  const auto read = [](const std::string& text, const std::string& game) {
    RunState state = ViewOf(ParseRunState(text), game);
    state.nuzlocke = true;
    return state;
  };
  CHECK(file(s, giants) == FormatRunState(s));  // nobody fell: the file as ever
  CHECK(Fall(s, "spyro", "Junkyard Isles", 4, giants));
  CHECK(!ListHas(s.open, "Spyro") && ListHas(s.fallen, "Spyro") && !RunLost(s));
  CHECK(!Fall(s, "Spyro", {}, 0, giants));
  const std::string text = file(s, giants);
  CHECK(IsWholeRunText(text) && text.find("fallen=") == std::string::npos);
  RunState again = read(text, giants), there = read(text, sa);
  CHECK(!ListHas(again.open, "Spyro") && ListHas(again.fallen, "Spyro") && GraveOf(again, "Spyro").level == 4);
  CHECK(ListHas(there.open, "Spyro") && there.fallen.empty());
  // Both ways twice, and the other game writing the file, change nothing.
  CHECK(FormatRunState(ViewOf(again, giants)) == FormatRunState(again));
  CHECK(file(WholeOf(again, giants), giants) == file(again, giants));
  CHECK(ListHas(read(file(there, sa), giants).fallen, "Spyro"));
  // Gone everywhere after all: in no game again.
  CHECK(Fall(there, "Spyro"));
  CHECK(there.away.empty());
  for (const std::string& game : {sa, giants}) {
    const RunState now = read(file(there, sa), game);
    CHECK(!ListHas(now.open, "Spyro") && ListHas(now.fallen, "Spyro"));
  }
  // Everyone fell here: over in this game, not in the other.
  CHECK(Fall(again, "Bash", {}, 0, giants) && Fall(again, "Tree Rex", {}, 0, giants));
  CHECK(RunLost(again) && !RunLost(read(file(again, giants), sa)));
  CHECK(SplitList(read(file(again, giants), sa).open).size() == 3);

  // One second chance in a run, for whoever is in it.
  RunState c = read("open=Spyro;Bash\ndone=\n", giants);
  CHECK(!TakeSecondChance(c, "Tree Rex") && c.chances == 0);
  CHECK(TakeSecondChance(c, "Bash") && ListHas(c.open, "Bash"));
  CHECK(!TakeSecondChance(c, "Bash") && !TakeSecondChance(c, "Spyro"));
  CHECK(!TakeSecondChance(c = read(file(c, giants), sa), "Spyro"));  // used up in all six games
  c.nuzlocke = false;
  c.chances = 0;
  CHECK(!TakeSecondChance(c, "Spyro"));
}

// Every version with a life of its own (run_versions_apart).
void TestVersionsApart() {
  const auto life = [](std::string_view name) {
    for (const SkylanderInfo& sky : AllSkylanders()) {
      if (sky.name == name) return LifeOf(sky);
    }
    for (const SkylanderInfo& sky : ChaseTwins()) {
      if (sky.name == name) return LifeOf(sky);
    }
    return std::string("no such figure");
  };
  CHECK(life("Spyro") == "Spyro" && life("Chrome Spyro") == "Spyro");
  CHECK(life("Metallic Blue Chop Chop") == "Chop Chop (Series 2)");
  CHECK(life("Spyro (Series 2)") == "Spyro (Series 2)" && life("Legendary Spyro") == "Legendary Spyro");
  CHECK(life("Freeze Blade Top") == "Freeze Blade" && life("Nitro Freeze Blade Bottom") == "Freeze Blade");
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (IsRunCharacter(sky)) CHECK(LifeOf(sky).find_first_of(";/|") == std::string::npos && !LifeOf(sky).empty());
  }

  const std::string sa = "Spyro's Adventure", giants = "Giants";
  const std::vector<std::string> first = LivesIn(sa, "Spyro"), second = LivesIn(giants, "Spyro");
  CHECK(!first.empty() && LivesIn("no game", "Spyro").empty());
  CHECK(second.size() > first.size());
  CHECK(LivesIn(sa, "Tree Rex").empty() && !LivesIn(giants, "Tree Rex").empty());

  RunState s;
  s.nuzlocke = true;
  s.open = "Spyro;Bash";
  CHECK(FormatRunState(s).find("versions=") == std::string::npos);
  CHECK(FallVersion(s, sa, "Spyro", "Spyro", "Junkyard Isles", 4, false));
  CHECK(!FallVersion(s, sa, "Spyro", "Spyro", {}, 0, false));     // fell before
  CHECK(!FallVersion(s, sa, "Tree Rex", "Tree Rex", {}, 0, false));  // not in the run
  CHECK(ListHas(s.open, "Spyro") && s.fallen.empty() && GraveOf(s, "Spyro").level == 4);
  CHECK(VersionFell(s, sa, "Spyro") && VersionFell(s, giants, "Spyro") && !VersionFellHere(s, sa, "Spyro"));
  CHECK(!VersionFell(s, sa, "Legendary Spyro"));
  CHECK(FallenVersions(s, sa) == std::vector<std::string>{"Spyro"});
  // Kept in the file.
  RunState again = ParseRunState(FormatRunState(s));
  CHECK(again.versions == s.versions && VersionFell(again, giants, "Spyro"));

  // In one game only.
  CHECK(FallVersion(s, giants, "Bash", "Bash", {}, 0, true));
  CHECK(VersionFell(s, giants, "Bash") && VersionFellHere(s, giants, "Bash") && !VersionFell(s, sa, "Bash"));

  // The last version the game has takes the character along, there; a later game still has its own versions.
  for (const std::string& other : first) FallVersion(s, sa, "Spyro", other, {}, 0, false);
  CHECK(!ListHas(s.open, "Spyro") && ListHas(s.fallen, "Spyro"));
  const std::vector<std::string> shown = FallenVersions(s, sa);
  CHECK(shown.empty());  // the character says it
  RunState there = ViewOf(WholeOf(s, sa), giants);
  CHECK(ListHas(there.open, "Spyro") && !VersionFell(there, giants, "Spyro (Series 2)") && VersionFell(there, giants, "Spyro"));

  // The last version of an older game can fall in a newer one: gone in both, or the older game's run could never be lost.
  RunState late;
  late.nuzlocke = true;
  late.open = "Spyro";
  for (const std::string& other : second) CHECK(FallVersion(late, giants, "Spyro", other, {}, 0, false));
  CHECK(RunLost(late));
  RunState older = ViewOf(WholeOf(late, giants), sa), newer = ViewOf(WholeOf(late, giants), "Swap Force");
  older.nuzlocke = newer.nuzlocke = true;
  CHECK(!ListHas(older.open, "Spyro") && ListHas(older.fallen, "Spyro") && RunLost(older));
  CHECK(ListHas(newer.open, "Spyro") && !RunLost(newer));  // Swap Force has more of them
  // With the last one of all games the character is gone as without the switch.
  RunState last;
  last.nuzlocke = true;
  last.open = "Spyro;Bash";
  for (const std::string& other : LivesIn("Imaginators", "Spyro")) FallVersion(last, "Imaginators", "Spyro", other, {}, 0, false);
  CHECK(last.away.empty() && WholeOf(last, "Imaginators").open == "Bash" && ListHas(last.fallen, "Spyro"));
  // Fallen in one game only: the others keep all of them.
  RunState one;
  one.nuzlocke = true;
  one.open = "Spyro";
  for (const std::string& other : second) FallVersion(one, giants, "Spyro", other, {}, 0, true);
  CHECK(RunLost(one) && one.away == "Giants/Spyro" && ListHas(ViewOf(WholeOf(one, giants), sa).open, "Spyro"));
}

// The profile's game mode file.
void TestModeFile() {
  CHECK(ParseModeFile("").empty());
  const auto mode = ParseModeFile("# mine\r\nrun_soul_gems=true\r\nrun_team_size=3\nother=1\nrun_shop=\nrun_soul_gems=false\n");
  CHECK(mode.size() == 2);
  for (const auto& [name, value] : mode) CHECK(name == "run_soul_gems" ? value == "false" : name == "run_team_size" && value == "3");
  CHECK(SetModeLine("", "run_shop", "true") == "run_shop=true\n");
  // Lines of a newer version and other settings stay; a setting has one line.
  CHECK(SetModeLine("new_thing=2\nrun_shop=true\nrun_team_size=1", "run_shop", "false") ==
        "new_thing=2\nrun_shop=false\nrun_team_size=1\n");
  CHECK(SetModeLine("run_shop=true\nrun_shop=true\n", "run_shop", "false") == "run_shop=false\n");
  CHECK(SetModeLine("run_shop_extra=1\n", "run_shop", "true") == "run_shop_extra=1\nrun_shop=true\n");
}

// The settings of a game mode, as the file has them.
ModeValues Settings(const char* gems, const char* nuzlocke, const char* limit, const char* no_healing) {
  return {{"run_soul_gems", gems}, {"run_nuzlocke", nuzlocke}, {"run_team_size", limit}, {"run_no_healing", no_healing}};
}

// The four game modes: what the settings say, and every change between them.
void TestChangeMode() {
  using enum Mode;
  const ModeValues normal = Settings("false", "false", "0", "false");
  CHECK(ModeOf({}) == kNormal && ModeOf(normal) == kNormal);
  // A limit or no healing without a run is a challenge; a file from before with a 2 in the normal game too.
  CHECK(ModeOf(Settings("false", "false", "2", "false")) == kChallenge && ModeOf({{"run_team_size", "2"}}) == kChallenge);
  CHECK(ModeOf(Settings("false", "false", "0", "true")) == kChallenge && ModeOf({{"run_no_healing", "true"}}) == kChallenge);
  CHECK(ModeOf({{"run_team_size", ""}}) == kNormal && ModeOf({{"run_team_size", "x"}}) == kNormal && ModeOf({{"run_team_size", "-1"}}) == kNormal);
  CHECK(ModeOf(Settings("true", "false", "2", "true")) == kSoulGems && ModeOf(Settings("true", "true", "0", "false")) == kNuzlocke);

  CHECK(NextMode(kNormal, true) == kChallenge && NextMode(kChallenge, true) == kSoulGems && NextMode(kSoulGems, true) == kNuzlocke);
  CHECK(NextMode(kNuzlocke, true) == kNormal && NextMode(kSoulGems, false) == kNormal && NextMode(kNuzlocke, false) == kNormal);

  // From each mode, without rules and with, to each.
  struct Change {
    ModeValues from;
    Mode to;
    ModeValues after;
  };
  const ModeValues gems = Settings("true", "false", "0", "false"), nuzlocke = Settings("false", "true", "0", "false");
  const ModeValues challenge = Settings("false", "false", "3", "false");
  const Change changes[] = {
      {normal, kNormal, normal},
      {normal, kChallenge, challenge},
      {normal, kSoulGems, gems},
      {normal, kNuzlocke, nuzlocke},
      {Settings("false", "false", "2", "true"), kNormal, normal},
      {Settings("false", "false", "0", "true"), kNormal, normal},
      {Settings("false", "false", "2", "true"), kChallenge, Settings("false", "false", "2", "true")},
      {Settings("false", "false", "0", "true"), kChallenge, Settings("false", "false", "0", "true")},
      {Settings("false", "false", "2", "true"), kSoulGems, gems},
      {Settings("false", "false", "2", "true"), kNuzlocke, nuzlocke},
      {gems, kNormal, normal},
      {gems, kChallenge, challenge},
      {gems, kSoulGems, gems},
      {gems, kNuzlocke, nuzlocke},
      {Settings("true", "false", "2", "true"), kNormal, normal},
      {Settings("true", "false", "2", "false"), kChallenge, Settings("false", "false", "2", "false")},
      {Settings("true", "false", "2", "true"), kSoulGems, Settings("true", "false", "2", "true")},
      {Settings("true", "false", "2", "true"), kNuzlocke, Settings("false", "true", "2", "true")},
      {nuzlocke, kNormal, normal},
      {nuzlocke, kChallenge, challenge},
      {nuzlocke, kSoulGems, gems},
      {nuzlocke, kNuzlocke, nuzlocke},
      {Settings("false", "true", "2", "true"), kNormal, normal},
      {Settings("false", "true", "0", "true"), kChallenge, Settings("false", "false", "0", "true")},
      {Settings("false", "true", "2", "true"), kSoulGems, Settings("true", "false", "2", "true")},
  };
  for (const Change& change : changes) {
    CHECK(ChangeMode(change.from, change.to) == change.after);
    CHECK(ModeOf(change.after) == change.to);
  }
  // Once round leaves nothing behind.
  ModeValues round = normal;
  for (int i = 0; i < 4; ++i) round = ChangeMode(round, NextMode(ModeOf(round), true));
  CHECK(round == normal);

  // Settings of the mode that is chosen, and lines nobody here knows, stay as they are.
  const ModeValues more = {{"new_thing", "7"}, {"run_team_size", "2"}, {"run_shop", "true"}};
  CHECK(ChangeMode(more, kNormal) ==
        ModeValues({{"new_thing", "7"}, {"run_team_size", "0"}, {"run_shop", "true"}, {"run_soul_gems", "false"}, {"run_nuzlocke", "false"},
                    {"run_no_healing", "false"}}));
  CHECK(ChangeMode({}, kNuzlocke) == ModeValues({{"run_soul_gems", "false"}, {"run_nuzlocke", "true"}}));
}

// The rows of a challenge's own rules.
void TestChallengeRules() {
  // 1 to 6 and round; no limit only with no healing or in a run.
  for (int size = 1; size <= 6; ++size) {
    const ModeValues now = Settings("false", "false", std::to_string(size).c_str(), "false");
    CHECK(NextTeamSize(now, 1) == size % 6 + 1 && NextTeamSize(now, -1) == (size == 1 ? 6 : size - 1));
  }
  for (const ModeValues& now : {Settings("false", "false", "6", "true"), Settings("true", "false", "6", "false"), Settings("false", "true", "6", "false")}) {
    CHECK(NextTeamSize(now, 1) == 0 && NextTeamSize(now, -1) == 5);
  }
  CHECK(NextTeamSize(Settings("false", "false", "0", "true"), 1) == 1 && NextTeamSize(Settings("true", "false", "0", "false"), -1) == 6);
  CHECK(NextTeamSize(Settings("false", "false", "0", "false"), 1) == 1 && NextTeamSize(Settings("false", "false", "0", "false"), -1) == 6);

  CHECK(SetNoHealing(Settings("false", "false", "2", "false"), true) == Settings("false", "false", "2", "true"));
  // The gates open in a run or by a Challenge's rules, never in the normal game; the switch alone makes no Challenge.
  CHECK(GatesOpenIn(true, true, 0, false) && GatesOpenIn(true, false, 2, false) && GatesOpenIn(true, false, 0, true));
  CHECK(!GatesOpenIn(true, false, 0, false) && !GatesOpenIn(false, true, 2, true));
  CHECK(ModeOf({{"run_gates_open", "true"}}) == Mode::kNormal);
  CHECK(SetNoHealing(Settings("false", "false", "2", "true"), false) == Settings("false", "false", "2", "false"));
  // Its only rule goes: a limit instead, or it would be the normal game. A run needs none.
  CHECK(SetNoHealing(Settings("false", "false", "0", "true"), false) == Settings("false", "false", "3", "false"));
  CHECK(SetNoHealing(Settings("true", "false", "0", "true"), false) == Settings("true", "false", "0", "false"));
}

// What the player reads about a limit.
void TestLimitTexts() {
  CHECK(TeamFullText(1, false) == "At most 1 Skylander per level. Change it: Options > Game mode.");
  CHECK(TeamFullText(3, false) == "At most 3 different Skylanders per level. Change it: Options > Game mode.");
  CHECK(TeamFullText(1, true) == "H\xC3\xB6" "chstens 1 Skylander pro Level. \xC3\x84ndern: Optionen > Spielmodus.");
  CHECK(TeamFullText(3, true) == "H\xC3\xB6" "chstens 3 verschiedene Skylander pro Level. \xC3\x84ndern: Optionen > Spielmodus.");

  CHECK(ChallengeText(1, false) == "Challenge is on: at most 1 Skylander per level. Change it: Options > Game mode.");
  CHECK(ChallengeText(2, false) == "Challenge is on: at most 2 Skylanders per level. Change it: Options > Game mode.");
  CHECK(ChallengeText(1, true) ==
        "Herausforderung ist an: h\xC3\xB6" "chstens 1 Skylander pro Level. \xC3\x84ndern: Optionen > Spielmodus.");

  // A limit from before next to the normal game: said until the line is there.
  const std::string old_file = "run_soul_gems=false\r\nrun_team_size=1\r\n";
  const ModeValues limit = Settings("false", "false", "1", "false");
  CHECK(ChallengeUntold(limit, old_file) && ChallengeUntold(limit, ""));
  for (const std::string& before : {old_file, std::string()}) {
    const std::string told = SetModeLine(before, kChallengeTold, "true");
    CHECK(!ChallengeUntold(limit, told) && ParseModeFile(told) == ParseModeFile(before));
  }
  CHECK(ChallengeUntold(limit, "not_challenge_told=true\n"));
  // Not in a run, without a limit, or in the normal game.
  CHECK(!ChallengeUntold(Settings("true", "false", "1", "false"), "") && !ChallengeUntold(Settings("false", "true", "1", "false"), ""));
  CHECK(!ChallengeUntold(Settings("false", "false", "0", "true"), "") && !ChallengeUntold(Settings("false", "false", "0", "false"), ""));
}

// The page "Game mode": a copy, stored in one go.
void TestModePage() {
  using enum Mode;
  // A friend's code on the page: its mode and rules, stored like any other change.
  ModePage taken(Settings("false", "false", "0", "false"));
  taken.Take({{"run_nuzlocke", "true"}, {"run_team_size", "4"}});
  CHECK(taken.mode() == kNuzlocke && taken.Number("run_team_size") == 4 && !taken.Changes().empty());
  const std::string crlf = "run_soul_gems=true\r\nrun_shop=true\r\nnew_thing=7\r\nrun_team_size=1\nrun_team_size=2";
  for (const std::string& file : {std::string(), crlf}) {
    for (const ModeValues& opened : {Settings("false", "false", "0", "false"), Settings("false", "false", "2", "true"),
                                     Settings("true", "false", "2", "false"), Settings("false", "true", "5", "true")}) {
      ModePage page(opened);
      CHECK(page.Changes().empty() && page.FileText(file) == file);
      // Once round: as it was opened, a run's own limit too, and the file the same to the byte.
      for (int i = 0; i < 4; ++i) {
        if (i) CHECK(page.mode() != ModeOf(opened) && !page.Changes().empty() && page.FileText(file) != file);
        page.StepMode(true);
      }
      CHECK(page.values() == opened && page.Changes().empty() && page.FileText(file) == file);
    }
  }
  // Past a mode with something set there, and round again: what the page was opened with.
  ModePage page(Settings("true", "false", "2", "false"));
  page.StepTeamSize();
  CHECK(page.Number("run_team_size") == 3 && page.Changes() == ModeValues({{"run_team_size", "3"}}));
  page.StepMode(true);
  CHECK(page.values() == Settings("false", "true", "2", "false"));
  page.StepMode(true);
  CHECK(page.values() == Settings("false", "false", "0", "false"));
  page.StepMode(true);
  CHECK(page.mode() == kChallenge && page.Number("run_team_size") == 2);
  page.SwitchNoHealing();
  CHECK(page.On("run_no_healing") && page.TurnsOn("run_no_healing"));
  // One text for all of it: the lines that are there replaced, the others added, everything else kept.
  CHECK(page.FileText("run_soul_gems=true\nnew_thing=7\nrun_team_size=2\n") ==
        "run_soul_gems=false\nnew_thing=7\nrun_team_size=2\nrun_nuzlocke=false\nrun_no_healing=true\n");
  page.StepMode(false);
  CHECK(page.mode() == kSoulGems && page.Changes().empty());
  // Nuzlocke not offered: the normal game comes after the Soul Gem run.
  page.StepMode(false);
  CHECK(page.mode() == kNormal);

  // A switch alone: its line only. The first time every setting.
  ModePage shop({{"run_soul_gems", "true"}, {"run_nuzlocke", "false"}, {"run_shop", "false"}, {"run_redraw", "3"}});
  shop.Switch("run_shop");
  shop.StepRedraw();
  CHECK(shop.On("run_shop") && shop.Number("run_redraw") == 0);
  CHECK(shop.FileText("run_level_pick=true\n") == "run_level_pick=true\nrun_shop=true\nrun_redraw=0\n");
  CHECK(shop.FileText("") == "run_soul_gems=true\nrun_nuzlocke=false\nrun_shop=true\nrun_redraw=0\n");
  CHECK(shop.FileText("challenge_told=true\n") == "challenge_told=true\n" + shop.FileText(""));
  shop.Switch("run_shop");
  CHECK(shop.Changes() == ModeValues({{"run_redraw", "0"}}));
}

// The owner, 2026-12-24: a Soul Gem brings a random Skylander instead of its own (run_gem_random).
void TestRandomGems() {
  const std::string_view kGames[] = {"Spyro's Adventure", "Giants", "Swap Force", "Trap Team", "SuperChargers", "Imaginators"};
  const auto fixed = [](uint32_t seed) { return Random([seed] { return seed; }); };
  CHECK(GemSkylanders("Spyro's Adventure").size() == 32);  // all but Dark Spyro
  CHECK(GemSkylanders("Giants").size() == 16);
  CHECK(GemSkylanders("Trap Team").size() == 36);
  CHECK(GemSkylanders("SuperChargers").size() == 18);  // its own ten and the eight remade ones
  for (const bool random : {false, true}) {  // a battle class's gem
    RunState s;
    CHECK(OpenGem(s, "Imaginators", "Bowslinger", random, fixed(1)).empty() && s.open.empty() && s.gems_opened.empty());
    CHECK(!OpenGem(s, "Imaginators", "DrKrankcase", random, fixed(1)).empty());
  }
  {
    // A remade one's gem brings somebody of the deal, and its own Skylander with the switch off.
    size_t own = 0;
    for (uint32_t seed = 1; seed < 60; ++seed) {
      RunState s;
      const std::string joins = OpenGem(s, "SuperChargers", "Stealth Elf", true, fixed(seed));
      CHECK(!joins.empty());
      CHECK(OpenGem(s, "SuperChargers", "Stealth Elf", true, fixed(seed)).empty());  // told twice
      own += joins == "Stealth Elf" ? 1 : 0;
    }
    CHECK(own < 15);
    RunState s;
    CHECK(OpenGem(s, "SuperChargers", "Stealth Elf", false, fixed(1)) == "Stealth Elf");
  }
  CHECK(GemSkylanders("Unknown game").empty());
  for (const std::string_view game : kGames) {
    const std::vector<std::string> gems = GemSkylanders(game);
    CHECK(gems.size() > 4);
    // The order the gems are found in: as listed, and backwards.
    for (const bool backwards : {false, true}) {
      for (const uint32_t seed : {1u, 2u, 77u, 0xFFFFFFFFu}) {
        RunState s;
        std::string came;
        for (size_t i = 0; i < gems.size(); ++i) {
          const std::string& gem = gems[backwards ? gems.size() - 1 - i : i];
          // The game is left and started again after every gem.
          s = ParseRunState(FormatRunState(s));
          const std::string joins = OpenGem(s, game, gem, true, fixed(seed));
          CHECK(s.seed == seed);
          if (!joins.empty()) {
            CHECK(!ListHas(came, joins) && !IsStarter(game, joins) && ListHas(s.open, joins));  // nobody twice
            came = ListAdd(came, joins);
          }
          // The same gem again (its movie and the save, a second slot): nobody.
          const std::string before = FormatRunState(s);
          CHECK(OpenGem(s, game, gem, true, fixed(seed)).empty() && FormatRunState(s) == before);
        }
        // Everyone with a gem came.
        for (const std::string& name : gems) CHECK(IsStarter(game, name) || ListHas(came, name));
      }
    }
    // Who is in a gem doesn't depend on when it is found: the first one opened brings the deal's.
    const GemDeal deal = DealGems(5, game);
    CHECK(deal.of_gem.size() == gems.size() && DealGems(5, game).of_gem == deal.of_gem && DealGems(6, game).of_gem != deal.of_gem);
    size_t own = 0;
    for (size_t i = 0; i < gems.size(); ++i) {
      RunState s;
      const std::string joins = OpenGem(s, game, gems[i], true, fixed(5));
      if (!deal.of_gem[i].empty()) CHECK(joins == deal.of_gem[i]);
      else CHECK(!joins.empty());  // a left-over gem: somebody else, while there is one
      own += joins == gems[i] ? 1 : 0;
    }
    CHECK(own < gems.size() / 2);  // shuffled
  }
  // The file: the same deal on every compiler (another player's own copy, a later version).
  CHECK(DealGems(1, "Giants").of_gem == DealGems(ParseRunState("open=\ndone=\nseed=1\n").seed, "Giants").of_gem);
  {
    // Any Skylander can be in any gem.
    std::string seen;
    for (uint32_t seed = 1; seed < 400; ++seed) {
      const std::string name = DealGems(seed, "Giants").of_gem[0];
      if (!name.empty() && !ListHas(seen, name)) seen = ListAdd(seen, name);
    }
    size_t starters = 0;
    for (const std::string& name : GemSkylanders("Giants")) starters += IsStarter("Giants", name) ? 1 : 0;
    CHECK(SplitList(seen).size() == GemSkylanders("Giants").size() - starters);
  }
  {
    // Switched off: a gem brings its own, and the file stays as an older version wrote it.
    RunState s;
    CHECK(OpenGem(s, "Giants", "Pop Fizz", false, fixed(9)) == "Pop Fizz");
    CHECK(OpenGem(s, "Giants", "Pop Fizz", false, fixed(9)).empty());
    CHECK(OpenGem(s, "Giants", "Tree Rex", false, fixed(9)).empty());  // a starter
    CHECK(s.seed == 0 && s.gems_opened.empty());
    CHECK(FormatRunState(s) == "open=" + WithStarters("Pop Fizz", "Giants") + "\ndone=\n");
    CHECK(ListHas(s.open, "Tree Rex"));
    // Switched on in the middle of the run: Pop Fizz's gem counts as opened, Pop Fizz comes from no other one.
    CHECK(OpenGem(s, "Giants", "Pop Fizz", true, fixed(9)).empty() && s.seed == 9);
    for (const std::string& gem : GemSkylanders("Giants")) CHECK(OpenGem(s, "Giants", gem, true, fixed(1)) != "Pop Fizz");
    for (const std::string& name : GemSkylanders("Giants")) CHECK(ListHas(s.open, name));
    CHECK(s.seed == 9);  // drawn once
  }
  {
    // Off again after a few random ones: its own if that one is still locked, else another; everyone still comes.
    RunState s;
    const std::vector<std::string> gems = GemSkylanders("Trap Team");
    for (size_t i = 0; i < gems.size(); ++i) {
      const bool random = i < 10;
      const std::string before = s.open;
      const std::string joins = OpenGem(s, "Trap Team", gems[i], random, fixed(3));
      if (!random && !IsStarter("Trap Team", gems[i])) {
        CHECK(!joins.empty());
        if (!ListHas(before, gems[i])) CHECK(joins == gems[i]);
      }
    }
    for (const std::string& name : gems) CHECK(ListHas(s.open, name));
  }
  {
    // The first game's levels bring Bash and three more as well: his gem's Skylander is in the run then, another comes.
    RunState s;
    s.seed = 4;
    s.open = "Bash";
    const GemDeal deal = DealGems(4, "Spyro's Adventure");
    const std::vector<std::string> gems = GemSkylanders("Spyro's Adventure");
    for (size_t i = 0; i < gems.size(); ++i) {
      if (deal.of_gem[i] != "Bash") continue;
      const std::string joins = OpenGem(s, "Spyro's Adventure", gems[i], true, fixed(4));
      CHECK(!joins.empty() && joins != "Bash");
    }
    CHECK(OpenGem(s, "Spyro's Adventure", "Boomer", false, fixed(4)) == "Boomer");
  }
  // The profile's game mode keeps the switch.
  CHECK(ParseModeFile("run_gem_random=true\n").size() == 1);
}

// Core of Light #284: choosing after a level, coins, the shop.
void TestChoices() {
  const std::string_view game = "Giants";
  std::vector<std::string> story;
  for (int i = 1; i <= 16; ++i) story.push_back("Level_" + std::to_string(200 + i));
  const size_t all = Locked(game, "");
  const size_t per_level = RewardCount(all, story.size());
  CHECK(per_level >= 2);  // both ways differ only then

  {
    // The run as it was: all at random, no choice, no coins, and a file an older version reads.
    RunState s;
    const auto freed = FinishLevel(s, game, "Level_201", story, {}, Counting());
    CHECK(freed.size() == per_level);
    CHECK(s.picks == 0 && s.offer.empty() && s.coins == 0 && s.shop.empty());
    CHECK(FormatRunState(s) == "open=" + s.open + "\ndone=Giants/Level_201\n");
    CHECK(FinishLevel(s, game, "Level_201", story, {}, Counting()).empty());  // played again
    CHECK(FinishLevel(s, game, "Level_Hub_2_Stage_4", story, {}, Counting()).empty());
  }
  {
    // Both ways on: one is chosen, the rest come at random.
    RunState s;
    const auto freed = FinishLevel(s, game, "Level_201", story, {true, true, false}, Counting());
    CHECK(freed.size() == per_level - 1);
    CHECK(s.picks == 1);
    const auto offer = SplitList(s.offer);
    CHECK(offer.size() == kOfferSize);
    for (const std::string& name : offer) CHECK(!ListHas(s.open, name));
    CHECK(!TakeOffer(s, game, "Tree Rex", Counting()));  // a starter, not offered
    RunState found = s;
    found.open = ListAdd(found.open, offer[1]);  // came free some other way before the choice
    CHECK(!TakeOffer(found, game, offer[1], Counting()) && found.picks == 1);
    CHECK(TakeOffer(s, game, NameKey(offer[1]), Counting()));
    CHECK(ListHas(s.open, offer[1]) && !ListHas(s.open, offer[0]));
    CHECK(s.picks == 0 && s.offer.empty());
    CHECK(!TakeOffer(s, game, offer[0], Counting()) && !DeclineOffer(s, game, Counting()));
  }
  {
    // Only choosing: every Skylander of the level is a choice, and saying no twice pays for one in the shop.
    RunState s;
    CHECK(FinishLevel(s, game, "Level_201", story, {false, true, false}, Counting()).empty());
    CHECK(s.picks == per_level);
    CHECK(DeclineOffer(s, game, Counting()));
    CHECK(s.coins == kCoinsDeclined && s.picks == per_level - 1);
    CHECK(SplitList(s.offer).size() == kOfferSize);
    CHECK(DeclineOffer(s, game, Counting()));
    CHECK(s.coins == kShopPrice);
    // Without the shop nothing takes coins, so there are none.
    if (s.picks > 0) CHECK(DeclineOffer(s, game, Counting(), false) && s.coins == kShopPrice);
  }
  {
    // Neither: the level counts, nobody comes.
    RunState s;
    CHECK(FinishLevel(s, game, "Level_201", story, {false, false, false}, Counting()).empty());
    CHECK(s.picks == 0 && ListHas(s.done, "Giants/Level_201"));
  }
  {
    // The shop: stock per level, one buy per price, the place stays empty.
    RunState s;
    const RunRules rules{false, false, true};
    FinishLevel(s, game, "Level_201", story, rules, Counting());
    CHECK(s.coins == kCoinsLevel);
    const auto stock = SplitList(s.shop);
    CHECK(stock.size() == kShopSize);
    CHECK(!Buy(s, stock[0]));  // too few coins
    CHECK(s.coins == kCoinsLevel && !ListHas(s.open, stock[0]));
    s.coins = kShopPrice + 5;
    CHECK(!Buy(s, "Tree Rex"));
    CHECK(Buy(s, stock[0]));
    CHECK(s.coins == 5 && ListHas(s.open, stock[0]) && SplitList(s.shop).size() == kShopSize - 1);
    FinishLevel(s, game, "Level_202", story, rules, Counting());
    CHECK(SplitList(s.shop).size() == kShopSize && !ListHas(s.shop, stock[0]));
  }
  {
    // Kept in the file, and a file edited by hand can't break it.
    RunState s;
    FinishLevel(s, game, "Level_201", story, {true, true, true}, Counting());
    const RunState back = ParseRunState(FormatRunState(s));
    CHECK(back.open == s.open && back.offer == s.offer && back.shop == s.shop);
    CHECK(back.coins == s.coins && back.picks == s.picks);
    const RunState odd = ParseRunState("coins=-5\npicks=many\nopen=Bash\n");
    CHECK(odd.coins == 0 && odd.picks == 0 && odd.open == "Bash");
    CHECK(ParseRunState("coins=4000000000\n").coins == kMaxCoins);
  }
  {
    // Another game is running: names it doesn't know are replaced, the others stay.
    RunState s;
    s.picks = 1;
    s.offer = "Ambush;Bash;Zap";  // Ambush is a Sensei
    RefreshOffer(s, "Spyro's Adventure", Counting());
    CHECK(!ListHas(s.offer, "Ambush") && ListHas(s.offer, "Bash") && ListHas(s.offer, "Zap"));
    // Only those with a Soul Gem left: they are offered then, and an offer stays the same when it is looked at again.
    for (const std::string& name : RewardCandidates("Spyro's Adventure")) s.open = ListAdd(s.open, name);
    RefreshOffer(s, "Spyro's Adventure", Counting());
    CHECK(s.picks == 1 && SplitList(s.offer).size() == kOfferSize);
    for (const std::string& name : SplitList(s.offer)) CHECK(HasSoulGem("Spyro's Adventure", name) && !ListHas(s.open, name));
    const std::string offer = s.offer;
    RefreshOffer(s, "Spyro's Adventure", Counting());
    CHECK(s.offer == offer);
    // Everyone free: nothing is left to choose.
    for (const SkylanderInfo& sky : AllSkylanders()) {
      if (IsRunCharacter(sky)) s.open = ListAdd(s.open, std::string(CharacterName(sky)));
    }
    RefreshOffer(s, "Spyro's Adventure", Counting());
    CHECK(s.picks == 0 && s.offer.empty());
  }
  {
    // Spyro's Adventure through its whole story: every level has a choice and a full shop, long after the four without a
    // Soul Gem are out; without the choice a level brings nobody then.
    std::vector<std::string> levels;
    for (int i = 1; i <= 21; ++i) levels.push_back("Level_" + std::to_string(500 + i));
    RunState s, plain;
    const Random random = Counting();
    for (size_t i = 0; i < levels.size(); ++i) {
      FinishLevel(s, "Spyro's Adventure", levels[i], levels, {false, true, true}, random);
      CHECK(s.picks == 1 && SplitList(s.offer).size() == kOfferSize && SplitList(s.shop).size() == kShopSize);
      CHECK(TakeOffer(s, "Spyro's Adventure", SplitList(s.offer).front(), random));
      const auto freed = FinishLevel(plain, "Spyro's Adventure", levels[i], levels, {}, random);
      CHECK(freed.size() == (i < RewardCandidates("Spyro's Adventure").size() ? 1u : 0u));
      CHECK(plain.picks == 0);
      CHECK(OnlyGemsLeft(plain, "Spyro's Adventure") == (i + 1 >= RewardCandidates("Spyro's Adventure").size()));
    }
  }
  {
    // Choosing through the whole story frees everyone, as the random way does.
    RunState s;
    const Random random = Counting();
    for (const std::string& level : story) {
      FinishLevel(s, game, level, story, {false, true, false}, random);
      while (s.picks > 0) CHECK(TakeOffer(s, game, SplitList(s.offer).front(), random));
    }
    CHECK(Locked(game, s.open) == 0);
  }
}

// "Only my figures" in a Nuzlocke run.
void TestVersionsToList() {
  using Flags = std::vector<bool>;
  CHECK(VersionsToList({}, {}).empty());
  CHECK((VersionsToList({true, false, true}, {false, false, false}) == Flags{true, false, true}));   // his own only
  CHECK((VersionsToList({false, false, false}, {false, false, false}) == Flags{true, false, false}));  // from a pack
  CHECK((VersionsToList({false, false, false}, {true, false, false}) == Flags{false, true, false}));   // the first fell
  CHECK((VersionsToList({true, false, false}, {true, false, false}) == Flags{true, true, false}));     // his own fell
  CHECK((VersionsToList({true, false}, {true, true}) == Flags{true, false}));
  CHECK((VersionsToList({false, false}, {true, true}) == Flags{true, false}));  // the card stays, as a fallen one
}

// Magic items, traps and creation crystals locked at first (run_items_locked).
void TestItemsLocked() {
  const auto named = [](std::string_view name) -> const SkylanderInfo& {
    for (const SkylanderInfo& sky : AllSkylanders()) {
      if (sky.name == name) return sky;
    }
    CHECK(false);
    return AllSkylanders().front();
  };
  // One name for all versions; packs, trophies and characters have none.
  CHECK(ExtraOf(named("Anvil Rain")) == "Anvil Rain");
  CHECK(ExtraOf(named("Spyro")).empty());
  size_t items = 0, traps = 0, crystals = 0;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    const std::string_view extra = ExtraOf(sky);
    items += sky.category == "Items" && !extra.empty();
    traps += sky.category == "Traps" && !extra.empty();
    crystals += sky.category == "Creation Crystals" && !extra.empty();
    if (sky.category == "Traps" || sky.category == "Creation Crystals") CHECK(!extra.empty());
    if (sky.category == "Adventure Packs" || sky.category == "Vehicles" || sky.category == "Sidekicks") CHECK(extra.empty());
    if (sky.id >= 3500 && sky.id <= 3503) CHECK(extra.empty());  // SuperChargers' trophies open races
    if ((sky.id >= 300 && sky.id <= 311) || sky.id == 3300 || sky.id == 3301) CHECK(extra.empty());  // the packs open levels
  }
  CHECK(items > 20 && traps > 40 && crystals > 10);
  CHECK(ExtraName("Earth Trap", true) == "Erd-Falle");
  CHECK(ExtraName("Fire Creation Crystal", true) == "Feuerkreationskristall");
  CHECK(ExtraName("Fire Creation Crystal", false) == "Fire Creation Crystal");
  CHECK(ExtraName("Anvil Rain", true) == "Anvil Rain");
  // The message after a level: a crystal or trap keeps its name also among many (review 2026-12-26).
  const auto told = [](const std::vector<std::string>& extras, bool german) {
    std::string line;
    const auto name = [german](const std::string& extra) { return ExtraName(extra, german); };
    for (const std::string& one : ExtrasTold(extras, name, german)) line += (line.empty() ? "" : "|") + one;
    return line;
  };
  CHECK(told({}, false).empty());
  CHECK(told({"Anvil Rain", "Winged Boots"}, false) == "Anvil Rain|Winged Boots");
  CHECK(told({"Anvil Rain", "Water Creation Crystal", "Winged Boots"}, false) == "Water Creation Crystal|2 magic items");
  CHECK(told({"Anvil Rain", "Air Trap", "Fire Trap"}, true) == "Luft-Falle|Feuer-Falle|Anvil Rain");
  CHECK(told({"Air Trap", "Fire Trap", "Dark Trap", "Anvil Rain", "Winged Boots"}, true) == "3 Fallen|2 magische Objekte");

  const std::vector<std::string> games{"Spyro's Adventure", "Giants",        "Swap Force",
                                       "Trap Team",         "SuperChargers", "Imaginators"};
  for (size_t g = 0; g < games.size(); ++g) {
    const auto order = ExtraOrder(games[g]);
    CHECK(!order.empty());
    // Every name in it is a real one, once.
    std::set<std::string_view> known, listed(order.begin(), order.end());
    for (const SkylanderInfo& sky : AllSkylanders()) known.insert(ExtraOf(sky));
    CHECK(listed.size() == order.size());
    for (const std::string_view extra : order) CHECK(known.contains(extra));
    // And no item a game can take is missing.
    for (const SkylanderInfo& sky : AllSkylanders()) {
      const auto of = std::find(games.begin(), games.end(), sky.game);
      if (sky.category != "Items" || ExtraOf(sky).empty() || size_t(of - games.begin()) > g) continue;
      CHECK(listed.contains(ExtraOf(sky)));
    }
    // Never locked: what the story needs.
    const RunState fresh;
    CHECK(!ExtraLocked(fresh, games[g], ""));
    CHECK(!ExtraLocked(fresh, games[g], "Water Trap"));
    CHECK(!ExtraLocked(fresh, games[g], "Life Trap"));
    CHECK(ExtraLocked(fresh, games[g], "Hidden Treasure"));
    CHECK(ExtraLocked(fresh, games[g], "Air Trap") == (g == 3));
    CHECK(!ExtraLocked(fresh, games[g], "Fire Creation Crystal"));
  }
  CHECK(ExtraOrder("").empty() && !ExtraLocked({}, "", "Hidden Treasure"));

  // Spread over the story: never more than one apart, everything free with the last level, in the list's order.
  const size_t levels[] = {22, 14, 17, 19, 14, 12};
  const size_t most[] = {1, 1, 1, 2, 2, 3};
  for (size_t g = 0; g < games.size(); ++g) {
    std::vector<std::string> names;
    for (size_t i = 0; i < levels[g]; ++i) names.push_back("level_" + std::to_string(i));
    RunState run;
    if (g == 5) FirstCrystal(run, games[g], "Air Creation Crystal");
    size_t all = SplitList(run.extras).size(), before = most[g];
    for (size_t i = 0; i < names.size(); ++i) {
      const size_t now = FinishExtras(run, games[g], names[i], names).size();
      run.done = ListAdd(run.done, LevelKey(games[g], names[i]));
      CHECK(now <= before);
      before = now;
      all += now;
      if (i == 0) CHECK(now == most[g]);
      if (g == 3 && i == 1) CHECK(!ExtraLocked(run, games[g], "Tech Trap"));  // long before Time Town
    }
    CHECK(all == ExtraOrder(games[g]).size());
    for (const std::string_view extra : ExtraOrder(games[g])) CHECK(!ExtraLocked(run, games[g], extra));
  }
  // Without a first crystal the crystals wait, and come with the last level all the same.
  {
    RunState run;
    const std::vector<std::string> two{"level_a", "level_b"};
    for (const std::string& extra : FinishExtras(run, games[5], "level_a", two)) CHECK(!extra.ends_with("Crystal"));
    run.done = LevelKey(games[5], "level_a");
    FinishExtras(run, games[5], "level_b", two);
    CHECK(SplitList(run.extras).size() == ExtraOrder(games[5]).size());
  }

  // Eight over three levels: 3, 3, 2. None for a replay.
  const std::string game = games[0];
  const std::vector<std::string> story{"level_a", "level_b", "level_c"};
  RunState s;
  const auto finish = [&](std::string_view level) {
    const std::vector<std::string> freed = FinishExtras(s, game, level, story);
    s.done = ListAdd(s.done, LevelKey(game, level));  // FinishLevel's part
    return freed;
  };
  CHECK((finish("level_a") == std::vector<std::string>{"Hidden Treasure", "Winged Boots", "Anvil Rain"}));
  CHECK(!ExtraLocked(s, game, "Anvil Rain") && ExtraLocked(s, game, "Sparx Dragonfly"));
  CHECK(finish("level_a").empty());
  // What the menu can put on comes first.
  CHECK((FinishExtras(s, game, "level_b", story, {NameKey("Time Twister")}) ==
         std::vector<std::string>{"Time Twister", "Sparx Dragonfly", "Ghost Swords"}));
  s.done = ListAdd(s.done, LevelKey(game, "level_b"));
  CHECK(finish("level_c").size() == 2);
  for (const std::string_view extra : ExtraOrder(game)) CHECK(!ExtraLocked(s, game, extra));
  // Kept in the run file, and free in a later game too; a file without the line reads as before.
  CHECK(ParseRunState(FormatRunState(s)).extras == s.extras);
  CHECK(FormatRunState(RunState{}).find("extras=") == std::string::npos);
  CHECK(!ExtraLocked(s, games[1], "Hidden Treasure") && ExtraLocked(s, games[1], "Dragonfire Cannon"));

  // The switch came on after two levels: what they would have brought, once; after the whole story all.
  RunState late;
  late.done = ListAdd(LevelKey(game, "level_a"), LevelKey(game, "level_b"));
  CHECK(!CatchUpExtras(late, games[1], story));  // another game's levels don't count
  CHECK(CatchUpExtras(late, game, story) && SplitList(late.extras).size() == 6);
  CHECK(!CatchUpExtras(late, game, story));
  late.done = ListAdd(late.done, LevelKey(game, "level_c"));
  CHECK(CatchUpExtras(late, game, story) && !ExtraLocked(late, game, "Healing Elixir"));
  CHECK(!CatchUpExtras(late, game, story));
  RunState none;
  CHECK(!CatchUpExtras(none, game, story) && none.extras.empty());

  // Imaginators' crystals: all open until the first one goes on, from then on only that one, and levels bring the others.
  const std::string im = games[5];
  RunState c;
  CHECK(FinishExtras(c, im, "level_a", {}) == std::vector<std::string>{"Hidden Treasure"});  // a game without a list: one each
  c.done = LevelKey(im, "level_a");
  CHECK(FinishExtras(c, im, "level_b", {}) == std::vector<std::string>{"Bronze Mystery Chest"});  // no crystal before the first
  CHECK(!FirstCrystal(c, im, "Hidden Treasure") && !FirstCrystal(c, game, "Air Creation Crystal"));
  CHECK(FirstCrystal(c, im, "Air Creation Crystal") && !FirstCrystal(c, im, "Magic Creation Crystal"));
  CHECK(!ExtraLocked(c, im, "Air Creation Crystal") && ExtraLocked(c, im, "Magic Creation Crystal"));
  CHECK(FinishExtras(c, im, "level_b", {}) == std::vector<std::string>{"Magic Creation Crystal"});
}

}  // namespace

// The level of each Soul Gem, the shop's missed ones first, and a gem out of a level played again.
void TestMissedGems() {
  // Every gem of these games in one level; Swap Force's two in its hub in none, SuperChargers' shop gems neither.
  const std::pair<std::string_view, size_t> kWithout[] = {
      {"Spyro's Adventure", 0}, {"Giants", 0}, {"Swap Force", 2}, {"Trap Team", 0}};
  for (const auto& [game, without] : kWithout) {
    size_t none = 0;
    for (const std::string& gem : GemSkylanders(game)) {
      if (!GemLevel(game, gem).empty()) continue;
      ++none;
      if (without == 0) std::printf("no level: %s, %s\n", std::string(game).c_str(), gem.c_str());
    }
    CHECK(none == without);
  }
  for (const std::string& gem : GemSkylanders("SuperChargers")) CHECK(GemLevel("SuperChargers", gem).empty());
  size_t known = 0;
  for (const std::string& gem : GemSkylanders("Imaginators")) known += GemLevel("Imaginators", gem).empty() ? 0 : 1;
  CHECK(known == 17);  // all names of the table are the catalog's
  CHECK(GemLevel("Spyro's Adventure", "chop chop") == "Level_027");
  CHECK(GemLevel("Swap Force", "Hoot Loop").empty());

  const std::string game = "Giants";
  RunState s;
  s.done = LevelKey(game, "Level_206") + ";" + LevelKey(game, "Level_208_Ice") + ";" + LevelKey("Trap Team", "Level_306_Copter");
  CHECK((MissedGems(s, game, false) == std::vector<std::string>{"Crusher", "Thumpback"} ||
         MissedGems(s, game, false) == std::vector<std::string>{"Thumpback", "Crusher"}));
  s.open = "Crusher";
  CHECK(MissedGems(s, game, false) == std::vector<std::string>{"Thumpback"});
  // The shop: the missed one in it after every level, whatever else is dealt.
  for (const bool seller : {false, true}) {
    for (uint32_t start = 0; start < 40; ++start) {
      uint32_t n = start * 7919;
      const Random random = [&n] { return n += 104729; };
      RunState shop = s;
      FinishLevel(shop, game, "Level_201", {"Level_201", "Level_200"},
                  {.random = false, .shop = true, .seller = seller, .missed = true}, random);
      CHECK(ListHas(shop.shop, "Thumpback") && ListHas(shop.shop, "Hot Dog"));
      CHECK(SplitList(shop.shop).size() == kShopSize && !ListHas(shop.shop, "Crusher"));
      const std::string before = shop.shop;
      const auto refresh = [&] { (seller ? RefreshWares : RefreshShop)(shop, game, random, MissedGems(shop, game, false)); };
      refresh();
      CHECK(shop.shop == before);
      // The gem was found after all: somebody else takes the place, and what was bought stays empty.
      shop.open = ListAdd(shop.open, "Thumpback");
      refresh();
      CHECK(!ListHas(shop.shop, "Thumpback") && ListHas(shop.shop, "Hot Dog") && SplitList(shop.shop).size() == kShopSize);
      shop.coins = kShopPrice;
      CHECK(Buy(shop, "Hot Dog"));
      refresh();
      CHECK(SplitList(shop.shop).size() == kShopSize - 1 && !ListHas(shop.shop, "Hot Dog"));
    }
  }
  // Random gems: who the run's seed put into the missed ones.
  RunState mixed = s;
  mixed.seed = 4711;
  const std::vector<std::string> gems = GemSkylanders(game), joins = GemJoiners(mixed, game);
  for (const std::string& name : MissedGems(mixed, game, true)) {
    CHECK(std::ranges::count(joins, name) >= 1 && !ListHas(mixed.open, name));
  }

  // Played again: the gem waits for the level's end; a level not finished yet doesn't make it wait.
  RunState again = s;
  CHECK(!WaitGem(again, game, "Ninjini") && again.gems_waiting.empty());
  CHECK(WaitGem(again, game, "Thumpback") && WaitGem(again, game, "Thumpback"));
  CHECK(again.gems_waiting == "Giants/Thumpback" && MissedGems(again, game, false).empty());
  const RunState read = ParseRunState(FormatRunState(again));
  CHECK(read.gems_waiting == again.gems_waiting);
  CHECK(TakeWaiting(again, game, "Level_206").empty() && !again.gems_waiting.empty());
  CHECK(TakeWaiting(again, "Trap Team", "Level_208_Ice").empty());
  CHECK(TakeWaiting(again, game, "Level_208_Ice") == std::vector<std::string>{"Thumpback"} && again.gems_waiting.empty());
}

// The shop after every level, every second or every third new one (run_shop_every).
void TestShopEvery() {
  RunState s;
  CHECK(ShopOpensIn(s, 0) == 0 && ShopOpensIn(s, 1) == 0 && ShopOpensIn(s, 2) == 2 && ShopOpensIn(s, 3) == 3);
  const uint32_t third[] = {2, 1, 0, 2, 1, 0}, second[] = {1, 0, 1, 0, 1, 0};
  for (int level = 0; level < 6; ++level) {
    s.done = ListAdd(s.done, LevelKey("Giants", "Level_" + std::to_string(level)));
    CHECK(ShopOpensIn(s, 1) == 0 && ShopOpensIn(s, 2) == second[level] && ShopOpensIn(s, 3) == third[level]);
    CHECK(ShopOpensIn(s, 99) == third[level]);
  }
  // Not shut for good behind the last level.
  RunState last;
  last.done = LevelKey("Giants", "a");
  CHECK(ShopOpensIn(last, 3, "Giants", {"a", "b"}) == 2 && ShopOpensIn(last, 3, "Giants", {"a"}) == 0);
  CHECK(NextShopEvery(1, 1) == 2 && NextShopEvery(3, 1) == 1 && NextShopEvery(1, -1) == 3 && NextShopEvery(0, 1) == 2);
  ModePage page({{"run_shop_every", "1"}});
  page.StepShopEvery();
  CHECK(page.Number("run_shop_every") == 2);
}

// The adventure packs' four ways (run_packs).
void TestPacks() {
  const Random random = Counting();
  const std::string game = "Trap Team";
  const std::vector<std::string> story = {"a", "b", "c", "d", "e", "f", "g"};
  CHECK(PackWayOf(1, true) == PackWay::kShop && PackWayOf(1, false) == PackWay::kLevels && PackWayOf(9, true) == PackWay::kOpen);
  CHECK(NextPackWay(0, 1, true) == 1 && NextPackWay(0, 1, false) == 2 && NextPackWay(2, -1, false) == 0 && NextPackWay(3, 1, true) == 0);
  CHECK(NextPackWay(1, 1, false) == 3);  // shown as by levels without a shop
  size_t figures = 0;
  for (const SkylanderInfo& sky : AllSkylanders()) figures += PackOf(sky).empty() ? 0 : 1;
  CHECK(figures >= 12);
  for (const std::string_view name : {"Spyro's Adventure", "Giants", "Swap Force", "Trap Team", "Imaginators"}) {
    CHECK(!PacksOf(name).empty());
    for (const std::string_view pack : PacksOf(name)) CHECK(IsPack(pack));
  }
  CHECK(PacksOf("SuperChargers").empty() && !IsPack("Volcanic Vault") && !IsPack("Spyro"));

  RunState s;
  CHECK(LockedPacks(s, game, PackWay::kOpen, story).empty() && LockedPacks(s, game, PackWay::kShop, story).size() == 4);
  CHECK(LockedPacks(s, game, PackWay::kStory, story).size() == 4 && LockedPacks(s, game, PackWay::kStory, {}).empty());
  CHECK(PackOpensIn(s, game, "Mirror of Mystery") == 3 && PackOpensIn(s, game, "Pirate Seas") == 0);
  for (size_t i = 0; i < story.size(); ++i) {
    s.done = ListAdd(s.done, LevelKey(game, story[i]));
    s.done = ListAdd(s.done, LevelKey("Giants", story[i]));  // another game's levels don't count here
    // The story's end opens the ones its levels weren't enough for.
    const size_t open = i + 1 == story.size() ? 4 : (i + 1) / 3;
    CHECK(LockedPacks(s, game, PackWay::kLevels, story).size() == 4 - open);
    CHECK(LockedPacks(s, game, PackWay::kStory, story).size() == (i + 1 == story.size() ? 0u : 4u));
  }

  // The end of the story opens the shop's too, and the shop has none any more.
  CHECK(LockedPacks(s, game, PackWay::kShop, story).empty() && PackWayNow(s, game, PackWay::kShop, story) == PackWay::kOpen);
  CHECK(PackWayNow(RunState{}, game, PackWay::kShop, story) == PackWay::kShop && PackWayNow(s, game, PackWay::kShop, {}) == PackWay::kShop);
  RunState end;
  for (const std::string& level : story) {
    FinishLevel(end, game, level, story, {.shop = true, .packs = true}, random);
    const std::vector<std::string> stock = SplitList(end.shop);
    CHECK(std::any_of(stock.begin(), stock.end(), IsPack) == (level != story.back()));
  }

  // The shop: one place of three is a pack's, until all are bought.
  for (const bool seller : {false, true}) {
    RunState run;
    RunRules rules{.shop = true, .seller = seller, .packs = true};
    for (size_t i = 0; i < 6; ++i) {
      FinishLevel(run, game, "level" + std::to_string(i), {}, rules, random);
      const std::vector<std::string> stock = SplitList(run.shop);
      CHECK(stock.size() == kShopSize && std::count_if(stock.begin(), stock.end(), IsPack) == (i < 4 ? 1 : 0));
      if (seller && i < 4) {
        CHECK(std::any_of(stock.begin(), stock.end(), [&](const std::string& name) { return !IsPack(name); }));
      }
      const std::string before = run.shop;
      RefreshPacks(run, game, PackWay::kShop, random);
      if (seller) RefreshWares(run, game, random);
      CHECK(SplitList(run.shop).size() == kShopSize);
      if (i >= 4) break;
      const auto pack = std::find_if(stock.begin(), stock.end(), IsPack);
      run.coins = kShopPrice;
      CHECK(ListHas(run.shop, *pack) && Buy(run, *pack) && ListHas(run.bought, *pack) && !ListHas(run.open, *pack));
      CHECK(!PackLocked(run, game, *pack, PackWay::kStory, story) && !Buy(run, *pack));
      // Its place stays empty until the next level.
      RefreshPacks(run, game, PackWay::kShop, random);
      CHECK(SplitList(run.shop).size() == kShopSize - 1);
    }
    CHECK(SplitList(run.bought).size() == 4 && ParseRunState(FormatRunState(run)).bought == run.bought);
  }

  // Dealt in another game, or the way was changed.
  RunState away;
  away.shop = "Pirate Seas;Snap Shot";
  RefreshPacks(away, game, PackWay::kShop, random);
  const std::vector<std::string> stock = SplitList(away.shop);
  CHECK(stock.size() == 2 && !ListHas(away.shop, "Pirate Seas") && std::count_if(stock.begin(), stock.end(), IsPack) == 1);
  RefreshPacks(away, game, PackWay::kLevels, random);
  CHECK(away.shop == "Snap Shot");
  // A pack in the shop doesn't keep a lost Nuzlocke run going.
  RunState lost;
  lost.nuzlocke = true;
  lost.fallen = "Spyro";
  lost.coins = kShopPrice;
  lost.shop = "Pirate Seas";
  CHECK(RunLost(lost));
}

// The stars of a level: each once in a run, all of them one more Skylander or a fallen one back.
void TestStars() {
  const std::string game = "Giants";
  const Random random = Counting();
  RunState s;
  s.done = LevelKey(game, "Level_201");
  const StarRules shards{.shards = true}, more{.more = true};
  StarGain got = TakeStars(s, game, "Level_201", 1, 7, shards, random);
  CHECK(got.fresh == 1 && !got.all && got.coins == 10 && s.coins == 10 && s.stars == "Giants/Level_201:1;Giants/:1");
  got = TakeStars(s, game, "Level_201", 1, 7, shards, random);
  CHECK(got.fresh == 0 && got.coins == 0 && s.coins == 10);
  // The save says fewer than before (another profile's): nothing is lost, nothing comes twice.
  got = TakeStars(s, game, "level_201", 2, 7, shards, random);
  CHECK(got.fresh == 1 && !got.all && s.coins == 20 && SplitList(s.stars).size() == 2);
  got = TakeStars(s, game, "Level_201", 7, 7, shards, random);
  CHECK(got.fresh == 1 && got.all && got.coins == 30 && s.coins == 50);
  got = TakeStars(s, game, "Level_206", 7, 7, more, random);
  CHECK(got.fresh == 3 && got.all && got.coins == 0 && s.picks == 1 && !s.offer.empty());
  got = TakeStars(s, game, "Level_200", 0, 0, {true, true}, random);
  CHECK(got.fresh == 0 && s.picks == 1);
  CHECK(ParseRunState(FormatRunState(s)).stars == s.stars);
  // Without a switch they are counted all the same.
  got = TakeStars(s, game, "Level_200", 3, 7, {}, random);
  CHECK(got.fresh == 2 && s.coins == 50);

  RunState nuz;
  nuz.nuzlocke = true;
  nuz.open = "Spyro;Eruptor;Zook";
  Fall(nuz, "Eruptor", "Level_201", 3);
  Fall(nuz, "Spyro", "Level_201", 4, game);
  CHECK(nuz.open == "Zook" && nuz.away == "Giants/Spyro");
  got = TakeStars(nuz, game, "Level_206", 7, 7, more, random);
  CHECK(got.back == "Spyro" && nuz.away.empty() && ListHas(nuz.open, "Spyro") && nuz.fallen == "Eruptor" && nuz.picks == 0);
  CHECK(GraveOf(nuz, "Spyro").level == 0 && GraveOf(nuz, "Eruptor").level == 3);
  got = TakeStars(nuz, game, "Level_200", 7, 7, more, random);
  CHECK(got.back == "Eruptor" && nuz.fallen.empty() && nuz.graves.empty());
  got = TakeStars(nuz, game, "Level_202", 7, 7, more, random);
  CHECK(got.back.empty() && nuz.picks == 1);  // nobody fell: one more to choose
  CHECK(!ComeBack(nuz, "Spyro"));
  // Versions on their own: the character's come back with it.
  RunState apart;
  apart.nuzlocke = true;
  apart.open = "Spyro";
  for (const std::string_view other : {"Spyro's Adventure", "Giants", "Swap Force", "Trap Team", "SuperChargers", "Imaginators"}) {
    for (const std::string& life : LivesIn(other, "Spyro")) FallVersion(apart, other, "Spyro", life, "", 0, false);
  }
  CHECK(apart.open.empty() && ListHas(apart.fallen, "Spyro") && !apart.versions.empty());
  CHECK(ComeBack(apart, "Spyro") && apart.versions.empty() && apart.away.empty() && apart.open == "Spyro");
}

// The stars out of a slot save (TakeSavedStars).
void TestSavedStars() {
  const std::string game = "Giants";
  const Random random = Counting();
  const StarRules shards{.shards = true}, more{.more = true};
  RunState s;
  s.done = LevelKey(game, "Level_201") + ";" + LevelKey("Swap Force", "ww1");
  // Only what the run has finished; the rest of the save comes once it has.
  const std::vector<LevelStars> save = {{"Level_201", 1, 7}, {"Level_206", 7, 7}};
  SavedStars got = TakeSavedStars(s, game, save, shards, random);
  CHECK(got.fresh == 1 && got.coins == 10 && s.coins == 10 && s.stars == "Giants/Level_201:1;Giants/:1");
  CHECK(TakeSavedStars(s, game, save, shards, random).fresh == 0);
  s.done = ListAdd(s.done, LevelKey(game, "Level_206"));
  got = TakeSavedStars(s, game, save, shards, random);
  CHECK(got.fresh == 3 && got.coins == 50 && s.coins == 60 && !got.more);
  got = TakeSavedStars(s, game, {{"Level_201", 7, 7}, {"Level_206", 7, 7}}, more, random);
  CHECK(got.fresh == 2 && got.coins == 0 && got.more && s.picks == 1);
  // A run from before the stars: noted, nothing for the past, from then on as always.
  RunState old;
  old.done = LevelKey(game, "Level_201") + ";" + LevelKey(game, "Level_206");
  got = TakeSavedStars(old, game, save, {.shards = true, .more = true}, random);
  CHECK(got.fresh == 0 && got.coins == 0 && !got.more && old.coins == 0 && old.picks == 0);
  CHECK(SplitList(old.stars).size() == 3);
  got = TakeSavedStars(old, game, {{"Level_201", 3, 7}}, shards, random);
  CHECK(got.fresh == 1 && old.coins == 10);
  // The same run, but its next level is finished before a save is read: only that one pays.
  RunState next;
  next.done = LevelKey(game, "Level_201") + ";" + LevelKey(game, "Level_206") + ";" + LevelKey(game, "Level_200");
  CHECK(TakeStars(next, game, "Level_200", 1, 7, shards, random).coins == 10);
  got = TakeSavedStars(next, game, {{"Level_201", 7, 7}, {"Level_206", 3, 7}, {"Level_200", 3, 7}}, shards, random);
  CHECK(got.fresh == 1 && got.coins == 10 && next.coins == 20);
  CHECK(TakeSavedStars(next, game, {{"Level_206", 7, 7}}, shards, random).fresh == 1);
  // From the start with stars: a first level without any doesn't make the later ones old.
  RunState bare;
  bare.done = LevelKey(game, "Level_201");
  CHECK(TakeSavedStars(bare, game, {}, shards, random).fresh == 0);
  bare.done = ListAdd(bare.done, LevelKey(game, "Level_206"));
  CHECK(TakeSavedStars(bare, game, {{"Level_201", 1, 7}, {"Level_206", 1, 7}}, shards, random).coins == 20);
  // Two fallen Skylanders, two levels with all stars.
  RunState nuz;
  nuz.nuzlocke = true;
  nuz.open = "Spyro;Eruptor;Zook";
  nuz.done = LevelKey(game, "Level_201") + ";" + LevelKey(game, "Level_206");
  nuz.stars = "Giants/Level_201:1;Giants/:1";
  Fall(nuz, "Eruptor", "Level_201", 3);
  Fall(nuz, "Zook", "Level_201", 3);
  got = TakeSavedStars(nuz, game, {{"Level_201", 7, 7}, {"Level_206", 7, 7}}, more, random);
  CHECK((got.back == std::vector<std::string>{"Zook", "Eruptor"}) && nuz.fallen.empty() && !got.more);
}

// When a run goes: with its first progress, not with a look at its packs or gems.
void TestRunGoes() {
  for (const bool nuzlocke : {false, true}) {
    RunState s;
    s.nuzlocke = nuzlocke;
    CHECK(!RunGoes(s));
    s.luck = 7;
    SeedGems(s, "Giants", Counting());  // the menu looked who is in which gem
    s.extras = "Fire Creation Crystal";  // the first crystal stood on the portal
    CHECK(!RunGoes(s));
    FinishLevel(s, "Giants", "Level_201", {}, {}, Counting());
    CHECK(RunGoes(s) && RunGoes(ParseRunState(FormatRunState(s))));
  }
  // A Soul Gem, also one with nobody in it.
  RunState gem;
  CHECK(FindGem(gem, "Giants", "Hot Dog") && RunGoes(gem));
  RunState empty;
  empty.gems_opened = "Giants/Hot Dog";
  CHECK(RunGoes(empty));
  // A Nuzlocke run: every player's pack is no progress, a gem after it is, and so is a fall, in one game too, or a chance used.
  RunState s;
  s.nuzlocke = true;
  for (uint32_t player = 0; player < 4; ++player) {
    CHECK(DealPacks(s, "Giants", player, Counting()) && !RunGoes(s));
    CHECK(!OpenPack(s, player, 0).empty() && !RunGoes(s));
  }
  const std::string first = SplitList(s.open).front();
  RunState chance = s, here = s, version = s, found = s;
  CHECK(TakeSecondChance(chance, first) && RunGoes(chance));
  CHECK(Fall(here, first, {}, 0, "Giants") && RunGoes(here));
  const RunState file = WholeOf(here, "Giants");
  CHECK(RunGoes(file) && RunGoes(ViewOf(file, "Giants")) && RunGoes(ViewOf(file, "Swap Force")));
  version.versions = "Giants/Legendary Spyro";
  CHECK(RunGoes(version));
  found.gems = true;
  for (const std::string& name : GemSkylanders("Giants")) {
    if (FindGem(found, "Giants", name)) break;
  }
  CHECK(RunGoes(found));
}

// Every setting of the page as a new profile has it, for a mode.
ModeValues AllSettings(bool soul_gems, bool nuzlocke) {
  ModeValues values;
  for (const std::string_view name : kModeSettings) {
    const bool on = (name == "run_soul_gems" && soul_gems) || (name == "run_nuzlocke" && nuzlocke) || name == "run_level_random" ||
                    name == "run_shop_missed" || name == "run_star_shards";
    values.emplace_back(name, name == "run_team_size" || name == "run_packs"     ? "0"
                              : name == "run_shop_every" || name == "run_redraw" ? "1"
                              : on                                               ? "true"
                                                                                 : "false");
  }
  return values;
}

std::string ValueIn(const ModeValues& values, std::string_view name) {
  for (const auto& [key, value] : values) {
    if (key == name) return value;
  }
  return {};
}

// A run that goes keeps the rules it began with, in its file.
void TestKeepRules() {
  const auto set = [](ModeValues& values, std::string_view name, std::string_view value) {
    for (auto& [key, now] : values) {
      if (key == name) now = value;
    }
  };
  ModeValues values = AllSettings(true, false);
  set(values, "run_shop", "true");
  set(values, "run_team_size", "3");
  RunState s;
  CHECK(!KeepRules(s, values) && s.rules.empty() && WithRules(values, s) == values);  // not yet
  s.done = "Giants/Level_201";
  s.rules = "run_shop=false";
  CHECK(!RunGoes(RunState{}) && ValueIn(WithRules(values, s), "run_shop") == "false");
  s.rules.clear();
  CHECK(KeepRules(s, values) && !KeepRules(s, values));
  // Changed since, by whatever: back as they were. The mode is no rule, nor is the seller.
  ModeValues other = AllSettings(true, false);
  set(other, "run_level_pick", "true");
  set(other, "run_seller", "true");
  CHECK(!KeepRules(s, other));
  const ModeValues back = WithRules(other, s);
  CHECK(ValueIn(back, "run_shop") == "true" && ValueIn(back, "run_team_size") == "3" && ValueIn(back, "run_level_pick") == "false");
  CHECK(ValueIn(back, "run_seller") == "true" && ModeOf(back) == Mode::kSoulGems);
  CHECK(!Has(s.rules, "run_soul_gems") && !Has(s.rules, "run_seller") && !Has(s.rules, "run_fall_here"));  // that is Nuzlocke's own
  // In the file, whole, and read back.
  const std::string text = FormatRunState(s);
  CHECK(IsWholeRunText(text) && Has(text, "\nrules=run_") && ParseRunState(text).rules == s.rules);
  // A version from before: it doesn't know the line, reads the rest as ever and leaves it out; then the rules are noted again.
  const std::string old = "open=\ndone=Giants/Level_201\n";
  CHECK(text.starts_with(old));
  RunState from_before = ParseRunState(old);
  CHECK(RunGoes(from_before) && WithRules(other, from_before) == other);  // the rules it has are the ones the settings say
  CHECK(FormatRunState(from_before) == old);
  CHECK(KeepRules(from_before, other) && ValueIn(WithRules(values, from_before), "run_level_pick") == "true");
  // A setting of a later version: noted when it comes, and one this version doesn't know stays in the file.
  RunState later = s;
  later.rules = "run_shop=true;run_new_thing=4";
  CHECK(KeepRules(later, other) && later.rules.starts_with("run_shop=true;run_new_thing=4;run_"));
  CHECK(ValueIn(WithRules(other, later), "run_shop") == "true" && ValueIn(WithRules(other, later), "run_new_thing").empty());

  // A Nuzlocke run goes by the way it began with, whatever its setting was turned to for the next one until 2026-12-27.
  RunState nuz;
  nuz.nuzlocke = nuz.gems = true;
  nuz.starters = 1;
  nuz.open = "Bash";
  nuz.done = "Giants/Level_201";
  const ModeValues by_levels = AllSettings(false, true);
  CHECK(ValueIn(WithRules(by_levels, nuz), "run_nuzlocke_gems") == "true");
  CHECK(KeepRules(nuz, by_levels) && Has(nuz.rules, "run_nuzlocke_gems=true") && !Has(nuz.rules, "run_gem_random"));
  for (const std::string_view name : kModeSettings) {
    const bool mode = name == "run_soul_gems" || name == "run_nuzlocke" || name == "run_seller";
    CHECK((IsRunRule(name, false) || IsRunRule(name, true)) != mode);
  }
  CHECK(!IsRunRule("", true) && !IsRunRule("run_new_thing", false));
}

// The first progress fixes the rules that were chosen last (review 2026-12-27).
void TestFirstProgress() {
  ModeValues by_gems = AllSettings(false, true);
  for (auto& [name, value] : by_gems) {
    if (name == "run_nuzlocke_gems") value = "true";
  }
  // The first Skylander came while the run went by levels, then the page was turned to Soul Gems, then he falls.
  RunState taken;
  taken.nuzlocke = true;
  taken.starters = 1;
  taken.open = "Bash";
  for (const bool saved : {false, true}) {
    RunState now = taken;
    CHECK(saved ? TakeSecondChance(now, "Bash") : Fall(now, "Bash"));
    CHECK(KeepRulesFrom(now, taken, by_gems) && now.gems && Has(now.rules, "run_nuzlocke_gems=true"));
    // From here on it stays, whatever the setting says.
    RunState later = now;
    later.done = "Giants/Level_201";
    CHECK(!KeepRulesFrom(later, now, AllSettings(false, true)) && later.gems);
  }
  // No progress yet: nothing is fixed. One that went before there were rules in the file keeps its way.
  RunState still = taken;
  CHECK(!KeepRulesFrom(still, taken, by_gems) && !still.gems && still.rules.empty());
  RunState old = taken;
  old.done = "Giants/Level_201";
  const RunState was = old;
  CHECK(KeepRulesFrom(old, was, by_gems) && !old.gems && Has(old.rules, "run_nuzlocke_gems=false"));

  // Another game started this run anew with a limit: that counts here before the first progress.
  const ModeValues mine = AllSettings(true, false);
  const std::string file = "run_soul_gems=true\nrun_nuzlocke=false\nrun_team_size=2\n";
  CHECK(RulesCountNow(RunState{}, mine, file));
  CHECK(!RulesCountNow(RunState{}, mine, "") && !RulesCountNow(RunState{}, mine, "challenge_told=true\n"));
  CHECK(!RulesCountNow(RunState{}, mine, "run_soul_gems=false\nrun_team_size=2\n"));  // another mode: when the menu opens
  CHECK(!RulesCountNow(RunState{}, mine, "run_soul_gems=true\nrun_nuzlocke=true\n"));
  RunState goes;
  goes.done = "Giants/Level_201";
  CHECK(!RulesCountNow(goes, mine, file));
}

// The page while a run goes, for Normal and back, and for a new run.
void TestFixedPage() {
  using enum Mode;
  ModeValues opened = AllSettings(true, false);
  for (auto& [name, value] : opened) {
    if (name == "run_shop" || name == "run_no_healing") value = "true";
    if (name == "run_team_size") value = "3";
  }
  RunState gems;
  {
    ModePage page(opened, gems, {});  // no progress yet: everything can be changed
    page.Switch("run_shop");
    CHECK(!page.fixed() && !page.On("run_shop"));
  }
  gems.done = "Giants/Level_201";
  CHECK(KeepRules(gems, opened));
  ModePage page(opened, gems, {});
  CHECK(page.fixed() && page.Changes().empty());
  page.Switch("run_shop");
  page.StepTeamSize();
  page.StepShopEvery();
  page.StepPacks();
  page.SwitchNoHealing();
  CHECK(page.Changes().empty());
  page.Switch("run_seller");  // no rule
  CHECK(page.Changes() == ModeValues({{"run_seller", "true"}}));
  page.Switch("run_seller");

  // Another mode is always possible. The other run doesn't go: its rules are free. Once round changes nothing.
  page.StepMode(true);
  CHECK(page.mode() == kNuzlocke && !page.fixed());
  page.Switch("run_second_chance");
  CHECK(page.On("run_second_chance"));
  page.StepMode(true);
  CHECK(page.mode() == kNormal && !page.fixed() && page.Number("run_team_size") == 0);
  // Normal is stored, and later the run's mode again: its limit and "No healing" are back, and nobody is healed by that.
  const ModeValues normal = page.values();
  ModePage again(normal, gems, {});
  again.StepMode(true);
  CHECK(again.mode() == kChallenge && !again.fixed());
  again.StepMode(true);
  CHECK(again.mode() == kSoulGems && again.fixed() && again.values() == opened);
  CHECK(again.Number("run_team_size") == 3 && again.TurnsOn("run_no_healing"));
  again.StepMode(false);
  CHECK(again.values() == normal && again.Changes().empty());
  // Opened with settings somebody changed meanwhile: the run's rules are what the page says and stores.
  ModeValues changed = opened;
  for (auto& [name, value] : changed) {
    if (name == "run_shop") value = "false";
  }
  CHECK(ModePage(changed, gems, {}).Changes() == ModeValues({{"run_shop", "true"}}));

  // A new run: its rules start as they are, can be changed, and count with Start only.
  ModePage fresh(opened, gems, {});
  fresh.Setup();
  CHECK(fresh.setup() && !fresh.fixed() && fresh.values() == opened);
  fresh.Switch("run_shop");
  fresh.StepTeamSize();
  CHECK(!fresh.On("run_shop") && fresh.Number("run_team_size") == 4);
  fresh.CancelSetup();
  CHECK(!fresh.setup() && fresh.fixed() && fresh.values() == opened && fresh.Changes().empty());
  fresh.Setup();
  fresh.Switch("run_shop");
  fresh.Start();
  CHECK(fresh.started() && !fresh.setup() && !fresh.fixed() && fresh.Changes() == ModeValues({{"run_shop", "false"}}));
  // A code fills them in, of the other run too, also twice; leaving goes back to the page before.
  ModePage code(opened, gems, {});
  code.Setup({{"run_soul_gems", "false"}, {"run_nuzlocke", "true"}, {"run_shop", "false"}});
  code.Setup({{"run_team_size", "5"}});
  CHECK(code.setup() && code.mode() == kNuzlocke && code.Number("run_team_size") == 5);
  code.CancelSetup();
  CHECK(code.values() == opened);
  // One for a Challenge: the run waits.
  code.Take(AllSettings(false, false));
  code.Take({{"run_team_size", "2"}});
  CHECK(code.mode() == kChallenge && !code.fixed() && code.Number("run_team_size") == 2);
  code.Start();  // nothing was prepared
  CHECK(!code.started());

  CHECK(TeamFullText(3, false, true) == "At most 3 different Skylanders per level.");
}

int main() {
  TestRunGoes();
  TestKeepRules();
  TestFirstProgress();
  TestFixedPage();
  TestVersionsToList();
  TestSavedStars();
  TestStars();
  TestShopEvery();
  TestPacks();
  TestMissedGems();
  TestItemsLocked();
  TestChoices();
  TestNuzlocke();
  TestNuzlockeByLevels();
  TestNuzlockeByGems();
  TestWaySetting();
  TestRandomGems();
  TestFallHere();
  TestVersionsApart();
  TestModeFile();
  TestChangeMode();
  TestChallengeRules();
  TestLimitTexts();
  TestModePage();
  // Names compare by their letters and digits only.
  CHECK(NameKey("Jet-Vac") == "jetvac");
  CHECK(NameKey("Ka-Boom") == "kaboom");
  CHECK(NameKey("Dr. Krankcase") == "drkrankcase");
  CHECK(NameKey("") == "");

  // The hubs, as dev/where.h names them in the six games, and an unknown level (empty) count as hubs.
  CHECK(IsHubLevel("Level_Hub"));
  CHECK(IsHubLevel("Level_Hub_2_Stage_4"));
  CHECK(IsHubLevel("Level_Hub_2014_01"));
  CHECK(IsHubLevel("town_state5"));
  CHECK(IsHubLevel("Academy"));
  CHECK(IsHubLevel("Hub_2016"));
  CHECK(IsHubLevel("Overland_Map"));
  CHECK(IsHubLevel(""));
  CHECK(!IsHubLevel("Level_027"));
  CHECK(IsVersusLevel("PvP_Level_001"));
  CHECK(IsVersusLevel("PvP_Level_200_Two_Towers"));
  CHECK(!IsVersusLevel("Level_027"));
  CHECK(!IsVersusLevel(""));
  CHECK(!IsHubLevel("Level_210_TheVillage"));
  CHECK(!IsHubLevel("ww1"));
  CHECK(!IsHubLevel("Nat1"));
  CHECK(!IsHubLevel("Level_500"));

  // Each game's starter pack, by name in any spelling.
  CHECK(IsStarter("Spyro's Adventure", "Spyro"));
  CHECK(IsStarter("Spyro's Adventure", "Gill Grunt"));
  CHECK(!IsStarter("Spyro's Adventure", "Bash"));
  CHECK(IsStarter("Giants", "jetvac"));
  CHECK(IsStarter("Swap Force", "Stealth Elf"));
  CHECK(IsStarter("Imaginators", "King Pen"));
  CHECK(!IsStarter("Imaginators", "Spyro"));
  CHECK(!IsStarter("Unknown game", "Spyro"));
  CHECK(!IsStarter("Trap Team", ""));
  CHECK(StartersOf("Spyro's Adventure").size() == 3);
  CHECK(StartersOf("Trap Team").size() == 2);
  CHECK(StartersOf("").size() == 15);
  CHECK(StartersOf("Unknown game").empty());
  // No game known: every game's starters (a run never starts with none).
  CHECK(IsStarter("", "Spyro"));
  CHECK(IsStarter("", "King Pen"));
  CHECK(!IsStarter("", "Bash"));

  // A ';' list of names: empty parts dropped, lookups by name in any spelling.
  CHECK(SplitList("Chop Chop;;Bash;").size() == 2);
  CHECK(ListHas("Chop Chop;Bash", "chopchop"));
  CHECK(!ListHas("Chop Chop;Bash", "Spyro"));
  CHECK(!ListHas("", "Spyro"));
  CHECK(ListAdd("", "Chop Chop") == "Chop Chop");
  CHECK(ListAdd("Chop Chop", "Bash") == "Chop Chop;Bash");

  // A level's first finish brings a Skylander, a hub or a level finished before doesn't.
  CHECK(FirstFinish("Spyro's Adventure", "Level_027", ""));
  CHECK(FirstFinish("Spyro's Adventure", "Level_028", "Spyro's Adventure/Level_027"));
  CHECK(!FirstFinish("Spyro's Adventure", "Level_027", "Spyro's Adventure/Level_026;Spyro's Adventure/Level_027"));
  CHECK(FirstFinish("Giants", "Level_027", "Spyro's Adventure/Level_027"));  // another game's level
  CHECK(!FirstFinish("Spyro's Adventure", "Level_Hub", ""));
  CHECK(!FirstFinish("Swap Force", "town_state5", ""));
  CHECK(!FirstFinish("Spyro's Adventure", "", ""));

  // Spread over the story: the ones left over the levels left, rounded up; no level left: all.
  CHECK(RewardCount(31, 16) == 2);
  CHECK(RewardCount(5, 25) == 1);
  CHECK(RewardCount(0, 10) == 0);
  CHECK(RewardCount(3, 0) == 3);
  CHECK(RewardCount(80, 20) == 4);
  CHECK(RewardCount(81, 20) == 5);

  // The run's state as text, one for all six games.
  {
    const RunState s = ParseRunState("open=Chop Chop;Bash\r\ndone=Spyro's Adventure/Level_027\nother=1\n");
    CHECK(s.open == "Chop Chop;Bash");
    CHECK(s.done == "Spyro's Adventure/Level_027");
    CHECK(FormatRunState(s) == "open=Chop Chop;Bash\ndone=Spyro's Adventure/Level_027\n");
    CHECK(ParseRunState("").open.empty() && ParseRunState("").done.empty());
    CHECK(ParseRunState("open=Bash").open == "Bash");  // no line end at the end
    CHECK(LevelKey("Giants", "Level_200") == "Giants/Level_200");
  }

  // Soul Gems by game, as on the discs, and what a first finish can bring.
  CHECK(HasSoulGem("Spyro's Adventure", "Chop Chop"));
  CHECK(!HasSoulGem("Spyro's Adventure", "Bash"));
  for (const char* both : {"Bash", "Zap", "Drobot", "Boomer"}) CHECK(GemOrLevels("Spyro's Adventure", both));
  CHECK(!GemOrLevels("Spyro's Adventure", "Chop Chop"));
  CHECK(!GemOrLevels("Giants", "Bash"));  // no gem of his there, only levels
  CHECK(HasSoulGem("Giants", "Jet-Vac"));
  CHECK(!HasSoulGem("Giants", "Chop Chop"));  // Spyro's Adventure's, no gem in Giants
  CHECK(HasSoulGem("Trap Team", "Snap Shot"));
  CHECK(!HasSoulGem("Trap Team", "Barkley"));  // a Mini: no game has a gem for them
  CHECK(!HasSoulGem("Trap Team", "Weeruptor"));
  CHECK(HasSoulGem("Imaginators", "Kaos"));    // his gem is in the Lair of Kaos (#71)
  CHECK(!HasSoulGem("Unknown game", "Bash"));
  {
    auto list = [](const std::vector<std::string>& v) {
      std::string out;
      for (const std::string& n : v) out = ListAdd(out, n);
      return out;
    };
    const std::vector<std::string> ssa = RewardCandidates("Spyro's Adventure");
    CHECK(ListHas(list(ssa), "Bash") && ListHas(list(ssa), "Zap") && ListHas(list(ssa), "Drobot") &&
          ListHas(list(ssa), "Boomer"));
    CHECK(!ListHas(list(ssa), "Chop Chop"));  // has a gem
    CHECK(!ListHas(list(ssa), "Spyro"));      // a starter
    CHECK(!ListHas(list(ssa), "Jet-Vac"));    // a later game's
    const std::vector<std::string> giants = RewardCandidates("Giants");
    CHECK(ListHas(list(giants), "Chop Chop") && ListHas(list(giants), "Bash") && ListHas(list(giants), "Spyro"));
    CHECK(!ListHas(list(giants), "Cynder"));   // Giants' starter
    CHECK(!ListHas(list(giants), "Jet-Vac"));  // its gem is in Giants
    CHECK(!ListHas(list(giants), "Wash Buckler"));
    const std::vector<std::string> tt = RewardCandidates("Trap Team");
    CHECK(ListHas(list(tt), "Jet-Vac") && ListHas(list(tt), "Wash Buckler") && !ListHas(list(tt), "Food Fight"));
    // The counts (2026-11-13, checked name by name): Spyro's Adventure's four without a gem; Giants
    // the 32 of Spyro's Adventure less Cynder (a starter); Swap Force those 48 less Stealth Elf; Trap
    // Team 80 and its 16 Minis (Core of Light #71, 2026-12-02: they started unlocked); SuperChargers
    // with Trap Team's 36; Imaginators with SuperChargers' 10. No sidekick figures (companions before
    // Trap Team), vehicles or the Nintendo-only Bowser and Donkey Kong; Weeruptor is no Eruptor.
    CHECK(ssa.size() == 4);
    CHECK(giants.size() == 31);
    CHECK(RewardCandidates("Swap Force").size() == 47);
    CHECK(tt.size() == 96);
    CHECK(RewardCandidates("SuperChargers").size() == 132);
    CHECK(RewardCandidates("Imaginators").size() == 142);
    CHECK(!ListHas(list(RewardCandidates("Imaginators")), "Tomb Buggy"));
    CHECK(!ListHas(list(RewardCandidates("Imaginators")), "Kaos"));  // has his gem
    CHECK(ListHas(list(RewardCandidates("SuperChargers")), "Barkley"));
    CHECK(ListHas(list(tt), "Eruptor") && ListHas(list(tt), "Weeruptor") && ListHas(list(tt), "Gill Runt"));
    CHECK(!ListHas(list(giants), "Barkley") && !ListHas(list(ssa), "Gill Runt"));  // sidekicks there
  }

  // The figures the run locks: Minis and Kaos have a character now; a sidekick figure is a Mini's toy,
  // locked with it only from Trap Team on.
  {
    auto find = [](std::string_view name) -> const SkylanderInfo* {
      for (const SkylanderInfo& s : AllSkylanders()) {
        if (s.name == name) return &s;
      }
      return nullptr;
    };
    const SkylanderInfo* kaos = find("Kaos");
    const SkylanderInfo* mini = find("Barkley Mini");
    const SkylanderInfo* sidekick = find("Barkley");
    const SkylanderInfo* trap = find("Kaos Trap");
    CHECK(kaos && IsRunCharacter(*kaos) && CharacterName(*kaos) == "Kaos");
    CHECK(mini && IsRunCharacter(*mini) && CharacterName(*mini) == "Barkley");
    CHECK(sidekick && !IsRunCharacter(*sidekick) && IsMiniSidekick(*sidekick));
    CHECK(trap && !IsRunCharacter(*trap) && !IsMiniSidekick(*trap));
    CHECK(!SidekicksAreMinis("Spyro's Adventure") && !SidekicksAreMinis("Spyro's Adventure;Giants") &&
          !SidekicksAreMinis("Spyro's Adventure;Giants;Swap Force") && !SidekicksAreMinis(""));
    CHECK(SidekicksAreMinis("Spyro's Adventure;Giants;Swap Force;Trap Team") && SidekicksAreMinis("Imaginators"));
    CHECK(SidekicksAreMinis("Trap Team;Giants"));  // any of them, as the menu's companion kind
    CHECK(IsMiniToy(*mini) && IsMiniToy(*sidekick) && !IsMiniToy(*kaos) && !IsMiniToy(*trap));
    const auto* gnarly = find("Gnarly Barkley Mini");
    CHECK(!gnarly || IsMiniToy(*gnarly));

    // Imaginators' gem code names, also as old run files kept them.
    CHECK(SenseiOfGemCode("WeedWhacker") == "Ambush");
    CHECK(SenseiOfGemCode("weedwhacker") == "Ambush");
    CHECK(SenseiOfGemCode("KaosSensei") == "Kaos");
    CHECK(SenseiOfGemCode("Barrage") == "Flarewolf");
    CHECK(SenseiOfGemCode("KingPen").empty());  // its own name
    CHECK(SenseiOfGemCode("Ambush").empty());
  }

  // The reward: one of the candidates the run doesn't have yet, by the number drawn; none left: "".
  {
    const std::vector<std::string> gemless = {"Bash", "Chop Chop", "Eruptor"};
    // Fair: over many numbers each about as often. Steady: the same number brings the same one with somebody more or less in the
    // list (a figure only one of two players has), and in any order of the list.
    size_t bash = 0, chop = 0, eruptor = 0;
    for (uint32_t r = 0; r < 3000; ++r) {
      const std::string all = PickReward(gemless, "", r);
      bash += all == "Bash", chop += all == "Chop Chop", eruptor += all == "Eruptor";
      const std::string without = PickReward(gemless, "chopchop", r);  // Chop Chop is open already
      CHECK(without != "Chop Chop" && (all == "Chop Chop" || without == all));
      CHECK(PickReward({"Eruptor", "Bash", "Chop Chop"}, "", r) == all);
    }
    CHECK(bash + chop + eruptor == 3000 && bash > 900 && chop > 900 && eruptor > 900);
    CHECK(PickReward(gemless, "Bash;Chop Chop;Eruptor", 7).empty());
    CHECK(PickReward({}, "", 3).empty());
    // One name in two spellings has one chance, not two.
    size_t fizz = 0;
    for (uint32_t r = 0; r < 3000; ++r) fizz += PickReward({"Jet-Vac", "jetvac", "Pop Fizz"}, "", r) == "Pop Fizz";
    CHECK(fizz > 1350 && fizz < 1650);
    // Every candidate comes once, whatever is drawn: three finishes open all three.
    std::string open;
    for (const uint32_t r : {2u, 2u, 2u}) open = ListAdd(open, PickReward(gemless, open, r));
    CHECK(ListHas(open, "Bash") && ListHas(open, "Chop Chop") && ListHas(open, "Eruptor"));
    CHECK(SplitList(open).size() == 3);
  }

  // Teams per level and player.
  Teams teams;
  teams.Follow("Level_027");
  CHECK(!teams.Refuses(0, "bash", 1));  // an empty team takes anyone
  CHECK(teams.Add(0, "bash"));
  CHECK(!teams.Add(0, "bash"));         // once only
  CHECK(teams.Count(0) == 1);
  CHECK(teams.Refuses(0, "spyro", 1));  // full at 1
  CHECK(!teams.Refuses(0, "bash", 1));  // its own member again is fine
  CHECK(!teams.Refuses(0, "spyro", 2)); // room at 2
  CHECK(!teams.Refuses(1, "spyro", 1)); // another player's team is apart
  CHECK(!teams.Refuses(0, "spyro", 0)); // 0: no limit
  CHECK(!teams.Refuses(7, "spyro", 1)); // a player number out of range never refuses
  teams.Follow("Level_027");            // the same level: the team stays
  CHECK(teams.Count(0) == 1);
  // A limit set in the middle of a level: whoever was played there counts already and is never refused, a new one is.
  Teams late;
  late.Follow("Level_027");
  for (const char* key : {"bash", "spyro"}) CHECK(!late.Refuses(0, key, 0) && late.Add(0, key));
  for (const size_t limit : {1, 2}) {
    CHECK(!late.Refuses(0, "bash", limit) && !late.Refuses(0, "spyro", limit) && late.Refuses(0, "zap", limit));
  }
  CHECK(!late.Refuses(0, "zap", 3));
  teams.Follow("Level_028");            // a new level: every team starts empty
  CHECK(teams.Count(0) == 0);
  CHECK(!teams.Refuses(0, "spyro", 1));
  CHECK(teams.Add(0, "spyro"));
  teams.Follow("Level_028", 1);         // the same level entered again: empty too
  CHECK(teams.Count(0) == 0);
  teams.Follow("Level_Hub");            // the hub: nothing is refused or counted
  CHECK(!teams.Add(0, "bash"));
  CHECK(!teams.Refuses(0, "spyro", 1));

  // Format then parse keeps the open and done lists.
  {
    const RunState before = {"Chop Chop;Bash", "Spyro's Adventure/Level_027;Giants/Level_200"};
    const RunState after = ParseRunState(FormatRunState(before));
    CHECK(after.open == before.open);
    CHECK(after.done == before.done);
  }

  // Windows line ends are read like Unix ones.
  {
    const RunState s = ParseRunState("open=Bash\r\ndone=Giants/Level_200\r\n");
    CHECK(s.open == "Bash");
    CHECK(s.done == "Giants/Level_200");
  }

  // A done line before an open line is read fine.
  {
    const RunState s = ParseRunState("done=Giants/Level_200\nopen=Bash\n");
    CHECK(s.open == "Bash");
    CHECK(s.done == "Giants/Level_200");
  }

  // Unknown lines are ignored.
  {
    const RunState s = ParseRunState("version=2\nopen=Bash\nnoise\n");
    CHECK(s.open == "Bash");
    CHECK(s.done.empty());
  }

  // An empty open= line gives an empty list.
  {
    const RunState s = ParseRunState("open=\ndone=\n");
    CHECK(s.open.empty());
    CHECK(s.done.empty());
  }

  // Nobody left stays none, whatever the levels left.
  {
    CHECK(RewardCount(0, 0) == 0);
    CHECK(RewardCount(0, 7) == 0);
  }

  // Fewer left than levels left still frees one (rounded up).
  {
    CHECK(RewardCount(2, 5) == 1);
    CHECK(RewardCount(1, 100) == 1);
  }

  // Left equal to the levels left frees one per level.
  {
    CHECK(RewardCount(5, 5) == 1);
    CHECK(RewardCount(16, 16) == 1);
  }

  // A large left over few levels rounds up.
  {
    CHECK(RewardCount(1000, 3) == 334);
  }

  // A game name with an apostrophe keys its levels as expected.
  {
    const std::string key = LevelKey("Spyro's Adventure", "Level_027");
    CHECK(key == "Spyro's Adventure/Level_027");
    CHECK(!FirstFinish("Spyro's Adventure", "Level_027", key));
    CHECK(FirstFinish("Spyro's Adventure", "Level_028", key));
  }

  // The same level name in two games counts separately.
  {
    const std::string done = LevelKey("Spyro's Adventure", "Level_027");
    CHECK(FirstFinish("Giants", "Level_027", done));
    CHECK(LevelKey("Giants", "Level_027") != done);
  }

  // The same number skips the names already open.
  {
    const std::vector<std::string> names = {"Bash", "Chop Chop", "Eruptor"};
    CHECK(PickReward(names, "Bash", 1) != "Bash" && !PickReward(names, "Bash", 1).empty());
    CHECK(PickReward(names, "Bash;Chop Chop", 1) == "Eruptor");
  }

  // Who would join from each gem (GemJoiners) is who OpenGem then brings, for every gem opened next.
  for (const std::string_view game : {"Spyro's Adventure", "Giants", "Swap Force"}) {
    const Random one = [] { return 77u; };
    RunState state;
    const std::vector<std::string> gems = GemSkylanders(game);
    CHECK(GemJoiners(state, game)[1].empty());  // no seed yet
    SeedGems(state, game, one);
    CHECK(state.seed == 77);
    for (size_t i = 0; i < gems.size(); ++i) {
      const std::vector<std::string> told = GemJoiners(state, game);
      for (const size_t other : {i, gems.size() - 1}) {
        RunState copy = state;
        CHECK(told[other] == OpenGem(copy, game, gems[other], true, one));
      }
      OpenGem(state, game, gems[i], true, one);
      CHECK(GemJoiners(state, game)[i].empty());
    }
  }

  // Random gems switched on in the middle of a run: Prism Break came in Giants, whose levels bring them. Their gem in Spyro's Adventure
  // was opened only if the run was there.
  {
    const Random one = [] { return 77u; };
    const std::string own = LevelKey("Spyro's Adventure", "Prism Break");
    RunState state;
    state.open = "Prism Break";
    state.done = LevelKey("Giants", "Level_201");
    RunState giants = state;
    SeedGems(giants, "Giants", one);
    CHECK(!ListHas(giants.gems_opened, own));
    CHECK(!OpenGem(giants, "Spyro's Adventure", "Prism Break", true, one).empty());
    RunState spyro = state;
    SeedGems(spyro, "Spyro's Adventure", one);
    CHECK(ListHas(spyro.gems_opened, own));
    state.done = ListAdd(state.done, LevelKey("Spyro's Adventure", "Level_001"));
    SeedGems(state, "Giants", one);
    CHECK(ListHas(state.gems_opened, own));
  }

  // A run's luck: the same number gives the same draws for the same thing, others for another one, and it is what the gems go by.
  {
    const Random a = LuckOf(5, "level/Giants/Level_201"), b = LuckOf(5, "level/Giants/Level_201");
    const Random c = LuckOf(5, "level/Giants/Level_202"), d = LuckOf(6, "level/Giants/Level_201");
    const uint32_t first = a(), second = a();
    CHECK(first == b() && second == b() && first != second);
    CHECK(first != c() && first != d());
    CHECK(first == 634990269u);  // the same with every compiler and in every version: old codes keep their luck
    RunState state;
    state.luck = 1234;
    CHECK(ParseRunState(FormatRunState(state)).luck == 1234);
    CHECK(!RunBegun(state));
    SeedGems(state, "Giants", [] { return 77u; });
    CHECK(state.seed == 1234);
    // Two friends finish the same level: the same Skylanders, whatever coins each has.
    RunState one, two;
    one.coins = 40;
    const std::string what = "level/" + LevelKey("Giants", "Level_203_The_Machine");
    CHECK(FinishLevel(one, "Giants", "Level_203_The_Machine", {}, RunRules{}, LuckOf(9, what)) ==
          FinishLevel(two, "Giants", "Level_203_The_Machine", {}, RunRules{}, LuckOf(9, what)));
  }

  // An empty candidate list gives an empty name.
  {
    CHECK(PickReward({}, "", 0).empty());
  }

  // A game's starters join the run's list once the run was played there, without doubles, and stay free later.
  {
    const std::string after_ssa = WithStarters("Bash", "Spyro's Adventure");
    CHECK(ListHas(after_ssa, "Bash"));
    CHECK(ListHas(after_ssa, "Spyro"));
    CHECK(ListHas(after_ssa, "Gill Grunt"));
    CHECK(ListHas(after_ssa, "Trigger Happy"));
    CHECK(SplitList(after_ssa).size() == 4);
    CHECK(WithStarters(after_ssa, "Spyro's Adventure") == after_ssa);  // nothing twice
    CHECK(ListHas(after_ssa, "Spyro") && !IsStarter("Giants", "Spyro"));  // free in Giants through the list
    CHECK(WithStarters("Bash", "") == "Bash");  // no game known: as it is
  }

  // Imaginators' creation crystals (Core of Light #71): free once a Sensei of their class is; empty crystals and
  // classes without known Senseis always.
  {
    const std::unordered_set<std::string> open = {NameKey("King Pen"), NameKey("Golden Queen")};
    const std::vector<std::string> with_starter = {"Ambush", "King Pen", "Chopscotch"};
    const std::vector<std::string> without = {"Ambush", "Chopscotch"};
    CHECK(!CrystalLocked(true, with_starter, open));  // a starter teaches the class
    CHECK(CrystalLocked(true, without, open));        // nobody of the class free yet
    CHECK(!CrystalLocked(false, without, open));      // an empty crystal
    CHECK(!CrystalLocked(true, {}, open));            // the class's Senseis not known (game files not read)
    std::unordered_set<std::string> later = open;
    later.insert(NameKey("Ambush"));  // Ambush's Soul Gem found
    CHECK(!CrystalLocked(true, without, later));
  }

  // An unreleased figure is judged by its released twin in a run (run_rules RunFigure, Core of Light
  // #71, 2026-12-06: VVind-Up gave Wind-Up before his Soul Gem). The data that rests on: the twin is
  // a run character with the name the figure plays as; one without a twin stays free.
  {
    auto find = [](std::string_view name) -> const SkylanderInfo* {
      for (const SkylanderInfo& s : AllSkylanders()) {
        if (s.name == name) return &s;
      }
      return nullptr;
    };
    const SkylanderInfo* vvind = find("VVind-Up");
    CHECK(vvind && IsPlayableUnreleased(*vvind) && !IsRunCharacter(*vvind));
    const SkylanderInfo* twin = vvind ? ReleasedTwin(*vvind) : nullptr;
    CHECK(twin && twin->id == vvind->id && IsRunCharacter(*twin) && CharacterName(*twin) == "Wind-Up");
    const SkylanderInfo* minion = find("Debug Minion");
    CHECK(minion && IsPlayableUnreleased(*minion) && ReleasedTwin(*minion) == nullptr);
    const SkylanderInfo* food = find("Instant Food Fight");
    const SkylanderInfo* food_twin = food ? ReleasedTwin(*food) : nullptr;
    CHECK(food_twin && IsRunCharacter(*food_twin) && CharacterName(*food_twin) == "Food Fight");
  }

  return Finish("run_logic");
}
