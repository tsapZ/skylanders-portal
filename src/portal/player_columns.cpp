#include "portal/player_columns.h"

#include <algorithm>

namespace skylanders::portal {

namespace {

// The guest user of each player column: players 1 and 2 on 0 and 1, player 3 on 3, player 4 on 2.
constexpr uint32_t kColumnUser[4] = {0, 1, 3, 2};

}  // namespace

uint32_t PlayerColumns::Players() const { return 2u + uint32_t(std::clamp(extras, 0, 2)); }

bool PlayerColumns::HasNotPlaying() const { return Players() < 4; }

uint32_t PlayerColumns::Columns() const { return Players() + (HasNotPlaying() ? 1u : 0u); }

uint32_t PlayerColumns::ColumnOf(uint32_t user) const {
  for (uint32_t column = 0; column < Players(); ++column) {
    if (kColumnUser[column] == user) return column;
  }
  return HasNotPlaying() ? Players() : Columns();
}

uint32_t PlayerColumns::UserOfColumn(uint32_t column, uint32_t natural_user) const {
  if (column < Players()) return kColumnUser[column];
  return ColumnOf(natural_user) == Players() ? natural_user : 2u;
}

uint32_t PlayerColumns::UserOfSlot(uint32_t slot) const {
  if (extras <= 0 || slot >= 4) return slot;
  return kColumnUser[slot];
}

uint32_t PlayerColumns::GuestPlace(uint32_t user, uint32_t taken) const {
  if (extras <= 0) return user;
  const uint32_t own = ColumnOf(user);
  if (own >= Players()) return user;
  for (uint32_t column = 1; column < own; ++column) {
    if (!((taken >> kColumnUser[column]) & 1u)) return kColumnUser[column];
  }
  return user;
}

bool PlayerColumns::SilentForGame(uint32_t user, bool put_there, bool other_plays) const {
  return put_there && other_plays && ColumnOf(user) >= Players();
}

bool KeystrokeReachesGame(bool silent, bool held_since_menu, bool key_up) {
  return key_up || (!silent && !held_since_menu);
}

}  // namespace skylanders::portal
