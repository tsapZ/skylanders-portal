#pragma once

// LiveSplit for speedrunners (Core of Light #175): the game tells LiveSplit's own timer server when a level loads, so
// its game time can leave the loads out, and (if wanted) splits each time a new level has its player. No gameplay
// changes and nothing else goes out: only the timer commands, only to this PC (127.0.0.1).
//
// LiveSplit side: Control > Start TCP Server (port 16834 unless changed in its settings), and compare against Game
// Time. The timer is started by the runner as usual (a split key or LiveSplit's own auto start).
//
// "Loading" is what dev/where.h knows in all six games: from the moment player 1 is no longer in a level (a level
// change, the title, a load) until a level has its player again.

#include "portal_rex/settings_menu.h"

namespace skylanders {

// A thread of its own that connects while livesplit is on and LiveSplit's server listens, and lets go when it is
// switched off. Call once from ReXApp::OnPostSetup.
void StartLiveSplit();

// The F4 rows: livesplit (off / on, at once) and livesplit_split_levels.
Setting LiveSplitSetting();
Setting LiveSplitSplitLevelsSetting();

}  // namespace skylanders
