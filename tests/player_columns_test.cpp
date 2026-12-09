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
  // Values out of range are clamped.
  CHECK((PlayerColumns{-1}).Players() == 2);
  CHECK((PlayerColumns{7}).Players() == 4 && (PlayerColumns{7}).Columns() == 4);
  return Finish("player_columns");
}
