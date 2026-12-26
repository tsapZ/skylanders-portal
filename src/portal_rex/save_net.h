#pragma once
// Tells the player once when the game plays on without saving (portal/save_net.h has the rule). Every game has it, with
// RegisterPortalMenu; it needs an SDK that counts the saves (rex/system/xam/save_counts.h), with an older one it is off.

namespace skylanders {

// Starts it (RegisterPortalMenu does).
void RegisterSaveNet();

// Nothing is meant to be saved in this session, so it stays quiet from now on: a level the dev kit loads past the title, a
// co-op guest's own copy of the game. `why` goes into the log. Any thread.
void SaveNetOff(const char* why);

}  // namespace skylanders
