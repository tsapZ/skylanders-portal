// shop_page: the page of a run's shop (Core of Light #284), together with run_logic's Buy as the page uses it.

#include <string>
#include <vector>

#include "portal/run_logic.h"
#include "portal/shop_page.h"
#include "test_util.h"

using namespace skylanders::portal::run;

namespace {

// As the page does it: what the run has, then the button.
void Show(ShopPage& page, const RunState& state) { page.Update(SplitList(state.shop), state.coins, kShopPrice); }
bool Press(ShopPage& page, RunState& state) {
  if (page.Accept() != ShopPage::Press::kBuy) return false;
  const bool bought = Buy(state, page.chosen_name());
  Show(page, state);
  return bought;
}
// The game closed and started again.
RunState Restarted(const RunState& state) { return ParseRunState(FormatRunState(state)); }

RunState Run(const char* shop, uint32_t coins) {
  RunState state;
  state.shop = shop;
  state.coins = coins;
  return state;
}

void TestChoosing() {
  ShopPage page;
  CHECK(page.empty() && page.cards().empty() && page.chosen_name().empty());
  CHECK(page.Accept() == ShopPage::Press::kNothing);
  page.Move(1);
  page.Update({"Cynder", "Hex", "Spyro"}, 250, 100);
  CHECK(page.cards().size() == 3 && page.chosen_name() == "Cynder" && page.enough() && page.missing() == 0);
  page.Move(-1);
  CHECK(page.chosen_name() == "Spyro");
  page.Move(1);
  page.Move(1);
  CHECK(page.chosen_name() == "Hex");
  page.Point(2);
  CHECK(page.chosen_name() == "Spyro");
  page.Point(3);  // no such card
  CHECK(page.chosen_name() == "Spyro");
  // Another player bought Hex: the cards stay in place, the choice too, and Hex can't be chosen.
  page.Update({"Cynder", "Spyro"}, 150, 100);
  CHECK(page.cards().size() == 3 && page.cards()[1].sold && page.chosen_name() == "Spyro" && page.coins() == 150);
  page.Move(-1);
  CHECK(page.chosen_name() == "Cynder");
  page.Point(1);
  CHECK(page.chosen_name() == "Cynder");
  // Another level was finished: new cards.
  page.Update({"Bash", "Zook"}, 250, 100);
  CHECK(page.cards().size() == 2 && !page.cards()[0].sold && page.chosen_name() == "Bash");
  // One that was sold here and is in the stock again is a new offer as well.
  page.Update({"Zook"}, 150, 100);
  page.Update({"Bash", "Zook"}, 150, 100);
  CHECK(page.cards().size() == 2 && !page.cards()[0].sold && !page.cards()[1].sold);
}

void TestBuying() {
  RunState state = Run("Cynder;Hex;Spyro", 250);
  ShopPage page;
  Show(page, state);
  page.Move(1);
  CHECK(Press(page, state));
  CHECK(state.coins == 150 && ListHas(state.open, "Hex") && !ListHas(state.shop, "Hex"));
  CHECK(page.cards()[1].sold && page.chosen_name() == "Spyro" && page.coins() == 150);

  // The game starts again in between: the coins, the unlocked one and the rest of the stock are there.
  state = Restarted(state);
  CHECK(state.coins == 150 && ListHas(state.open, "Hex"));
  ShopPage after;
  Show(after, state);
  CHECK(after.cards().size() == 2 && after.chosen_name() == "Cynder" && after.enough());

  CHECK(Press(after, state));
  CHECK(state.coins == 50 && ListHas(state.open, "Cynder") && after.chosen_name() == "Spyro");
  // Too few for the last one: nothing changes.
  CHECK(!after.enough() && after.missing() == 50 && after.Accept() == ShopPage::Press::kTooFew);
  CHECK(!Press(after, state) && state.coins == 50 && !ListHas(state.open, "Spyro"));
}

void TestLastCoins() {
  RunState state = Run("Cynder", kShopPrice);
  ShopPage page;
  Show(page, state);
  CHECK(page.enough() && Press(page, state));
  CHECK(state.coins == 0 && state.shop.empty() && ListHas(state.open, "Cynder"));
  // Sold out: the card stays, there is nothing to choose, and the button does nothing.
  CHECK(page.empty() && page.cards().size() == 1 && page.cards()[0].sold);
  CHECK(page.Accept() == ShopPage::Press::kNothing && !Press(page, state));
  // Opened again, also after a restart: no cards.
  state = Restarted(state);
  ShopPage again;
  Show(again, state);
  CHECK(again.empty() && again.cards().empty() && again.coins() == 0);

  RunState poor = Run("Cynder", kShopPrice - 1);
  Show(again, poor);
  CHECK(again.missing() == 1 && again.Accept() == ShopPage::Press::kTooFew);
}

void TestBoughtElsewhere() {
  // Two pages of one run: the second one still shows a Skylander the first one just bought. Nothing is paid twice.
  RunState state = Run("Cynder;Hex", 300);
  ShopPage one, two;
  Show(one, state);
  Show(two, state);
  CHECK(Press(one, state) && state.coins == 200);
  CHECK(two.chosen_name() == "Cynder" && !Press(two, state) && state.coins == 200);
  CHECK(two.cards()[0].sold && two.chosen_name() == "Hex");
}

}  // namespace

int main() {
  TestChoosing();
  TestBuying();
  TestLastCoins();
  TestBoughtElsewhere();
  return Finish("shop_page");
}
