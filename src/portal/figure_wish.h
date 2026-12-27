#pragma once

// Asking for a real figure: a player who has no toys at hand picks one of the host's in the portal menu, everybody sees who
// would like what, and the toy goes to who asked once it is put on. Who asked for what, for how long, and who gets the toy
// that came. No ReXGlue dependency and no clock of its own, so it is unit-tested (tests/figure_wish_test.cpp).

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace skylanders::portal {

struct SkylanderInfo;

// A toy as far as a wish needs it. `uid`: its serial number (0: not known). `character`: its character's name without the
// version (menu_favourites.h FavouriteName), empty when only this very toy will do: a creation crystal is a kind, and
// another one of it holds another Imaginator. `half`: 0 a whole figure, 1 a Swapper's top, 2 its bottom.
struct WishedToy {
  uint32_t uid = 0;
  uint16_t id = 0, variant = 0;
  std::string character;
  int half = 0;

  bool operator==(const WishedToy&) const = default;
};

// The toy with this serial number, by its catalog entry.
WishedToy WishedToyOf(const SkylanderInfo& sky, uint32_t uid);

struct FigureWish {
  uint32_t player = 0;            // the guest user who asks
  std::string name;               // as everybody reads it
  std::vector<WishedToy> toys;    // two for a Swapper
  std::chrono::steady_clock::time_point until{};  // set by Ask

  // The toys asked for at first, also after one of them came: what the player picked.
  std::vector<WishedToy> picked;
};

inline constexpr std::chrono::seconds kWishTime{60};

// Where the wish of a player stands who is in the game already: above their own health bar, on a screen 1080 high (the units
// below). Read from pictures of all six games with two players and of Spyro's Adventure with four, 2026-12-28: the middle of
// player 2's bar is 1508 to 1644 from the left of 1920, and no player's picture reaches above 736 (Imaginators). Four stand in
// one row, player 1, 3, 4 and 2, the two inner ones 735 from their side.
inline constexpr float kWishAboveBar = 724;      // the notice's lower edge
inline constexpr float kWishAboveSwapRow = 700;  // the same with the three small Skylanders there (portal_swap_row)
inline constexpr float kWishBesideBar = 400;     // its greatest width: two neighbours of the row don't touch
struct WishSide {
  bool left = false;
  float in = 0;  // the notice's middle, from that side
};
// `player`: the number shown minus one. Player 1 has the toys and doesn't ask, but has a place all the same.
inline WishSide WishSideOf(uint32_t player) { return {player % 2 == 0, player < 2 ? 340.0f : 750.0f}; }

class FigureWishes {
 public:
  using TimePoint = std::chrono::steady_clock::time_point;

  enum class Answer {
    kAsked,       // the wish stands, in place of the player's last one
    kWithdrawn,   // the same again: no longer
    kOtherAsked,  // another player already asks for one of these toys; nothing changed
  };
  Answer Ask(FigureWish wish, TimePoint now);

  // The player's wish ends (they left). False without one.
  bool Withdraw(uint32_t player);
  void Clear() { wishes_.clear(); }

  // Wishes whose time is over go, and those of players `still_here` doesn't know. True if one went.
  bool Keep(TimePoint now, const std::function<bool(uint32_t player)>& still_here);

  // Who asked for this toy: the one who wants this very toy, else this version, else this character in another version (two
  // series of one Skylander look alike), the oldest wish first. `exact`: without the last step, for a toy that is probably
  // meant for somebody else. Changes nothing.
  std::optional<uint32_t> WhoAsked(const WishedToy& toy, TimePoint now, bool exact = false) const;
  // The same for a toy that is on now: it is off that wish, and a wish with nothing left to wait for is done.
  std::optional<uint32_t> Arrived(const WishedToy& toy, TimePoint now, bool exact = false);

  const FigureWish* Of(uint32_t player) const;
  // Whether `player` asks for just these (the menu's button then withdraws).
  bool Asks(uint32_t player, const std::vector<WishedToy>& toys) const;
  // Oldest first.
  const std::vector<FigureWish>& All() const { return wishes_; }

 private:
  struct Match {
    size_t wish, toy;
  };
  std::optional<Match> Find(const WishedToy& toy, TimePoint now, bool exact) const;

  std::vector<FigureWish> wishes_;
};

// Whether a figure file is the backup of a toy that stood on the real portal once: those are in the folder "real" of the
// figures folder (hybrid/real_portal_bridge.h). Every other file was made by the menu or put there by hand.
bool IsRealToyFile(const std::filesystem::path& file, const std::filesystem::path& figures_dir);

}  // namespace skylanders::portal
