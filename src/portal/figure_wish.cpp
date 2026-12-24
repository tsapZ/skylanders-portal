#include "portal/figure_wish.h"

#include <algorithm>
#include <utility>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"
#include "portal/menu_favourites.h"

namespace skylanders::portal {

namespace {
// 3: this very toy, 2: this version of it, 1: its character in another version, 0: something else.
int Likeness(const WishedToy& wished, const WishedToy& toy) {
  if (wished.uid && wished.uid == toy.uid) return 3;
  if (wished.character.empty() || wished.half != toy.half) return 0;
  if (wished.id == toy.id && wished.variant == toy.variant) return 2;
  return wished.character == toy.character ? 1 : 0;
}
}  // namespace

WishedToy WishedToyOf(const SkylanderInfo& sky, uint32_t uid) {
  WishedToy toy{uid, sky.id, sky.variant, {}, 0};
  if (sky.category != "Creation Crystals") toy.character = FavouriteName(sky);
  const SwapperHalf half = GetSwapperHalf(sky);
  toy.half = half == SwapperHalf::kTop ? 1 : half == SwapperHalf::kBottom ? 2 : 0;
  return toy;
}

FigureWishes::Answer FigureWishes::Ask(FigureWish wish, TimePoint now) {
  Keep(now, nullptr);
  if (Asks(wish.player, wish.toys)) {
    Withdraw(wish.player);
    return Answer::kWithdrawn;
  }
  for (const FigureWish& other : wishes_) {
    if (other.player == wish.player) continue;
    for (const WishedToy& toy : other.toys) {
      if (std::ranges::any_of(wish.toys, [&](const WishedToy& t) { return Likeness(toy, t) == 3; })) return Answer::kOtherAsked;
    }
  }
  Withdraw(wish.player);
  wish.until = now + kWishTime;
  wish.picked = wish.toys;
  wishes_.push_back(std::move(wish));
  return Answer::kAsked;
}

bool FigureWishes::Withdraw(uint32_t player) {
  return std::erase_if(wishes_, [&](const FigureWish& w) { return w.player == player; }) != 0;
}

bool FigureWishes::Keep(TimePoint now, const std::function<bool(uint32_t)>& still_here) {
  return std::erase_if(wishes_, [&](const FigureWish& w) {
           return now >= w.until || (still_here && !still_here(w.player));
         }) != 0;
}

std::optional<FigureWishes::Match> FigureWishes::Find(const WishedToy& toy, TimePoint now, bool exact) const {
  std::optional<Match> found;
  int best = exact ? 1 : 0;
  for (size_t w = 0; w < wishes_.size(); ++w) {
    if (now >= wishes_[w].until) continue;
    for (size_t t = 0; t < wishes_[w].toys.size(); ++t) {
      if (const int likeness = Likeness(wishes_[w].toys[t], toy); likeness > best) {
        best = likeness;
        found = Match{w, t};
      }
    }
  }
  return found;
}

std::optional<uint32_t> FigureWishes::WhoAsked(const WishedToy& toy, TimePoint now, bool exact) const {
  const auto match = Find(toy, now, exact);
  return match ? std::optional(wishes_[match->wish].player) : std::nullopt;
}

std::optional<uint32_t> FigureWishes::Arrived(const WishedToy& toy, TimePoint now, bool exact) {
  const auto match = Find(toy, now, exact);
  if (!match) return std::nullopt;
  FigureWish& wish = wishes_[match->wish];
  const uint32_t player = wish.player;
  wish.toys.erase(wish.toys.begin() + ptrdiff_t(match->toy));
  if (wish.toys.empty()) wishes_.erase(wishes_.begin() + ptrdiff_t(match->wish));
  return player;
}

const FigureWish* FigureWishes::Of(uint32_t player) const {
  const auto it = std::ranges::find(wishes_, player, &FigureWish::player);
  return it == wishes_.end() ? nullptr : &*it;
}

bool FigureWishes::Asks(uint32_t player, const std::vector<WishedToy>& toys) const {
  const FigureWish* wish = Of(player);
  return wish && !toys.empty() && wish->picked == toys;
}

bool IsRealToyFile(const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  return !figures_dir.empty() && file.lexically_normal().parent_path() == (figures_dir / "real").lexically_normal();
}

}  // namespace skylanders::portal
