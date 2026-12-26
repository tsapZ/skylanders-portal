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
inline constexpr Line kGemRandomInfo{"Who is in which gem is decided once per run",
                                     "Wer in welchem steckt, steht pro Durchlauf fest"};
inline constexpr Line kPickInfo{"You choose yourself, or take coins instead",
                                "Du w\xC3\xA4" "hlst selbst oder nimmst stattdessen M\xC3\xBC" "nzen"};
inline constexpr Line kShopInfo{"New levels bring coins to buy Skylanders with",
                                "Neue Level bringen M\xC3\xBC" "nzen zum Kauf von Skylandern"};
// The switch run_seller, in a Soul Gem run with the shop on. The shop's own row in the menu stays.
inline constexpr Line kSeller{"Seller in the hub", "H\xC3\xA4" "ndler im Hub"};
inline constexpr Line kSellerInfo{"Talk to them there; the shop here stays open too",
                                  "Sprich dort mit ihm; der Shop hier bleibt auch offen"};
// The switch run_items_locked, in both kinds of run. The menu calls them "Magic items" / "Magische Objekte".
inline constexpr Line kItemsLocked{"Magic items locked at first", "Magische Objekte anfangs gesperrt"};
inline constexpr Line kItemsLockedInfo{"Traps and crystals too; each new level frees some",
                                       "Auch Fallen und Kristalle; neue Level bringen sie"};
inline constexpr Line kRedrawInfo{"At the start, three others to choose from",
                                  "Am Anfang drei andere zur Auswahl"};

// A Nuzlocke run: what falling means.
inline constexpr Line kFallHere{"Fallen only in this game", "Gefallen nur in diesem Spiel"};
inline constexpr Line kFallHereInfo{"Still there in the other five games", "In den anderen f\xC3\xBC" "nf Spielen noch da"};
inline constexpr Line kSecondChance{"One second chance", "Eine zweite Chance"};
inline constexpr Line kSecondChanceInfo{"The first one to fall stays, once per run",
                                        "Wer als Erster f\xC3\xA4" "llt, bleibt, einmal pro Durchlauf"};
inline constexpr Line kVersionsApart{"Versions on their own", "Versionen einzeln"};
inline constexpr Line kVersionsApartInfo{"Spyro falls, Legendary Spyro is still there",
                                         "F\xC3\xA4" "llt Spyro, ist der Legend\xC3\xA4" "re noch da"};
// What the game says then; %s: the Skylander.
inline constexpr Line kSaved{"%s fell and stays: that was the second chance.",
                             "%s ist gefallen und bleibt: Das war die zweite Chance."};
inline constexpr Line kFellHere{"%s fell and is out in this game.", "%s ist gefallen und in diesem Spiel weg."};
inline constexpr Line kLostHere{"Everyone fell in this game. The others are still there.\nStart again: Options > Game mode > New run.",
                                "In diesem Spiel sind alle gefallen, in den anderen nicht.\nNeu anfangen: Optionen > Spielmodus > "
                                "Neuer Durchlauf."};
inline constexpr Line kOutHere{"Only in this game, still there in the others.", "Nur in diesem Spiel, in den anderen noch da."};

}  // namespace skylanders::run_way_text
