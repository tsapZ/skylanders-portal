#pragma once

// The player menu's columns (portal_rex/player_menu.cpp): one per player, then one for the controllers that don't play.
// The games have players 1 and 2 on guest users 0 and 1. Spyro's Adventure's extra players are player 3 on guest user 3
// and player 4 on guest user 2 (where the game reads their pads); with extras the third controller connected plays on
// guest user 3 and the fourth on 2 (UserOfSlot). The input system has four guest users, so with four players none is
// left over for "Not playing", and that column goes. No ImGui here, so it is unit-tested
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
  // The guest user of the controller connected as number `slot` (0-based), when nobody moved it: the players in
  // connection order, so with extras the third controller is player 3 (guest user 3) and the fourth player 4 (2).
  // Without extras, and past the four users, the slot itself. Core of Light #183 (2026-12-14): with users in
  // connection order the fourth controller took player 3 from the third one as it connected.
  uint32_t UserOfSlot(uint32_t slot) const;
  // The guest user a co-op guest on `user` plays as when their Skylander goes on: the first player after player 1 with no
  // Skylander on, at most their own place (`taken`: bit n, a Skylander of guest user n's player is on). Only in a game
  // with extra players: it gives them one only while players 1 and 2 have theirs, and while player 2 has none any
  // Skylander that comes is player 2's, so a guest on player 3 couldn't join as long as player 2's guest had chosen
  // none (code review 2026-12-17).
  uint32_t GuestPlace(uint32_t user, uint32_t taken) const;
  // A controller on guest user `user` that the player put into "Not playing" (`put_there`): the game must see it
  // untouched. The guest user alone wasn't enough: the games let player 2 join by any controller's A, also one on a user
  // that nobody plays (Core of Light #310, 2026-12-24). One that nobody put there (the third controller in a game with two
  // players) may still join, and so may one whose user plays by now (extra players turned on since). `other_plays`: another
  // connected controller plays for somebody. Without one it isn't silent: the only controller must never go dead, also
  // when the others were unplugged later.
  bool SilentForGame(uint32_t user, bool put_there, bool other_plays) const;
};

// Whether a controller's key press or release (XamInputGetKeystroke) reaches the game. `silent`: SilentForGame;
// `held_since_menu`: it still holds the button that closed a menu, which isn't the game's either. Letting go always gets
// through: the game may have seen the press before.
bool KeystrokeReachesGame(bool silent, bool held_since_menu, bool key_up);

}  // namespace skylanders::portal
