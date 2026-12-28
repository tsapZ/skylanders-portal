#pragma once

// The page "Game mode" in words: its rows, groups and texts, and the messages of a run. The portal menu and the launcher both
// read them here, so a switch has the same name, place and explanation in both (the owner, 2026-12-26). Plain C++ without the
// menu, unit-tested (tests/run_way_text_test.cpp): what a text says can depend on the mode, the other switches, how the run
// stands and the game, and the functions below choose it.
//
// The words: a Skylander "joins" / "kommt dazu" and is "in the run" / "dabei"; items and locked cards are "unlocked" /
// "freigeschaltet"; the run's currency is Light Shards / Lichtsplitter (the run file and the log still call it coins).

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "portal/run_logic.h"
#include "portal/texts.h"

namespace skylanders::run_way_text {

struct Line {
  const char* english;
  const char* german;
  const char* In(bool in_german) const { return texts::Pick(in_german, english, german); }
};

// `line` with each "%s" replaced by the next of `values`.
std::string With(const Line& line, bool german, std::initializer_list<std::string> values);
// "Bash", "Bash and Zap", "Bash, Zap and Boomer".
std::string NameList(const std::vector<std::string>& names, bool german);

// --- the modes ---

inline constexpr Line kNormal{"Normal game", "Normales Spiel"};
inline constexpr Line kNormalInfo{"Every figure is there from the start", "Alle Figuren sind von Anfang an da"};
inline constexpr Line kChallenge{"Challenge", "Herausforderung"};
inline constexpr Line kChallengeInfo{"Every figure, but only a few per level", "Alle Figuren, aber nur ein paar pro Level"};
inline constexpr Line kChallengeRulesInfo{"Every figure, but with your own rules", "Alle Figuren, aber mit eigenen Regeln"};
inline constexpr Line kSoulGemRun{"Soul Gem run", "Seelenstein-Durchlauf"};
inline constexpr Line kSoulGemRunInfo{"Only the starters at first, you unlock the others",
                                      "Erst nur die Starter, andere schaltest du frei"};
inline constexpr Line kNuzlocke{"Nuzlocke", "Nuzlocke"};
inline constexpr Line kNuzlockeInfo{"Start with one. Out of health means gone", "Du startest mit einem. Wer ersch\xC3\xB6pft ist, ist weg"};
const Line& ModeName(portal::run::Mode mode);
// What the mode is. `values`: a Challenge by what its rules are.
const Line& ModeText(portal::run::Mode mode, const portal::run::ModeValues& values);

// --- how a run stands ---

struct RunNumbers {
  bool begun = false;
  bool goes = false;         // logic::RunGoes: its rules are fixed
  bool lost = false;         // everyone fell
  bool lost_here = false;    // with `lost`: in this game only
  bool first_taken = false;  // a Nuzlocke run: somebody has a first Skylander, so the elements aren't drawn again
  bool chance_used = false;  // run_second_chance
  size_t in_run = 0, fallen = 0, levels = 0;
  uint32_t shards = 0;
  uint32_t shop_in = 0;      // new levels until the shop is there again; 0: it is, or it is off
};
// `run` as `game` sees it (ViewOf); `game` empty: not known, as in the launcher. `values`: whether and when there is a shop.
RunNumbers NumbersOf(const portal::run::RunState& run, std::string_view game, const portal::run::ModeValues& values);

// What the page is for. kOpen: everything can be changed, the run (if there is one) begins with the first progress. kFixed: the
// run goes, its rules are only to be looked at. kSetup: the rules of a new run before it starts; the old one is still there.
enum class Stage { kOpen, kFixed, kSetup };

// Everything a text on the page can depend on.
struct PageState {
  portal::run::ModeValues values;  // what the page says now
  RunNumbers run;                  // of the page's mode
  std::string game;                // as the run's functions name it, "Spyro's Adventure"; empty in the launcher
  Stage stage = Stage::kOpen;
};

// "5 levels finished"
std::string LevelsText(size_t levels, bool german);
// "18 in the run, 27 levels finished"; "4 in the run, 2 fallen" in a Nuzlocke run; empty before the run has begun.
std::string NumbersText(const PageState& state, bool german);
// What is wrong with the mode as it is set, or with its run: it is over, or nothing brings anybody any more. Null: nothing.
const Line* ModeHint(const PageState& state);

// --- the page's rows ---

// The first page, then each group, in the page's order.
enum class PageRow {
  kMode, kOpenShop, kNewSkylanders, kShardsAndShop, kLockedAtFirst, kWhenOneFalls, kExtraRules, kRunCode, kNewRun,
  kWay, kGemRandom, kGemFinish, kLevelRandom, kPick, kStarsMore, kRedraw,  // New Skylanders
  kShop, kShopEvery, kStarShards, kShopMissed, kSeller,                     // Light Shards and shop
  kItemsLocked, kPacks,                            // Locked at first
  kFallHere, kSecondChance, kVersionsApart,        // When one falls
  kTeamSize, kNoHealing, kGatesOpen,               // Extra rules
  kRules,                                          // all of them in one list, while a run goes (the games' page)
  kStartRun,                                       // the new run begins
};
// What A does there: the next mode, open a group, turn a switch, the next of several values, open something else.
enum class RowKind { kMode, kGroup, kSwitch, kSteps, kOpen };
RowKind KindOf(PageRow row);
// The setting of a switch or a row with values (portal/run_logic.h kModeSettings); empty for the others.
std::string_view SettingOf(PageRow row);

// What isn't in every version yet.
struct Offers {
  bool gem_random = true;
  bool seller = false;
  bool no_healing = false;
  bool stars = false;  // the game tells the stars of a level
  bool gates = false;  // the game can open its elemental gates for everyone
};
// The rows of the first page. A group that has only one row here is no group: that row stands in its place. While a run goes
// the page is short: the mode, the shop, the rules behind one row, the code and a new run. For a new run: its rules and Start.
std::vector<PageRow> FirstPage(const portal::run::ModeValues& values, const Offers& offers, Stage stage = Stage::kOpen);
// The rows of `group`; empty for a row that is none.
std::vector<PageRow> GroupRows(PageRow group, const portal::run::ModeValues& values, const Offers& offers);

std::string RowLabel(PageRow row, const portal::run::ModeValues& values, bool german);
// What stands on the right: a switch's "On", a row's value, a group in short; empty for a row without any.
std::string RowValue(PageRow row, const portal::run::ModeValues& values, bool german);
// What the row does, for the place under the list. The mode's can have two lines.
std::string RowInfo(PageRow row, const PageState& state, bool german);
// The row's setting is a rule of the run that goes: A does nothing there.
bool RowFixed(PageRow row, const PageState& state);
// The switch does nothing with the others as they are.
bool RowIdle(PageRow row, const PageState& state);
// The rules of `values` in words, a line each, for a code from a friend.
std::string RulesText(const portal::run::ModeValues& values, bool german);

// What A does on the row of the mode and on one with values.
inline constexpr Line kNextMode{"Next mode", "N\xC3\xA4" "chster Modus"};
inline constexpr Line kChange{"Change", "\xC3\x84ndern"};
// Under the list of the games' page; the launcher's counts at once, but not in a game that runs.
inline constexpr Line kCountsOnClose{"Counts when you close this page, for all players and all six games.",
                                     "Gilt, sobald du die Seite schlie\xC3\x9Ft, f\xC3\xBCr alle Spieler und alle sechs Spiele."};
// In its place under the rules of a run that goes, and under those of a new run.
inline constexpr Line kFixed{"Fixed until you start a new run.", "Steht fest, bis du einen neuen Durchlauf beginnst."};
inline constexpr Line kCountsOnStart{"Counts once you choose Start, for all players and all six games.",
                                     "Gilt, sobald du Start w\xC3\xA4hlst, f\xC3\xBCr alle Spieler und alle sechs Spiele."};
inline constexpr Line kCountsInGame{"The running game takes this over when you open its portal menu.",
                                    "Das laufende Spiel \xC3\xBC" "bernimmt das, sobald du sein Portal-Men\xC3\xBC \xC3\xB6" "ffnest."};
// The row of the options that opens the page: "Now on: Soul Gem run".
inline constexpr Line kNowOn{"Now on: %s", "An ist: %s"};

inline constexpr Line kLevels{"Finished levels", "Geschaffte Level"};
inline constexpr Line kGems{"Soul Gems", "Seelensteine"};

// --- a new run ---

inline constexpr Line kNewRun{"New run", "Neuer Durchlauf"};
// What is lost and what isn't; where Soul Gems bring somebody also that the ones a save has don't come again.
std::string NewRunText(const PageState& state, bool german);

// --- the run's code (portal/run_code.h) ---

inline constexpr Line kCodeTitle{"Share the rules as a code", "Regeln als Code teilen"};
inline constexpr Line kCodeInfo{"Whoever pastes this code plays by the same rules. Your run and your figures are not in it.",
                                "Wer diesen Code einf\xC3\xBCgt, spielt mit denselben Regeln. Dein Durchlauf und deine Figuren stecken "
                                "nicht darin."};
inline constexpr Line kCodeNormal{"The normal game has no rules to share. If you copied a friend's code, paste it here.",
                                  "Das normale Spiel hat keine Regeln zum Teilen. Hast du einen Code von einem Freund kopiert, f\xC3\xBCge "
                                  "ihn hier ein."};
inline constexpr Line kCodeCopy{"Copy the code", "Code kopieren"};
inline constexpr Line kCodePaste{"Paste a code", "Code einf\xC3\xBCgen"};
inline constexpr Line kCodeCopied{"Copied. Paste it on Discord, for example.", "Kopiert. F\xC3\xBCg ihn zum Beispiel bei Discord ein."};
inline constexpr Line kCodeNone{"There is no valid code on the clipboard. Copy the whole code again.",
                                "In der Zwischenablage ist kein g\xC3\xBCltiger Code. Kopiere ihn noch einmal ganz."};
inline constexpr Line kCodeNewer{"This code has rules this version doesn't know yet. Get the update first.",
                                 "Dieser Code hat Regeln, die diese Version noch nicht kennt. Hol dir zuerst das Update."};
inline constexpr Line kCodeSameLuck{"The same luck as your friend", "Gleiches Gl\xC3\xBC" "ck wie bei deinem Freund"};
inline constexpr Line kCodeHasLuck{"Your run's luck is in it too: whoever plays as you do gets the same Skylanders and the same shop.",
                                   "Auch das Gl\xC3\xBC" "ck deines Durchlaufs steckt darin: Wer genauso spielt wie du, bekommt dieselben "
                                   "Skylander und denselben Shop."};
inline constexpr Line kCodeYes{"Yes, play with it", "Ja, damit spielen"};
inline constexpr Line kCodeWait{"Close the game first, then you can start with it.",
                                "Beende zuerst das Spiel, dann kannst du damit anfangen."};
// What happens with "Yes"; `begun`: there is a run of that mode under way.
const Line& CodeQuestion(portal::run::Mode mode, bool begun);

// --- messages; %s: a Skylander, or a number ---

// Another mode was chosen while a run is under way.
inline constexpr Line kRunWaits{"Your run waits. Choose its mode again to go on.",
                                "Dein Durchlauf wartet. W\xC3\xA4hl den Modus wieder, dann geht er weiter."};
// A Soul Gem run begins: who is there and what brings the others.
std::string StartText(const PageState& state, bool german);
// A level brought nothing but Light Shards.
// `shop_open`: the shop isn't always there, and is now.
std::string LevelShardsText(uint32_t brought, uint32_t now, bool shop_open, bool german);
// The new stars a save brought: how many, what they gave (`brought` Light Shards, `now` in all) and who came back. "" when they
// brought nothing.
std::string NewStarsText(uint32_t stars, uint32_t brought, uint32_t now, const std::vector<std::string>& back, bool german);
// The shop's page while it isn't there; `levels`: ShopOpensIn, above 0.
std::string ShopClosedText(uint32_t levels, bool german);
// "You have 75 Light Shards."
std::string ShardsText(uint32_t shards, bool german);
// "75 Light Shards"
std::string ShardsWord(uint32_t shards, bool german);
inline constexpr Line kNobodyChosen{"Nobody joins this time.", "Diesmal kommt niemand dazu."};
inline constexpr Line kShopOpenNow{"The shop is open now.", "Der Shop hat jetzt offen."};
// "You have 75 Light Shards left."
std::string ShardsLeftText(uint32_t shards, bool german);
// "Not enough Light Shards: 25 more needed."
std::string ShardsMissingText(uint32_t missing, bool german);
// What the run's seller says about a Skylander in the game's own shop: "Magic Skylander. Joins your run for 100 Light Shards."
// `element` in the language of the menus.
std::string WareText(std::string_view element, uint32_t price, bool german);
inline constexpr Line kTooFewShards{"Not enough Light Shards.", "Zu wenig Lichtsplitter."};
inline constexpr Line kShopBeforeFirst{"The shop opens after your first finished level.",
                                       "Der Shop \xC3\xB6" "ffnet nach deinem ersten geschafften Level."};
inline constexpr Line kPacksInfo{"Three elements, one Skylander in each. You start with this one alone.",
                                 "Drei Elemente, in jedem steckt ein Skylander. Mit ihm allein f\xC3\xA4ngst du an."};
inline constexpr Line kDrawAgain{"Draw again (%s left)", "Neu ziehen (noch %s)"};
inline constexpr Line kLater{"Later", "Sp\xC3\xA4ter"};

// A card with a padlock: what can bring that Skylander in this game.
struct LockedWays {
  std::string_view game;
  bool gem = false;         // has a Soul Gem in this game
  bool random_gem = false;  // GemsAreRandom
  bool levels = false;      // finished levels can bring them
  bool shop = false;
};
std::string LockedText(std::string_view name, const LockedWays& ways, bool german);
// Why an adventure pack is locked and what opens it; `levels`: how many new ones (PackOpensIn).
std::string PackLockedText(const std::string& name, portal::run::PackWay way, uint32_t levels, bool german);
// Said once a pack was bought.
inline constexpr Line kPackOpen{"%s is open now.", "%s ist jetzt offen."};
inline constexpr Line kNotInRun{"%s isn't in your run yet.", "%s ist in deinem Durchlauf noch nicht dabei."};
// The same before anybody has a first Skylander: with a real portal the menu doesn't open by itself.
inline constexpr Line kChooseFirst{"Choose your first Skylander in the portal menu, then put it on the portal.",
                                   "Such dir erst im Portal-Men\xC3\xBC deinen ersten Skylander aus, dann stell ihn aufs Portal."};
// Nobody of a Nuzlocke run can play in this game.
inline constexpr Line kNobodyHere{"Nobody in your run can play here. Go on in a later game or start a new run.",
                                  "Aus deinem Durchlauf kann hier niemand spielen. Spiel in einem sp\xC3\xA4teren Teil weiter oder fang "
                                  "neu an."};
// With the message that a team is full or a Skylander is out of health, when nobody else could go on.
inline constexpr Line kStartAgain{"All out of health? Start the level again.", "Alle ersch\xC3\xB6pft? Starte das Level neu."};

// A Nuzlocke run: somebody fell.
inline constexpr Line kSaved{"%s fell and stays: second chance used. Rest until this level starts again or the next one.",
                             "%s ist gefallen und bleibt: Zweite Chance verbraucht. Pause, bis dieses Level neu startet oder das "
                             "n\xC3\xA4" "chste beginnt."};
inline constexpr Line kFellHere{"%s fell and is out in this game.", "%s ist gefallen und in diesem Spiel weg."};
inline constexpr Line kNobodyLeft{"Nobody is left. Get someone in the portal menu: your choice or the shop is waiting.",
                                  "Niemand ist mehr da. Hol dir jemanden im Portal-Men\xC3\xBC: Deine Auswahl oder der Shop wartet."};
inline constexpr Line kLostHere{"Everyone fell in this game. The others are still there.\nStart again: Options > Game mode > New run.",
                                "In diesem Spiel sind alle gefallen, in den anderen nicht.\nNeu anfangen: Optionen > Spielmodus > "
                                "Neuer Durchlauf."};
inline constexpr Line kOutHere{"Only in this game, still there in the others.", "Nur in diesem Spiel, in den anderen noch da."};

}  // namespace skylanders::run_way_text
