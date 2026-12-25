#pragma once

// The texts of the row "New Skylanders" on the portal menu's page "Game mode" (a Nuzlocke run by finished levels or by Soul
// Gems, run_logic.h RunState::gems). Apart from the menu's lists, so the tests can read them: both languages, and short
// enough for the row, where the choice stands on the right of the small line.

namespace skylanders::run_way_text {

struct Line {
  const char* english;
  const char* german;
  constexpr const char* In(bool in_german) const { return in_german ? german : english; }
};

inline constexpr Line kTitle{"New Skylanders", "Neue Skylander"};
inline constexpr Line kLevels{"Finished levels", "Geschaffte Level"};
inline constexpr Line kGems{"Soul Gems", "Seelensteine"};
// The small line under the title, by the choice; kNextRun while the run under way began with the other one.
inline constexpr Line kLevelsInfo{"How others join after your first one", "So kommen nach dem ersten weitere dazu"};
inline constexpr Line kGemsInfo{"Found in this run; the others come with levels",
                                "Im Durchlauf gefunden; die anderen mit Leveln"};
inline constexpr Line kNextRun{"From your next run on; this one stays as it is",
                               "Erst ab dem n\xC3\xA4" "chsten Durchlauf, dieser bleibt so"};
// The mode's own line with Soul Gems, in place of "a new one per level".
inline constexpr Line kNuzlockeInfo{"One Skylander at first, more by Soul Gems; if one falls, it's gone (all six games)",
                                    "Am Anfang ein Skylander, neue durch Seelensteine; wer f\xC3\xA4llt, ist weg "
                                    "(alle sechs Spiele)"};

}  // namespace skylanders::run_way_text
