// player_columns: the player menu's columns with 0, 1 or 2 extra players (Spyro's Adventure's players 3 and 4).

#include "portal/player_columns.h"
#include "test_util.h"

using namespace skylanders::portal;

int main() {
  // Two players: Player 1, Player 2, Not playing (guest users 2 and 3 don't play).
  {
    const PlayerColumns c{0};
    CHECK(c.Players() == 2 && c.HasNotPlaying() && c.Columns() == 3);
    CHECK(c.ColumnOf(0) == 0 && c.ColumnOf(1) == 1 && c.ColumnOf(2) == 2 && c.ColumnOf(3) == 2);
    CHECK(c.UserOfColumn(0, 3) == 0 && c.UserOfColumn(1, 3) == 1);
    // Out of the game: its own slot when that one doesn't play, else guest user 2.
    CHECK(c.UserOfColumn(2, 3) == 3);
    CHECK(c.UserOfColumn(2, 2) == 2);
    CHECK(c.UserOfColumn(2, 0) == 2);
  }
  // Player 3 (guest user 3, the fourth controller): his column before Not playing; user 2 doesn't play.
  {
    const PlayerColumns c{1};
    CHECK(c.Players() == 3 && c.HasNotPlaying() && c.Columns() == 4);
    CHECK(c.ColumnOf(3) == 2 && c.ColumnOf(2) == 3);
    CHECK(c.UserOfColumn(2, 0) == 3);
    CHECK(c.UserOfColumn(3, 2) == 2 && c.UserOfColumn(3, 3) == 2 && c.UserOfColumn(3, 0) == 2);
  }
  // Players 3 and 4: four player columns and no Not playing (every guest user plays); player 4 is guest user 2.
  {
    const PlayerColumns c{2};
    CHECK(c.Players() == 4 && !c.HasNotPlaying() && c.Columns() == 4);
    CHECK(c.ColumnOf(0) == 0 && c.ColumnOf(1) == 1 && c.ColumnOf(3) == 2 && c.ColumnOf(2) == 3);
    CHECK(c.UserOfColumn(2, 0) == 3 && c.UserOfColumn(3, 0) == 2);
    // A user past the four (none exists): no column.
    CHECK(c.ColumnOf(4) == c.Columns());
    // Every column's user lands back in that column.
    for (uint32_t column = 0; column < c.Columns(); ++column) CHECK(c.ColumnOf(c.UserOfColumn(column, 0)) == column);
  }
  // The same round trip with one extra player and with none (Not playing included).
  for (int extras = 0; extras <= 1; ++extras) {
    const PlayerColumns c{extras};
    for (uint32_t column = 0; column < c.Columns(); ++column) {
      for (uint32_t natural = 0; natural < 4; ++natural) CHECK(c.ColumnOf(c.UserOfColumn(column, natural)) == column);
    }
  }
  // A co-op guest's Skylander takes the first free place after player 1 (bits: guest users 0..3).
  {
    const PlayerColumns none{0}, three{1}, four{2};
    constexpr uint32_t kOne = 1u << 0, kTwo = 1u << 1, kThree = 1u << 3, kFour = 1u << 2;  // the players' bits
    // Two players: never moved.
    for (uint32_t user = 0; user < 4; ++user) CHECK(none.GuestPlace(user, kOne) == user);
    // The second guest's (player 3) comes first: it is player 2's. With player 2's on it stays player 3's.
    CHECK(three.GuestPlace(3, kOne) == 1 && four.GuestPlace(3, kOne) == 1);
    CHECK(three.GuestPlace(3, kOne | kTwo) == 3 && four.GuestPlace(3, kOne | kTwo) == 3);
    // The third guest's (player 4, guest user 2) likewise, the first free one.
    CHECK(four.GuestPlace(2, kOne) == 1 && four.GuestPlace(2, kOne | kTwo) == 3);
    CHECK(four.GuestPlace(2, kOne | kThree) == 1 && four.GuestPlace(2, kOne | kTwo | kThree) == 2);
    // Never a later place than their own, and never player 1's.
    CHECK(four.GuestPlace(1, kOne | kTwo) == 1 && four.GuestPlace(1, 0) == 1 && four.GuestPlace(0, 0) == 0);
    CHECK(four.GuestPlace(3, kTwo | kFour) == 3);
    // A guest whose controller doesn't play stays where they are.
    CHECK(three.GuestPlace(2, kOne) == 2);
  }
  // Controllers in connection order (CoL #183): without extras slot n is guest user n; with extras the third controller
  // is player 3 (guest user 3) and the fourth player 4 (user 2), or Not playing with only player 3.
  {
    const PlayerColumns none{0}, three{1}, four{2};
    for (uint32_t slot = 0; slot < 6; ++slot) CHECK(none.UserOfSlot(slot) == slot);
    CHECK(three.UserOfSlot(0) == 0 && three.UserOfSlot(1) == 1 && three.UserOfSlot(2) == 3 && three.UserOfSlot(3) == 2);
    CHECK(four.UserOfSlot(2) == 3 && four.UserOfSlot(3) == 2 && four.UserOfSlot(4) == 4);
    // The n-th controller lands in player n's column; with three players the fourth in Not playing.
    for (uint32_t slot = 0; slot < 4; ++slot) CHECK(four.ColumnOf(four.UserOfSlot(slot)) == slot);
    for (uint32_t slot = 0; slot < 3; ++slot) CHECK(three.ColumnOf(three.UserOfSlot(slot)) == slot);
    CHECK(three.ColumnOf(three.UserOfSlot(3)) == three.Players());
    // Each of the four users once.
    for (int extras = 0; extras <= 2; ++extras) {
      const PlayerColumns c{extras};
      uint32_t seen = 0;
      for (uint32_t slot = 0; slot < 4; ++slot) seen |= 1u << c.UserOfSlot(slot);
      CHECK(seen == 0xFu);
    }
  }
  // "Not playing" by hand is silent for the game (Core of Light #310): one pad that shows up twice, its first entry put
  // aside and the second made player 1, still joined player 2, because the games take any controller's A for that.
  {
    const PlayerColumns none{0}, three{1}, four{2};
    // Wherever the menu's last column puts it, by hand it is silent; the third controller nobody moved is not.
    for (uint32_t natural = 0; natural < 4; ++natural) {
      const uint32_t user = none.UserOfColumn(none.Players(), natural);
      CHECK(none.SilentForGame(user, true, true) && !none.SilentForGame(user, false, true));
      const uint32_t beside = three.UserOfColumn(three.Players(), natural);
      CHECK(three.SilentForGame(beside, true, true) && !three.SilentForGame(beside, false, true));
    }
    // A player's controller never is, nor one whose guest user plays since extra players were turned on.
    for (uint32_t column = 0; column < 2; ++column) CHECK(!none.SilentForGame(none.UserOfColumn(column, 2), true, true));
    CHECK(!four.SilentForGame(2, true, true) && !four.SilentForGame(3, true, true) && !three.SilentForGame(3, true, true));
    // The only controller never is, wherever it was put: nobody could play on.
    for (uint32_t user = 0; user < 4; ++user) CHECK(!none.SilentForGame(user, true, false));
    // Key presses: none from a silent one or from the button that closed a menu; letting go always gets through.
    CHECK(skylanders::portal::KeystrokeReachesGame(false, false, false));
    CHECK(!skylanders::portal::KeystrokeReachesGame(true, false, false));
    CHECK(!skylanders::portal::KeystrokeReachesGame(false, true, false));
    CHECK(skylanders::portal::KeystrokeReachesGame(true, true, true));
  }
  // Values out of range are clamped.
  CHECK((PlayerColumns{-1}).Players() == 2);
  CHECK((PlayerColumns{7}).Players() == 4 && (PlayerColumns{7}).Columns() == 4);
  return Finish("player_columns");
}
