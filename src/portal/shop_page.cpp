#include "portal/shop_page.h"

#include <algorithm>

namespace skylanders::portal::run {

void ShopPage::Update(const std::vector<std::string>& stock, uint32_t coins, uint32_t price) {
  coins_ = coins;
  price_ = price;
  const bool known = std::ranges::all_of(stock, [&](const std::string& name) {
    return std::ranges::any_of(cards_, [&](const ShopCard& card) { return card.skylander == name && !card.sold; });
  });
  if (!known) {
    cards_.clear();
    for (const std::string& name : stock) cards_.push_back({name, false});
    chosen_ = kNone;
  } else {
    for (ShopCard& card : cards_) card.sold = std::ranges::find(stock, card.skylander) == stock.end();
  }
  ChooseUnsold();
}

// The one next to a card that was sold just now: to the right first, as a hand goes on.
void ShopPage::ChooseUnsold() {
  if (chosen_ < cards_.size() && !cards_[chosen_].sold) return;
  const size_t from = chosen_ < cards_.size() ? chosen_ : 0;
  chosen_ = kNone;
  for (size_t i = 0; i < cards_.size(); ++i) {
    const size_t at = (from + i) % cards_.size();
    if (!cards_[at].sold) {
      chosen_ = at;
      return;
    }
  }
}

void ShopPage::Move(int by) {
  if (chosen_ == kNone || by == 0) return;
  const size_t count = cards_.size(), step = by > 0 ? 1 : count - 1;
  do {
    chosen_ = (chosen_ + step) % count;
  } while (cards_[chosen_].sold);  // chosen() was one that isn't, so this ends
}

void ShopPage::Point(size_t card) {
  if (card < cards_.size() && !cards_[card].sold) chosen_ = card;
}

ShopPage::Press ShopPage::Accept() const {
  if (chosen_ == kNone) return Press::kNothing;
  return enough() ? Press::kBuy : Press::kTooFew;
}

const std::string& ShopPage::chosen_name() const {
  static const std::string nobody;
  return chosen_ < cards_.size() ? cards_[chosen_].skylander : nobody;
}

}  // namespace skylanders::portal::run
