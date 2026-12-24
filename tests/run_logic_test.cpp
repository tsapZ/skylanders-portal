// run_logic: the plain rules of a run (Core of Light #71 / #52) without the menu or ReXGlue.

#include <memory>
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

// The owner, 2026-12-24: a Soul Gem brings a random Skylander instead of its own (run_gem_random).
void TestRandomGems() {
  const std::string_view kGames[] = {"Spyro's Adventure", "Giants", "Swap Force", "Trap Team", "SuperChargers", "Imaginators"};
  const auto fixed = [](uint32_t seed) { return Random([seed] { return seed; }); };
  CHECK(GemSkylanders("Spyro's Adventure").size() == 32);  // all but Dark Spyro
  CHECK(GemSkylanders("Giants").size() == 16);
  CHECK(GemSkylanders("Trap Team").size() == 36);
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
    CHECK(s.seed == 0 && s.gems.empty());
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
    // Everyone free: nothing is left to choose.
    for (const std::string& name : RewardCandidates("Spyro's Adventure")) s.open = ListAdd(s.open, name);
    RefreshOffer(s, "Spyro's Adventure", Counting());
    CHECK(s.picks == 0 && s.offer.empty());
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

}  // namespace

int main() {
  TestChoices();
  TestNuzlocke();
  TestRandomGems();
  TestModeFile();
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
    CHECK(PickReward(gemless, "", 0) == "Bash");
    CHECK(PickReward(gemless, "", 1) == "Chop Chop");
    CHECK(PickReward(gemless, "", 5) == "Eruptor");               // 5 % 3
    CHECK(PickReward(gemless, "chopchop", 1) == "Eruptor");       // Chop Chop is open already
    CHECK(PickReward(gemless, "Bash;Chop Chop;Eruptor", 7).empty());
    CHECK(PickReward({}, "", 3).empty());
    CHECK(PickReward({"Jet-Vac", "jetvac", "Pop Fizz"}, "", 1) == "Pop Fizz");  // one name, two spellings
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
  teams.Follow("Level_028");            // a new level: every team starts empty
  CHECK(teams.Count(0) == 0);
  CHECK(!teams.Refuses(0, "spyro", 1));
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

  // The same number skips the names already open and picks a later one.
  {
    const std::vector<std::string> names = {"Bash", "Chop Chop", "Eruptor"};
    CHECK(PickReward(names, "", 1) == "Chop Chop");
    CHECK(PickReward(names, "Bash", 1) == "Eruptor");
    CHECK(PickReward(names, "Bash;Chop Chop", 1) == "Eruptor");
  }

  // Who would join from each gem (GemJoiners) is who OpenGem then brings, for every gem opened next.
  for (const std::string_view game : {"Spyro's Adventure", "Giants", "Swap Force"}) {
    const Random one = [] { return 77u; };
    RunState state;
    const std::vector<std::string> gems = GemSkylanders(game);
    CHECK(GemJoiners(state, game)[1].empty());  // no seed yet
    SeedGems(state, one);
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
