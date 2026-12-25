#pragma once
// What a run's shop page shows and does (Core of Light #284), without the drawing or ReXGlue, unit-tested
// (tests/shop_page_test.cpp). portal_rex/run_shop.h opens the page, portal_rex/run_shop_look.h draws it.
//
// The cards are dealt once, when the page opens, and stay where they are: one that is bought is sold, by this player or by
// another one of the run (they share the purse and the stock).

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace skylanders::portal::run {

struct ShopCard {
  std::string skylander;
  bool sold = false;
};

class ShopPage {
 public:
  static constexpr size_t kNone = ~size_t{0};

  // The run's stock and purse as they are now: at the start and again while the page is open. The cards are dealt anew only
  // when somebody is in the stock who has no card (another level was finished meanwhile).
  void Update(const std::vector<std::string>& stock, uint32_t coins, uint32_t price);

  // Left and right, round and round, past the sold ones. Point: the mouse is on that card.
  void Move(int by);
  void Point(size_t card);

  enum class Press {
    kNothing,  // nothing left, or this one is sold
    kTooFew,   // not enough coins
    kBuy,      // chosen() is to be bought; Update with the run's new state shows it
  };
  Press Accept() const;

  const std::vector<ShopCard>& cards() const { return cards_; }
  // kNone with nothing left to buy.
  size_t chosen() const { return chosen_; }
  const std::string& chosen_name() const;
  uint32_t coins() const { return coins_; }
  uint32_t price() const { return price_; }
  bool enough() const { return coins_ >= price_; }
  uint32_t missing() const { return enough() ? 0 : price_ - coins_; }
  bool empty() const { return chosen_ == kNone; }

 private:
  void ChooseUnsold();

  std::vector<ShopCard> cards_;
  size_t chosen_ = kNone;
  uint32_t coins_ = 0;
  uint32_t price_ = 0;
};

}  // namespace skylanders::portal::run
