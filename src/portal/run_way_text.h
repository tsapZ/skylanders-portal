#pragma once

// The texts of the row "New Skylanders" on the portal menu's page "Game mode" (a Nuzlocke run by finished levels or by Soul
// Gems, run_logic.h RunState::gems), and the small lines under the page's switches: every switch says what it does (the
// owner, 2026-12-25). Apart from the menu's lists, so the tests can read them: both languages, and short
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

// Under the run's switches. The launcher's page has the same ones in longer words (game_modes_ui.cpp).
inline constexpr Line kRandomInfo{"Every newly finished level frees some",
                                  "Neu geschaffte Level bringen zuf\xC3\xA4" "llige Skylander"};
inline constexpr Line kPickInfo{"You choose yourself, or take coins instead",
                                "Du w\xC3\xA4" "hlst selbst oder nimmst stattdessen M\xC3\xBC" "nzen"};
inline constexpr Line kShopInfo{"New levels bring coins to buy Skylanders with",
                                "Neue Level bringen M\xC3\xBC" "nzen zum Kauf von Skylandern"};
inline constexpr Line kRedrawInfo{"At the start, three others to choose from",
                                  "Am Anfang drei andere zur Auswahl"};

}  // namespace skylanders::run_way_text
