// figure_wish: who asked for which of the host's toys, for how long, and who gets the toy that is put on.

#include <string>
#include <utility>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/figure_wish.h"
#include "test_util.h"

using namespace skylanders::portal;
using namespace std::chrono_literals;
using Answer = FigureWishes::Answer;

namespace {
const FigureWishes::TimePoint kStart{};

WishedToy Toy(uint32_t uid, uint16_t id, uint16_t variant, std::string character, int half = 0) {
  return {uid, id, variant, std::move(character), half};
}
const WishedToy kBash = Toy(11, 4, 0, "Bash");
const WishedToy kBash2 = Toy(12, 4, 0x1801, "Bash");
const WishedToy kSpyro = Toy(13, 16, 0, "Spyro");
const WishedToy kTop = Toy(21, 2004, 0x2000, "Blast Zone", 1);
const WishedToy kBottom = Toy(22, 1004, 0x2000, "Blast Zone", 2);

FigureWish Wish(uint32_t player, std::vector<WishedToy> toys) { return {player, "?", std::move(toys)}; }
}  // namespace

int main() {
  {  // Asked, put on: it goes to who asked, once.
    FigureWishes w;
    CHECK(w.Ask(Wish(1, {kBash}), kStart) == Answer::kAsked);
    CHECK(w.All().size() == 1 && w.Of(1) && !w.Of(0));
    CHECK(!w.Arrived(kSpyro, kStart + 5s));
    CHECK(w.WhoAsked(kBash, kStart + 5s) == 1u && w.All().size() == 1);  // looking changes nothing
    CHECK(w.Arrived(kBash, kStart + 5s) == 1u);
    CHECK(w.All().empty() && !w.Arrived(kBash, kStart + 6s));
  }
  {  // The same again withdraws it, another one takes its place.
    FigureWishes w;
    w.Ask(Wish(1, {kBash}), kStart);
    CHECK(w.Asks(1, {kBash}) && !w.Asks(1, {kSpyro}) && !w.Asks(2, {kBash}) && !w.Asks(1, {}));
    CHECK(w.Ask(Wish(1, {kBash}), kStart + 1s) == Answer::kWithdrawn && w.All().empty());
    w.Ask(Wish(1, {kBash}), kStart);
    CHECK(w.Ask(Wish(1, {kSpyro}), kStart + 1s) == Answer::kAsked && w.All().size() == 1);
    CHECK(!w.WhoAsked(kBash, kStart + 2s) && w.WhoAsked(kSpyro, kStart + 2s) == 1u);
  }
  {  // A minute, also when nobody looked in between; then the same pick is a new wish.
    FigureWishes w;
    w.Ask(Wish(1, {kBash}), kStart);
    CHECK(w.WhoAsked(kBash, kStart + 59s) == 1u);
    CHECK(!w.WhoAsked(kBash, kStart + 60s) && !w.Arrived(kBash, kStart + 60s));
    CHECK(!w.Keep(kStart + 59s, nullptr) && w.All().size() == 1);
    CHECK(w.Ask(Wish(1, {kBash}), kStart + 61s) == Answer::kAsked);
    CHECK(w.WhoAsked(kBash, kStart + 100s) == 1u);
    CHECK(w.Keep(kStart + 121s, nullptr) && w.All().empty());
  }
  {  // Who left asks for nothing.
    FigureWishes w;
    w.Ask(Wish(1, {kBash}), kStart);
    w.Ask(Wish(2, {kSpyro}), kStart);
    CHECK(w.Keep(kStart + 1s, [](uint32_t player) { return player != 1; }));
    CHECK(w.All().size() == 1 && w.WhoAsked(kSpyro, kStart + 1s) == 2u);
    CHECK(w.Withdraw(2) && !w.Withdraw(2));
  }
  {  // Two players: one toy is asked for once; another toy of the same character is another wish, each gets theirs.
    FigureWishes w;
    w.Ask(Wish(1, {kBash}), kStart);
    CHECK(w.Ask(Wish(2, {kBash}), kStart) == Answer::kOtherAsked && !w.Of(2));
    CHECK(w.Ask(Wish(2, {kBash2}), kStart) == Answer::kAsked);
    CHECK(w.Arrived(kBash2, kStart + 1s) == 2u);
    CHECK(w.Arrived(kBash, kStart + 1s) == 1u);
  }
  {  // A refused wish leaves the player's earlier one.
    FigureWishes w;
    w.Ask(Wish(1, {kBash}), kStart);
    w.Ask(Wish(2, {kSpyro}), kStart);
    CHECK(w.Ask(Wish(2, {kBash}), kStart) == Answer::kOtherAsked && w.WhoAsked(kSpyro, kStart) == 2u);
  }
  {  // A second toy of the version, or another series of the character, will do; not while somebody else is choosing.
    FigureWishes w;
    w.Ask(Wish(1, {kBash}), kStart);
    CHECK(w.WhoAsked(Toy(99, 4, 0, "Bash"), kStart, true) == 1u);
    CHECK(!w.WhoAsked(kBash2, kStart, true) && w.WhoAsked(kBash2, kStart) == 1u);
    CHECK(!w.WhoAsked(Toy(0, 16, 0, "Spyro"), kStart));
  }
  {  // The oldest wish first when both would take it.
    FigureWishes w;
    w.Ask(Wish(3, {kBash}), kStart);
    w.Ask(Wish(1, {kBash2}), kStart + 1s);
    CHECK(w.Arrived(Toy(77, 4, 0x3000, "Bash"), kStart + 2s) == 3u);
    CHECK(w.Arrived(Toy(78, 4, 0x3000, "Bash"), kStart + 2s) == 1u);
  }
  {  // A Swapper: both halves, in any order, a top never for a bottom; done with the second.
    FigureWishes w;
    w.Ask(Wish(1, {kTop, kBottom}), kStart);
    CHECK(!w.WhoAsked(Toy(50, 9, 9, "Blast Zone", 0), kStart));
    CHECK(w.Arrived(kBottom, kStart + 1s) == 1u && w.All().size() == 1);
    CHECK(!w.Arrived(Toy(51, 1004, 0x2000, "Blast Zone", 2), kStart + 2s));  // a second bottom isn't asked for any more
    CHECK(w.Asks(1, {kTop, kBottom}));  // still what they picked
    CHECK(w.Arrived(kTop, kStart + 2s) == 1u && w.All().empty());
  }
  {  // The halves of two Swappers put together.
    FigureWishes w;
    const WishedToy other_bottom = Toy(32, 1007, 0x2000, "Wash Buckler", 2);
    w.Ask(Wish(1, {kTop, other_bottom}), kStart);
    CHECK(!w.Arrived(kBottom, kStart));
    CHECK(w.Arrived(other_bottom, kStart) == 1u && w.Arrived(kTop, kStart) == 1u);
  }
  {  // A creation crystal: only this one, another of its kind holds another Imaginator.
    FigureWishes w;
    w.Ask(Wish(1, {Toy(61, 681, 0, "")}), kStart);
    CHECK(!w.WhoAsked(Toy(62, 681, 0, ""), kStart) && w.WhoAsked(Toy(61, 681, 0, ""), kStart) == 1u);
  }
  {  // A toy whose serial number couldn't be read is no match for one without either.
    FigureWishes w;
    w.Ask(Wish(1, {Toy(0, 681, 0, "")}), kStart);
    CHECK(!w.WhoAsked(Toy(0, 700, 0, ""), kStart));
  }
  {  // With the catalog: the halves of a Swapper have one character and are told apart; a series has its character's name.
    const auto named = [](std::string_view name) -> WishedToy {
      for (const SkylanderInfo& sky : AllSkylanders()) {
        if (sky.name == name) return WishedToyOf(sky, 0);
      }
      CHECK(!"in the catalog");
      return {};
    };
    const WishedToy top = named("Blast Zone Top"), bottom = named("Blast Zone Bottom");
    CHECK(top.half == 1 && bottom.half == 2 && !top.character.empty() && top.character == bottom.character);
    const WishedToy bash = named("Bash"), second = named("Bash (Series 2)");
    CHECK(bash.half == 0 && bash.character == second.character && !(bash == second));
    for (const SkylanderInfo& sky : AllSkylanders()) {
      if (sky.category == "Creation Crystals") CHECK(WishedToyOf(sky, 5).character.empty());
    }
  }
  {  // Above the bars, each at its own side: the widest notices of a row of four beside each other, all on the screen.
    const auto middle = [](uint32_t player) {
      const WishSide side = WishSideOf(player);
      return side.left ? side.in : 1920 - side.in;
    };
    CHECK(middle(0) >= kWishBesideBar / 2 && middle(1) <= 1920 - kWishBesideBar / 2);
    CHECK(middle(2) - middle(0) >= kWishBesideBar && middle(3) - middle(2) >= kWishBesideBar);
    CHECK(middle(1) - middle(3) >= kWishBesideBar && kWishAboveSwapRow < kWishAboveBar);
  }
  // The backups of toys that stood on the portal, not the files next to them.
  CHECK(IsRealToyFile("C:/figs/real/Bash 1234.dump", "C:/figs"));
  CHECK(IsRealToyFile("C:/figs/./real/Bash 1234.dump", "C:/figs/"));
  CHECK(!IsRealToyFile("C:/figs/Bash.dump", "C:/figs") && !IsRealToyFile("C:/figs/real/old/Bash.dump", "C:/figs"));
  CHECK(!IsRealToyFile("real/Bash.dump", ""));
  return Finish("figure_wish");
}
