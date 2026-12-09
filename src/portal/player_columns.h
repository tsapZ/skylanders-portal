#pragma once

// The player menu's columns (portal_rex/player_menu.cpp): one per player, then one for the controllers that don't play.
// The games have players 1 and 2 on guest users 0 and 1. Spyro's Adventure's extra players are player 3 on guest user 3
// (the fourth controller) and player 4 on guest user 2 (the third). The input system has four guest users, so with four
// players none is left over for "Not playing", and that column goes. No ImGui here, so it is unit-tested
// (tests/player_columns_test.cpp).

#include <cstdint>

namespace skylanders::portal {

struct PlayerColumns {
  int extras = 0;  // extra players: 0, 1 (player 3) or 2 (players 3 and 4); other values are clamped

  uint32_t Players() const;    // 2 + extras
  bool HasNotPlaying() const;  // a column for controllers that don't play (not with four players)
  uint32_t Columns() const;    // Players(), plus that column
  // The column of a controller on guest user `user`: its player's, else "Not playing" (column Players()). With four
  // players every guest user plays; a user past them (none exists) gets Columns(), no column.
  uint32_t ColumnOf(uint32_t user) const;
  // The guest user of a controller moved to `column` (< Columns()). For "Not playing": its own `natural_user` when
  // that one doesn't play, else guest user 2 (the slot the games keep for nobody while there is no player 4).
  uint32_t UserOfColumn(uint32_t column, uint32_t natural_user) const;
};

}  // namespace skylanders::portal
