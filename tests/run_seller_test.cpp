// run_seller: who has the shop and when the seller is made (Core of Light #284); run_logic: his wares and his theme.

#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"
#include "portal/run_logic.h"
#include "portal/run_seller.h"
#include "test_util.h"

using namespace skylanders::portal;
using namespace skylanders::portal::run;

namespace {

constexpr uint32_t kBoth = 0b11;

Random Counting(uint32_t start = 0) {
  auto next = std::make_shared<uint32_t>(start);
  return [next] { return (*next)++; };
}

void TestDesk() {
  SellerDesk desk;
  CHECK(desk.holder() == SellerDesk::kNobody);
  CHECK(!desk.TalkedTo(4, true, 0).open);  // no such player
  // Not now: nobody has it afterwards.
  const SellerAnswer later = desk.TalkedTo(0, false, 0);
  CHECK(!later.open && later.line == SellerLine::kNotNow && desk.holder() == SellerDesk::kNobody);

  const SellerAnswer first = desk.TalkedTo(1, true, 1000);
  CHECK(first.open && first.line == SellerLine::kNone && desk.holder() == 1);
  CHECK(desk.Holds(1, first.visit) && !desk.Holds(0, first.visit) && !desk.Holds(1, first.visit + 1));
  // The others wait, also in a moment when it may not open.
  CHECK(desk.TalkedTo(0, true, 1000).line == SellerLine::kBusy && !desk.TalkedTo(0, true, 1000).open);
  CHECK(desk.TalkedTo(0, false, 1000).line == SellerLine::kBusy);
  // Only this visit's own page closes it.
  CHECK(!desk.Closed(0, first.visit) && !desk.Closed(1, first.visit + 1) && desk.holder() == 1);
  CHECK(desk.Closed(1, first.visit) && desk.holder() == SellerDesk::kNobody);
  CHECK(!desk.Holds(1, first.visit));
  CHECK(!desk.Closed(1, first.visit));
  CHECK(desk.TalkedTo(0, true, 2000).open);

  // The same player again: a new visit, and the old page's late word doesn't end it.
  const SellerAnswer again = desk.TalkedTo(0, true, 3000);
  CHECK(again.open && again.visit != first.visit);
  CHECK(!desk.Closed(0, again.visit - 1) && desk.holder() == 0);
}

void TestFreed() {
  // Leaves or falls: his bit goes. Somebody else's doesn't matter.
  SellerDesk desk;
  CHECK(desk.Update(0, 0) == SellerFreed::kNo);
  desk.TalkedTo(1, true, 0);
  CHECK(desk.Update(0b10, 16) == SellerFreed::kNo && desk.holder() == 1);
  CHECK(desk.Update(0b01, 33) == SellerFreed::kLeft && desk.holder() == SellerDesk::kNobody);
  CHECK(desk.Update(0b01, 50) == SellerFreed::kNo);  // told once
  CHECK(desk.TalkedTo(0, true, 60).open);

  // The timeout, from the last sign of life.
  SellerDesk slow;
  const uint32_t visit = slow.TalkedTo(0, true, 1000).visit;
  CHECK(slow.Update(kBoth, 1000 + SellerDesk::kTimeoutMs - 1) == SellerFreed::kNo);
  CHECK(slow.Used(0, visit, 1000 + SellerDesk::kTimeoutMs - 1));
  CHECK(!slow.Used(1, visit, 5) && !slow.Used(0, visit + 1, 5));
  CHECK(slow.Update(kBoth, 1000 + SellerDesk::kTimeoutMs) == SellerFreed::kNo);
  CHECK(slow.Update(kBoth, 1000 + 2 * SellerDesk::kTimeoutMs) == SellerFreed::kTimeout);
  CHECK(slow.holder() == SellerDesk::kNobody);
}

// Two linked copies: the game's events come to both in the same frame, a page's words as text, also in the same frame.
struct Copies {
  SellerDesk a, b;
  SellerAnswer Talk(uint32_t player, uint64_t now) {
    const SellerAnswer one = a.TalkedTo(player, true, now), two = b.TalkedTo(player, true, now);
    CHECK(one.open == two.open && one.line == two.line && one.visit == two.visit);
    return one;
  }
  void Say(const std::string& text, uint64_t now) {
    CHECK(a.Hear(text, now) == b.Hear(text, now));
    Same();
  }
  SellerFreed Frame(uint32_t players, uint64_t now) {
    const SellerFreed one = a.Update(players, now);
    CHECK(one == b.Update(players, now));
    Same();
    return one;
  }
  void Same() { CHECK(a.holder() == b.holder() && a.visit() == b.visit()); }
};

void TestLinked() {
  Copies copies;
  // Both press in the same frame: the game's order decides, alike on both.
  const SellerAnswer one = copies.Talk(0, 100), two = copies.Talk(1, 100);
  CHECK(one.open && !two.open && two.line == SellerLine::kBusy);
  copies.Say(SellerDesk::UsedText(0, one.visit), 60'000);
  CHECK(copies.Frame(kBoth, 100'000) == SellerFreed::kNo);
  copies.Say(SellerDesk::ClosedText(0, one.visit), 100'016);
  CHECK(copies.a.holder() == SellerDesk::kNobody);
  // Player 2 opens it and their copy is gone without a word: player 1 gets it after the timeout at the latest.
  CHECK(copies.Talk(1, 100'100).open && copies.Talk(0, 100'200).line == SellerLine::kBusy);
  CHECK(copies.Frame(kBoth, 100'100 + SellerDesk::kTimeoutMs) == SellerFreed::kTimeout);
  CHECK(copies.Talk(0, 200'000).open);
  // The late word of the visit before.
  copies.Say(SellerDesk::ClosedText(1, two.visit), 200'016);
  CHECK(copies.b.holder() == 0);

  // What isn't one of the two lines changes nothing.
  const std::string whole = SellerDesk::ClosedText(0, copies.a.visit());
  for (const std::string& text : {std::string(), std::string("closed"), std::string("closed 0"), std::string("closed 0 x"),
                                  std::string("closed -1 3"), whole + " 1", whole + "x", "open" + whole.substr(6)}) {
    CHECK(!copies.a.Hear(text, 200'020) && copies.a.holder() == 0);
  }
  CHECK(copies.a.Hear(whole, 200'020) && copies.a.holder() == SellerDesk::kNobody);
}

void TestPlace() {
  using Step = SellerPlace::Step;
  SellerPlace place;
  CHECK(place.Update(true, false, true, false, 0) == Step::kNone);
  CHECK(place.Update(true, true, true, false, 1000) == Step::kNone);
  // A cutscene: the wait starts over after it.
  CHECK(place.Update(true, true, false, false, 2500) == Step::kNone);
  CHECK(place.Update(true, true, true, false, 1000 + SellerPlace::kWaitMs) == Step::kNone);
  CHECK(place.Update(true, true, true, false, 2500 + SellerPlace::kWaitMs) == Step::kMake);
  CHECK(place.Update(true, true, true, false, 4600) == Step::kNone);
  CHECK(place.Update(true, true, true, true, 4700) == Step::kArrived && place.waited_ms() == 200);
  // Switched off while he stands there, a cutscene: he stays, and isn't made twice.
  CHECK(place.Update(false, true, false, true, 90'000) == Step::kNone);
  CHECK(place.Update(true, true, true, true, 95'000) == Step::kNone);
  // The hub's next stage took him away: made anew.
  CHECK(place.Update(true, true, true, false, 100'000) == Step::kNone);
  CHECK(place.Update(true, true, true, false, 100'000 + SellerPlace::kWaitMs) == Step::kMake);
  // Nobody comes: given up once, until the next visit.
  const uint64_t made = 100'000 + SellerPlace::kWaitMs;
  CHECK(place.Update(true, true, true, false, made + SellerPlace::kGiveUpMs) == Step::kGaveUp);
  CHECK(place.Update(true, true, true, false, made + 10 * SellerPlace::kGiveUpMs) == Step::kNone);
  place.Update(true, false, true, false, 500'000);
  place.Update(true, true, true, false, 500'001);
  CHECK(place.Update(true, true, true, false, 500'001 + SellerPlace::kWaitMs) == Step::kMake);
  // Taken away before he was there: made again after a new wait, but not for ever.
  SellerPlace taken;
  uint64_t now = 0;
  taken.Update(true, true, true, false, now);
  for (uint32_t made_times = 1; made_times <= SellerPlace::kTries; ++made_times) {
    CHECK(taken.Update(true, true, true, false, now + SellerPlace::kWaitMs - 1) == Step::kNone);
    now += SellerPlace::kWaitMs;
    CHECK(taken.Update(true, true, true, false, now) == Step::kMake);
    now += 16;
    CHECK(taken.Update(true, true, true, false, now, true) == Step::kNone);
  }
  CHECK(taken.Update(true, true, true, false, now + SellerPlace::kWaitMs, true) == Step::kNone);
  CHECK(taken.Update(true, true, true, false, now + SellerPlace::kGiveUpMs, true) == Step::kGaveUp);
  // One that came after a try lost: there, and the tries count anew when the next stage takes him.
  SellerPlace later;
  later.Update(true, true, true, false, 0);
  CHECK(later.Update(true, true, true, false, SellerPlace::kWaitMs) == Step::kMake);
  CHECK(later.Update(true, true, true, false, SellerPlace::kWaitMs + 16, true) == Step::kNone);
  CHECK(later.Update(true, true, true, false, 2 * SellerPlace::kWaitMs + 16) == Step::kMake);
  CHECK(later.Update(true, true, true, true, 2 * SellerPlace::kWaitMs + 32) == Step::kArrived);
  // Off: never made, but at once (after the wait) when it is switched on in the hub.
  SellerPlace off;
  off.Update(false, true, true, false, 0);
  CHECK(off.Update(false, true, true, false, 60'000) == Step::kNone);
  CHECK(off.Update(true, true, true, false, 60'000 + SellerPlace::kWaitMs) == Step::kMake);
}

Element ElementOf(std::string_view name) {
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (IsRunCharacter(sky) && NameKey(CharacterName(sky)) == NameKey(name)) return FigureElement(sky);
  }
  return Element::kNone;
}

size_t CountOf(const RunState& state, Element element) {
  size_t out = 0;
  for (const std::string& name : SplitList(state.shop)) out += ElementOf(name) == element;
  return out;
}

void TestThemes() {
  // Spooky: one or two Undead. One seller per element, each with a sound number of wares.
  const SellerTheme* spooky = ThemeOf(Element::kUndead);
  CHECK(spooky && spooky->seller == "Spooky" && spooky->least == 1 && spooky->most == 2);
  for (size_t i = 0; i < std::size(kSellerThemes); ++i) {
    const SellerTheme& theme = kSellerThemes[i];
    CHECK(theme.element != Element::kNone && theme.least >= 1 && theme.least <= theme.most && theme.most < kShopSize);
    CHECK(ThemeOf(theme.element) == &theme);
    CHECK(ThemeNamed(ElementName(theme.element)) == &theme);
  }
  CHECK(!ThemeOf(Element::kNone) && !ThemeNamed("") && !ThemeNamed("Bacon"));

  for (const std::string_view game :
       {"Spyro's Adventure", "Giants", "Swap Force", "Trap Team", "SuperChargers", "Imaginators"}) {
    for (uint32_t start = 0; start < 60; ++start) {
      RunState s;
      DealWares(s, game, Counting(start * 7));
      const std::vector<std::string> wares = SplitList(s.shop);
      CHECK(wares.size() == kShopSize);
      const SellerTheme* theme = ThemeNamed(s.theme);
      CHECK(theme != nullptr);
      if (!theme) continue;
      const size_t themed = CountOf(s, theme->element);
      CHECK(themed >= theme->least && themed <= theme->most);
      for (const std::string& name : wares) {
        CHECK(HasSoulGem(game, name) && !IsStarter(game, name));  // a real Soul Gem of this game
      }
      CHECK(wares[0] != wares[1] && wares[1] != wares[2] && wares[0] != wares[2]);
    }
  }
  // The themed ware isn't always the first card, and the seller isn't always the same.
  bool elsewhere = false, another = false;
  std::string before;
  for (uint32_t start = 0; start < 60; ++start) {
    RunState s;
    DealWares(s, "Giants", Counting(start * 7));
    const SellerTheme* theme = ThemeNamed(s.theme);
    if (theme && ElementOf(SplitList(s.shop)[0]) != theme->element) elsewhere = true;
    if (!before.empty() && before != s.theme) another = true;
    before = s.theme;
  }
  CHECK(elsewhere && another);
}

void TestWares() {
  const std::string_view game = "Giants";
  const std::vector<std::string> story = {"Level_201", "Level_202"};
  RunRules rules{false, false, true};
  rules.seller = true;
  RunState s;
  FinishLevel(s, game, "Level_201", story, rules, Counting());
  const auto wares = SplitList(s.shop);
  CHECK(s.coins == kCoinsLevel && wares.size() == kShopSize && !s.theme.empty());
  // Kept in the file; a run without a seller writes no line of him.
  const RunState back = ParseRunState(FormatRunState(s));
  CHECK(back.shop == s.shop && back.theme == s.theme);
  CHECK(FormatRunState({}).find("theme") == std::string::npos);
  // Bought: free, and its place stays empty, also when the wares are looked at again.
  s.coins = kShopPrice;
  CHECK(Buy(s, wares[1]) && ListHas(s.open, wares[1]));
  RefreshWares(s, game, Counting());
  CHECK(SplitList(s.shop).size() == kShopSize - 1 && !ListHas(s.shop, wares[1]) && ListHas(s.shop, wares[0]));
  // Its Soul Gem was found in the level meanwhile: another ware in its place.
  s.open = ListAdd(s.open, wares[0]);
  RefreshWares(s, game, Counting());
  CHECK(SplitList(s.shop).size() == kShopSize - 1 && !ListHas(s.shop, wares[0]));
  // In another game: only what that game has.
  RefreshWares(s, "Spyro's Adventure", Counting());
  for (const std::string& name : SplitList(s.shop)) CHECK(HasSoulGem("Spyro's Adventure", name));

  // One Soul Gem is left and all three wares have none here: it gets one of the places.
  RunState one;
  std::string left;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    const std::string name(CharacterName(sky));
    if (!IsRunCharacter(sky) || !HasSoulGem(game, name) || IsStarter(game, name)) continue;
    if (left.empty()) left = name;
    if (name != left) one.open = ListAdd(one.open, name);
  }
  const std::vector<std::string> without = RewardCandidates(game);
  for (size_t i = 0; i < 3; ++i) one.shop = ListAdd(one.shop, without[i]);
  RefreshWares(one, game, Counting());
  CHECK(SplitList(one.shop).size() == 3 && ListHas(one.shop, left));

  // Every Soul Gem's Skylander is free: the run's other Skylanders come, and at the very end nobody.
  RunState late;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (IsRunCharacter(sky) && HasSoulGem(game, CharacterName(sky))) late.open = ListAdd(late.open, CharacterName(sky));
  }
  DealWares(late, game, Counting());
  CHECK(SplitList(late.shop).size() == kShopSize);
  for (const std::string& name : SplitList(late.shop)) CHECK(!HasSoulGem(game, name) && !ListHas(late.open, name));
  for (const std::string& name : RewardCandidates(game)) late.open = ListAdd(late.open, name);
  DealWares(late, game, Counting());
  CHECK(late.shop.empty() && late.theme.empty());

  // A Nuzlocke run: never one that fell, never one that can't be put on.
  RunState nuzlocke;
  nuzlocke.nuzlocke = true;
  nuzlocke.fallen = "Eye-Brawl;Hot Head";
  nuzlocke.only = {NameKey("Eye-Brawl"), NameKey("Crusher"), NameKey("Bash")};
  DealWares(nuzlocke, game, Counting());
  CHECK(SplitList(nuzlocke.shop).size() == 2 && ListHas(nuzlocke.shop, "Crusher") && ListHas(nuzlocke.shop, "Bash"));
  // No game known: nothing to sell.
  RunState none;
  DealWares(none, "", Counting());
  CHECK(none.shop.empty() && none.theme.empty());
}

}  // namespace

int main() {
  TestDesk();
  TestFreed();
  TestLinked();
  TestPlace();
  TestThemes();
  TestWares();
  return Finish("run_seller");
}
