#pragma once
// "No healing" (run_no_healing, off by default): damage stays. Food, elixirs, abilities, a level-up and the start of a level
// give no health back; a level-up or a hat still raises the maximum, the share left stays the same. At a level change
// whoever has less than a quarter gets a quarter, the fallen ones too (in a Nuzlocke run those stay out all the same). Its own
// switch on the Game mode page, in every kind of run and in Challenge; the normal game has none.
//
// The rules are portal/health_ledger.h; this keeps them in health_run.txt next to the figures, by game and by the toy's serial
// number. The game brings the hooks: it says OfferNoHealing at its start (the row in the menu and all of this stay away
// without it), and its health setter asks HealthLeft before a rise and reports a fall to HealthLost. Battle Mode is the
// game's to leave out: nothing asked, nothing reported.
//
// Any thread. The file is read once, at the first question; it is written on a thread of its own: at a level change, else 10 s
// after a change at the latest, and when the game closes. When that fails it is tried again every 10 s, and the player is told.

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <rex/cvar.h>

REXCVAR_DECLARE(bool, run_no_healing);

namespace skylanders::run {

// This game can keep its Skylanders from healing; `game` as in portal_menu_games. Once, before the game runs.
void OfferNoHealing(std::string_view game);
bool NoHealingOffered();

// Whether the rule is on. Cheap: a flag, for hooks in every health change.
inline bool NoHealing() { return REXCVAR_GET(run_no_healing); }

// The share of its maximum the Skylander with these serial numbers (a swapper: both halves) has left; nothing when no loss of
// it is known, and then the game's own value counts.
std::optional<double> HealthLeft(std::span<const uint32_t> serials);
// A player's Skylander in play has only `share` of its maximum left.
void HealthLost(std::span<const uint32_t> serials, double share);
// The game itself lets this fallen Skylander stand up again: a quarter, as at a level change.
void HealthBack(std::span<const uint32_t> serials);
// Another level is being loaded (a restart of the same one counts too).
void HealthLevelChanged();

// Everybody healthy again, in all six games (a new run, or the rule turned on in the menu). Writes the file.
void HealthStartOver();
// Writes what isn't in the file yet, at once: when the game closes.
void KeepHealth();

}  // namespace skylanders::run
