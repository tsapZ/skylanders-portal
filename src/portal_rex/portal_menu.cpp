#include "portal_rex/portal_menu.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <tuple>
#include <utility>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <future>
#include <atomic>
#include <unordered_map>
#include <unordered_set>
#include <map>
#include <set>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>
#include <rex/cvar.h>
#include <rex/graphics/video_mode_util.h>
#include <rex/input/device.h>
#include <rex/input/input.h>
#include <rex/logging.h>
#ifndef _WIN32
#include <SDL3/SDL.h>
#endif
#include <rex/system/frame_gate.h>
#include <rex/system/system_link.h>
#include <rex/ui/flags.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/windowed_app_context.h>

#include "portal/data_folder.h"
#include "portal/enlarge_picture.h"
#include "portal/figure_catalog.h"
#include "portal/figure_file.h"
#include "portal/figure_info.h"
#include "portal/figure_stats.h"
#include "portal/figure_wish.h"
#include "portal/guest_library.h"
#include "portal/guest_marks.h"
#include "portal/hybrid/real_portal_bridge.h"
#include "portal/imaginator_picture.h"
#include "portal/late_news.h"
#include "portal/menu_favourites.h"
#include "portal/older_hint.h"
#include "portal/own_beside_toy.h"
#include "portal/software/software_portal.h"
#include "portal/swap_wheel.h"
#include "portal/toast_text.h"
#include "portal/trap_villain.h"
#include "dev/input_script.h"
#include "dev/where.h"
#include "portal_rex/dev_overlay.h"
#include "portal_rex/discord_presence.h"
#include "portal_rex/achievements_ui.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/menu_parts.h"
#include "portal_rex/last_seconds.h"
#include "portal_rex/picture_check.h"
#include "portal_rex/player_menu.h"
#include "portal_rex/element_shape.h"
#include "portal_rex/figure_wish_look.h"
#include "portal_rex/portal_look.h"
#include "portal/network_pad_block.h"
#include "portal/picture_shape.h"
#include "portal/run_logic.h"
#include "portal/run_code.h"
#include "portal/run_way_text.h"
#include "portal/save_wait.h"
#include "portal/shared_files.h"
#include "portal/texts.h"
#include "portal_rex/network_figures.h"
#include "portal_rex/network_pad.h"
#include "portal_rex/portal_menu_input.h"
#include "portal_rex/quiet_mouse.h"
#include "portal_rex/portal_rex.h"
#include "portal_rex/png_file.h"
#include "portal_rex/closing.h"
#include "portal_rex/no_healing.h"
#include "portal_rex/run_rules.h"
#include "portal_rex/run_shop.h"
#include "portal_rex/save_net.h"
#include "portal_rex/settings_file.h"
#include "portal_rex/shared_progress_play.h"
#include "portal_rex/soul_gems.h"

REXCVAR_DECLARE(std::string, portal_figure);       // portal_rex.cpp
REXCVAR_DECLARE(bool, present_use_actual_aspect);  // the presenter in the SDK

REXCVAR_DEFINE_STRING(export_pictures, "", "Launcher",
                      "Write the figure, hat and achievement pictures to this folder and quit; for the "
                      "Core of Light launcher, right after a disc is set up");
REXCVAR_DEFINE_STRING(portal_menu_games, "", "Portal",
                      "Games whose Skylanders the portal menu offers, separated by ';' (empty: "
                      "all games)");
REXCVAR_DEFINE_BOOL(portal_menu_auto_open, true, "Portal",
                    "Open the portal menu by itself when the game asks a player for a Skylander");
REXCVAR_DEFINE_STRING(portal_menu_hidden_games, "", "Portal",
                      "Games of portal_menu_games the portal menu hides, separated by ';' (set "
                      "with Start in the menu)");
REXCVAR_DEFINE_BOOL(portal_menu_owned_only, false, "Portal",
                    "The portal menu lists only figures that have a figure file");
REXCVAR_DEFINE_BOOL(portal_figure_wishes, false, "Portal",
                    "With a real portal, players 2 to 4 ask for one of your real figures in the portal menu instead of putting on "
                    "its copy: everybody sees who would like which one, and it goes to that player when you put it on");
REXCVAR_DEFINE_BOOL(portal_menu_owned_first, false, "Portal",
                    "Within a column of the portal menu the Skylanders with a figure file come before the others. Off: always "
                    "the same order, the game's own kind (Giants, Swappers ...), its new Skylanders, the returning ones, the Minis");
REXCVAR_DEFINE_BOOL(portal_menu_ask_version, true, "Portal",
                    "A Skylander with several versions: the portal menu asks which one goes on. Off: its card shows one version, "
                    "Y (P or a right click) changes it to the next one, and A puts on the one shown. The card keeps the version; "
                    "before the first change it is the highest series there is a figure file for");
REXCVAR_DEFINE_BOOL(portal_menu_later_versions, false, "Portal",
                    "The portal menu also shows the tabs of later games that have figures of the "
                    "characters this game knows (Series 2 Spyro in Spyro's Adventure; the game plays "
                    "them as its own). A card then counts only the open tab's versions. Off: a card has "
                    "the versions up to this game, and a later one only with a figure file for it");
REXCVAR_DEFINE_BOOL(portal_menu_take_off, false, "Portal",
                    "Opening the portal menu during play takes the player's Skylander off the portal, and the game "
                    "shows its own portal screen; B puts it back. Off: the Skylander stays on and the game pauses. Not "
                    "for Giants: it writes the gold to the toy only at area changes, so the gold collected since is lost");
REXCVAR_DEFINE_BOOL(portal_menu_still_picture, true, "Portal",
                    "While the portal menu is open the game stands still behind it. Off: the menu presses Start, and the "
                    "game's own pause menu is behind it");
REXCVAR_DEFINE_BOOL(portal_menu_classic, false, "Portal",
                    "The portal menu's earlier look: framed cards with names, one element at a time. Off: a column per element "
                    "and the chosen Skylander in a stone portal");
REXCVAR_DEFINE_BOOL(portal_menu_animations, true, "Portal",
                    "The moving light of the portal in the portal menu, and the Skylander growing in. Off: everything stands "
                    "still");
REXCVAR_DEFINE_BOOL(portal_menu_card_last_played, false, "Portal",
                    "A Skylander with several versions stands in the portal menu as the one played last. Off: as the normal "
                    "one (Spyro, not Dark Spyro), if you have it");
REXCVAR_DEFINE_STRING(portal_swap_row, "", "Portal",
                      "Three Skylanders to swap to, small above the health bar: empty (never), \"swap\" (a few seconds after "
                      "a swap) or \"always\"");
REXCVAR_DEFINE_STRING(portal_swap_row_from, "recent", "Portal",
                      "Which ones portal_swap_row shows: \"recent\" (the last played) or \"pinned\" (the player's pins, R3 "
                      "under Recent in the portal menu)");
REXCVAR_DEFINE_STRING(portal_menu_leave_button, "b", "Portal",
                      "The button of the game's portal screen that lets a second player leave "
                      "(\"b\" in Giants and Swap Force, \"rs\" in Spyro's Adventure); the menu's "
                      "\"Leave the game\" presses it");
REXCVAR_DEFINE_BOOL(portal_menu_nintendo, false, "Portal",
                    "List Bowser, Donkey Kong and their vehicles too (their toys work only on "
                    "Nintendo's consoles; the Xbox 360 discs don't have them)");
REXCVAR_DEFINE_STRING(portal_menu_hidden_categories, "", "Portal",
                      "Figure kinds the game can't read, left out of the portal menu, separated "
                      "by ';' (catalog categories, e.g. \"Sidekicks\" in Spyro's Adventure)");
REXCVAR_DEFINE_INT32(portal_menu_open_delay_ms, 2500, "Portal",
                     "After the open button lifts the figure, the menu waits for the game's own "
                     "portal screen to come up, at most this long")
    .range(0, 10000);

namespace skylanders {
static void ForgetLateNews();  // below, with what a run is told
namespace {

using namespace menu_draw;
using portal::Element;
using portal::SkylanderInfo;
using portal::SwapperHalf;
using rex::input::DeviceId;
using Clock = std::chrono::steady_clock;

// --- Text -------------------------------------------------------------------------------------
//
// The game's own words where it has them (#52), from its text files (loosefiles.pak
// data\systemdata_en.mua / _de.mua, permanent_xenon.pak strings\xenonplatformstrings_*.igx):
// "PORTAL OF POWER" / "MAGISCHES PORTAL", "Player %d" / "Spieler %d", "Magic Item(s)" /
// "Magische(s) Objekt(e)", "Sidekick" / "Mini-Skylander", "Upgrades" / "Verbesserungen", the
// element names (_elementNames: "Undead Skylanders" / "Gespenster-Skylander"). The game has no
// word for the menu's own ideas ("Recent", "Summon").

enum class Text {
  kTitle,
  kPlayer,
  kRecent,
  kAllTab,
  kFavourites,
  kFavourite,
  kUnfavourite,
  kPlace,
  kBack,
  kElement,
  kGame,
  kDetails,
  kTop,
  kBottom,
  kNewFigure,
  kUsbActive,
  kUsbNotFound,
  kNoPortal,
  kNothingRecent,
  kChooseVersion,
  kVersions,
  kNickname,
  kFile,
  kItems,
  kBuildSwapper,
  kHalf,
  kTaken,
  kOnPortal,
  kTakeOff,
  kCategory,
  kTakeOffItem,
  kOptions,
  kLeave,
  kLeaveInfo,
  kShowGames,
  kOwnedOnly,
  kOwnedFirst,
  kAskVersion,
  kClassicLook,
  kAdventurePacks,
  kBattlePacks,
  kOn,
  kOff,
  kToggle,
  kClose,
  kNothingOwned,
  kItemTakenOff,
  kExtraWaits,
  kXpToNext,
  kXpTop,
  kPlayTime,
  kHours,
  kMinutes,
  kHeroPoints,
  kUpgrades,
  kNoPath,
  kPath,
  kHat,
  kHatNumber,
  kLastPlayed,
  kPlayedOn,
  kBringAlong,
  kXp,
  kStartingAttacks,
  kBasicUpgrades,
  kSoulGemUpgrade,
  kBought,
  kPrice,
  kNoUpgrades,
  kTopLevelShort,
  kNoProgress,
  kSidekickInfo,
  kItemInfo,
  kItemDuration,
  kCheckTitleSkylanders,
  kCheckTitleItems,
  kCheckTitleMagicItems,
  kCheckTitleSidekicks,
  kCheckTitleOther,
  kCheckHint,
  kCheckSidekicks,
  kCheckItems,
  kCheckSkylanders,
  kCheckPlayerSkylander,
  kCheckStraySkylander,
  kCheckItem,
  kCheckSidekick,
  kCheckTooMany,
  kCheckOff,
  kCheckStays,
  kCheckContinue,
  kCheckToggle,
  kCheckRealPortal,
  kOnRealPortal,
  kRealSidekick,
  kRealItem,
  kRealStays,
  kRealSkylander,
  kRealOtherHalf,
  kPillRealPortal,
  kRealToy,
  kAdventurePack,
  kAdventurePackInfo,
  kCheckTitleToys,
  kCheckToys,
  kChangeHalves,
  kVariant,
  kTrapsTab,
  kVehiclesTab,
  kSkylandersTab,
  kCrystalsTab,
  kTerrain,
  kOverviewTitle,
  kOverviewHint,
  kOverviewEmpty,
  kOverviewTook,
  kTrap,
  kVehicle,
  kTired,
  kTrapEmpty,
  kTrapHolds,
  kWantedBack,
  kWantedBackAny,
  kPutBack,
  kBackups,
  kNoBackups,
  kRestore,
  kRestoreAsk,
  kRestoreInfo,
  kYes,
  kNo,
  kChoose,
  kRestoreOnPortal,
  kRestored,
  kRestoreFailed,
  kNoProgressShort,
  kQuickSwapTo,
  kQuickSwapNone,
  kImaginatorsToysHint,
  kPinRecent,
  kUnpinRecent,
  kRemoveRecent,
  kLocked,
  kSoulGemFound,
  kNewRunAsk,
  kNewRunDone,
  kTiredStays,
  kLevelFreed,
  kVillainYourTrap,
  kVillainNewTrap,
  kChooseTrap,
  kGuestFigures,
  kFriendFigures,
  kFriendNote,
  kGuestNoData,
  kGuestNone,
  kGameMode,
  kRunShopOpen,
  kRunOffer,
  kRunNobody,
  kRunJoined,
  kRunShopEmpty,
  kRunChooseSoon,
  kRunOnlyGems,
  kSidekicksTab,
  kPacksTitle,
  kOpenPack,
  kPlayOn,
  kFell,
  kFallen,
  kFallenInfo,
  kFallenIn,
  kFallenInAt,
  kRunLost,
  kNewNuzlockeDone,
  kFigureWishes,
  kAskFor,
  kAskNoMore,
  kWouldLike,
  kOtherAsks,
  kNoRealToys,
  kNeverReal,
  kModeNotSaved,
  kModeChanged,
  kHoldToClose,
  kRestoredOwn,
  kRestoredOwnLater,
  kShareAgain,
  kSharesAgain,
  kBeforeSharing,
  kRestoredNotKept,
  kShareNotWritten,
  kForAll,
  kForAllAsk,
  kForAllInfo,
  kForAllDone,
  kNextVersion,
  kNextVersionKey,
  kVersionOf,
  kAskVersionInfo,
  kOlderTitle,
  kOlderInfo,
  kOlderTurnOn,
  kOlderLeave,
  kOlderNever,
  kChestNeedsUpdate,
  kCount,
};

constexpr const char* kEnglish[] = {
    "PORTAL OF POWER",
    "Player %u",
    "Recent",
    "All",
    "Favourites",
    "Favourite",
    "Unfavourite",
    "Summon",
    "Back",
    "Element",
    "Game",
    "Details",
    "Top",
    "Bottom",
    "New figure, created when summoned",
    "The real USB portal is active. Put your figures on it.",
    "No real portal found. Plug it in; the game keeps looking for it.",
    "No portal is active (Portal on \"None\").",
    "Nothing summoned yet. Choose a game with LT / RT.",
    "Which version?",
    "versions",
    "Nickname",
    "File",
    "Magic Items",
    "Build your Swapper",
    "Top / Bottom",
    "Taken \xC2\xB7 P%u",
    "On the portal",
    "Recall",
    "Category",
    "Recall item",
    "Options",
    "Leave the game",
    "Player %u recalls their Skylander and leaves the game",
    "Show games",
    "Show only my figures",
    "My figures first",
    "Ask which version",
    "Classic menus",
    "Adventure Packs",
    "Battle Packs",
    "On",
    "Off",
    "Toggle",
    "Close",
    "No figures of your own here. Start: options",
    "Magic item recalled",
    "It goes on with your Skylander. Now choose the Skylander.",
    "Level %u \xC2\xB7 %u XP \xC2\xB7 %u more to level %u",
    "Level %u \xC2\xB7 %u XP \xC2\xB7 top level",
    "Play time",
    "%u h %02u min",
    "%u min",
    "Hero points",
    "Upgrades",
    "no path chosen yet",
    "path %d",
    "Hat",
    "hat no. %u",
    "Last played",
    "on",
    "Bring along",
    "XP",
    "Starting attacks",
    "Upgrades",
    "Soul Gem",
    "Bought",
    "Price: %u gold",
    "No upgrades bought yet",
    "MAX",
    "No progress saved yet: the game writes it to the figure once you have played with it.",
    "A sidekick goes on the portal next to the Skylanders and tags along. The game takes one "
    "at a time: a new one replaces the one there. It earns no experience and saves nothing on "
    "the figure.",
    "A magic item takes effect as soon as it goes on the portal.",
    "Lasts %d seconds",
    "Too many Skylanders on the portal",
    "Too many magic items or sidekicks on the portal",
    "Too many magic items on the portal",
    "Too many sidekicks on the portal",
    "The game has a problem with the figures on the portal",
    "Choose what to take off, then Continue. This is on the portal:",
    "%u sidekicks: the game takes only one.",
    "%u magic items: the game takes only one.",
    "%u Skylanders: one per player.",
    "Player %u's Skylander",
    "Skylander without a player",
    "Magic item",
    "Sidekick",
    "Too many",
    "Off",
    "Stays",
    "Continue",
    "Off / stays",
    "on the real portal",
    "This figure is on the real portal.",
    "A sidekick is on the real portal: lift it off there first.",
    "A magic item is on the real portal: lift it off there first.",
    "This figure stands on the real portal: lift it off there to take it off.",
    "%s is on the real portal: lift it off there first.",
    "%s stays on the real portal: only %s goes on next to it.",
    "Real portal",
    "real toy",
    "Adventure pack",
    "Opens a level of its own when it comes onto the portal.",
    "Too many toys on the portal",
    "%u toys: the game takes only one.",
    "Change top / bottom",
    "Version",
    "Traps",
    "Vehicles",
    "Skylanders",
    "Crystals",
    "Terrain",
    "On the portal",
    "Recall figures one by one without the portal menu: your Skylander stays where it is.",
    "Nothing is on the portal.",
    "%s recalled",
    "Trap",
    "Vehicle",
    "Needs a break",
    "Empty",
    "Holds %s",
    "The game wants %s back on the portal first: it is in the middle of something with that "
    "Skylander (a shop, a dialogue). Swap after that.",
    "The game wants the Skylander you just recalled back on the portal first: it is in the middle "
    "of something with it (a shop, a dialogue). Swap after that.",
    "Put back",
    "Backups",
    "No backups of this figure yet: the first one is made when the game first saves it.",
    "Restore",
    "Restore this backup?",
    "The figure gets back what it held then. What it holds now is backed up first, so this can "
    "be undone.",
    "Yes",
    "No",
    "Choose",
    "%s is on the portal: recall it first.",
    "Restored the backup from %s",
    "The backup could not be restored.",
    "No progress saved",
    "Quick swap: %s",
    "No other Skylander played yet",
    "Senseis, creation crystals and Imaginators' other toys are protected, so the menu can't make them. They show up here "
    "once there's a file of the real toy in the figures folder, for "
    "example read from a real portal (Portal on \"Automatic\").",
    "Pin",
    "Unpin",
    "Remove",
    "SOUL GEM",
    "Soul Gem found: %s joins the run!",
    "Start a new run?",
    "New run: only the starters are unlocked.",
    "%s is out of health: back in the next level.",
    "Level finished, new in the run: %s",
    "Villain in your trap",
    "Villain in a new trap",
    "Which trap?",
    "Your figures",
    "Your friend's figures",
    "These belong to your friend. What you earn stays on them.",
    "No level and gold from your PC (yet)",
    "None of your own figures can play here.",
    "Game mode",
    "Shop",
    "Who joins your run?",
    "Nobody",
    "%s joins your run.",
    "Sold out until the next new level.",
    "Level finished: choose a Skylander in the portal menu.",
    "Level finished. Now only Soul Gems bring new Skylanders.",
    "Sidekicks",
    "Your first Skylander",
    "Open",
    "Play",
    "%s fell and is out of the run.",
    "Fallen",
    "Gone until you start a new run.",
    "In %s. Gone for this run.",
    "In %s, at level %u. Gone for this run.",
    "Everyone fell: the run is over.\nStart again: Options > Game mode > New run.",
    "New run: choose your first Skylander.",
    "Players 2 to 4 ask for real figures",
    "Ask for it",
    "Don't ask any more",
    "Player %u would like %s",
    "Another player already asks for %s",
    "No Skylander has been on the real portal yet. Put each one on once, then it shows here.",
    "%s has never been on the real portal",
    "The game mode couldn't be saved.",
    "The game mode has since changed. Nothing was deleted.",
    "Hold to close",
    "Restored the backup from %s. The figure keeps it for itself (see Backups).",
    "Restored the backup from %s. If you turn Shared progress on again, the figure keeps it for itself (see Backups).",
    "Share progress again",
    "This figure shares its progress again, from the next time you put it on.",
    "(before sharing)",
    "Restored the backup from %s, but the figure gets the shared progress again: shared_progress.txt in the figures "
    "folder could not be written.",
    "That didn't work: shared_progress.txt in the figures folder could not be written.",
    "Use this progress for all versions",
    "Use this progress for all?",
    "Every version of this Skylander gets exactly this level, gold and upgrades the next time you put it on, even if it "
    "has more now. Each is backed up first. Versions restored from a backup keep theirs.",
    "All versions get this figure's progress, from the next time you put them on.",
    "Next version",
    "P / right click",
    "Version %u of %u",
    "Off: the card shows one version, \"Next version\" changes it",
    "Older Skylanders are weaker here",
    "In Imaginators, Skylanders from the earlier games deal 0.65 times the damage and take 1.5 times as much, as on the "
    "console.\n\nA switch takes that off: \"Older Skylanders at full strength\", also in the settings (F4) under Extras.",
    "Turn the switch on",
    "Leave it as it is",
    "Leave it, and don't show this again",
    "This chest needs the title update 1.1.0.",
};
constexpr const char* kGerman[] = {
    "MAGISCHES PORTAL",
    "Spieler %u",
    "Zuletzt",
    "Alle",
    "Favoriten",
    "Favorit",
    "Kein Favorit",
    "Beschw\xC3\xB6ren",
    "Zur\xC3\xBC"
    "ck",
    "Element",
    "Spiel",
    "Details",
    "Oben",
    "Unten",
    "Neue Figur, wird beim Beschw\xC3\xB6ren angelegt",
    "Das echte USB-Portal ist aktiv. Stell deine Figuren direkt aufs Portal.",
    "Kein echtes Portal gefunden. Steck es an; das Spiel sucht weiter danach.",
    "Kein Portal aktiv (Portal auf \xE2\x80\x9EKeins\xE2\x80\x9C).",
    "Noch nichts beschworen. W\xC3\xA4hle mit LT / RT ein Spiel.",
    "Welche Version?",
    "Versionen",
    "Spitzname",
    "Datei",
    "Magische Objekte",
    "Swap Force-Skylander bauen",
    "Oben / Unten",
    "Belegt \xC2\xB7 SP%u",
    "Auf dem Portal",
    "Zur\xC3\xBC" "ckrufen",
    "Kategorie",
    "Objekt zur\xC3\xBC" "ckrufen",
    "Optionen",
    "Spiel verlassen",
    "Spieler %u ruft den Skylander zur\xC3\xBC" "ck und verl\xC3\xA4sst das Spiel",
    "Spiele anzeigen",
    "Nur meine Figuren zeigen",
    "Meine Figuren zuerst",
    "Nach der Version fragen",
    "Klassische Men\xC3\xBCs",
    "Abenteuer-Pakete",
    "Battle Packs",
    "An",
    "Aus",
    "Umschalten",
    "Schlie\xC3\x9F"
    "en",
    "Hier gibt es keine eigenen Figuren. Start: Optionen",
    "Magisches Objekt zur\xC3\xBC" "ckgerufen",
    "Es kommt mit deinem Skylander aufs Portal. W\xC3\xA4hl jetzt den Skylander.",
    "Stufe %u \xC2\xB7 %u EP \xC2\xB7 noch %u bis Stufe %u",
    "Stufe %u \xC2\xB7 %u EP \xC2\xB7 h\xC3\xB6" "chste Stufe",
    "Spielzeit",
    "%u Std. %02u Min.",
    "%u Min.",
    "Heldenpunkte",
    "Verbesserungen",
    "noch kein Pfad",
    "Pfad %d",
    "Hut",
    "Hut Nr. %u",
    "Zuletzt gespielt",
    "auf",
    "Mitnehmen",
    "EP",
    "Grundangriffe",
    "Verbesserungen",
    "Seelenstein",
    "Gekauft",
    "Preis: %u Gold",
    "Noch keine Verbesserungen gekauft",
    "MAX",
    "Noch kein Spielstand: Das Spiel speichert ihn auf der Figur, sobald es mit ihr gespielt hat.",
    "Ein Mini-Skylander kommt neben die Skylander aufs Portal und l\xC3\xA4uft mit. Das Spiel nimmt "
    "immer nur einen: Ein neuer ersetzt den, der schon dort ist. Er sammelt keine Erfahrung "
    "und speichert nichts auf der Figur.",
    "Ein magisches Objekt wirkt, sobald es aufs Portal kommt.",
    "Wirkt %d Sekunden",
    "Zu viele Skylander auf dem Portal",
    "Zu viele magische Objekte oder Mini-Skylander auf dem Portal",
    "Zu viele magische Objekte auf dem Portal",
    "Zu viele Mini-Skylander auf dem Portal",
    "Das Spiel hat ein Problem mit den Figuren auf dem Portal",
    "W\xC3\xA4hle aus, was runter soll, dann Fortfahren. Das ist auf dem Portal:",
    "%u Mini-Skylander: Das Spiel nimmt nur einen.",
    "%u magische Objekte: Das Spiel nimmt nur eins.",
    "%u Skylander: einer pro Spieler.",
    "Skylander von Spieler %u",
    "Skylander ohne Spieler",
    "Magisches Objekt",
    "Mini-Skylander",
    "Zu viele",
    "Runter",
    "Bleibt",
    "Fortfahren",
    "Runter / bleibt",
    "auf dem echten Portal",
    "Diese Figur steht auf dem echten Portal.",
    "Ein Mini-Skylander steht auf dem echten Portal: Nimm ihn dort zuerst runter.",
    "Ein magisches Objekt steht auf dem echten Portal: Nimm es dort zuerst runter.",
    "Diese Figur steht auf dem echten Portal: Nimm sie dort runter, um sie wegzunehmen.",
    "%s steht auf dem echten Portal: Nimm die Figur dort zuerst runter.",
    "%s bleibt auf dem echten Portal: Nur %s kommt dazu.",
    "Echtes Portal",
    "echte Figur",
    "Abenteuer-Paket",
    "\xC3\x96"
    "ffnet ein eigenes Level, wenn es aufs Portal kommt.",
    "Zu viele Spielzeuge auf dem Portal",
    "%u Spielzeuge: Das Spiel nimmt nur eins.",
    "Oben / Unten tauschen",
    "Version",
    "Fallen",
    "Fahrzeuge",
    "Skylander",
    "Kristalle",
    "Gel\xC3\xA4nde",
    "Auf dem Portal",
    "Ruf einzelne Figuren zur\xC3\xBC" "ck, ohne das Portal-Men\xC3\xBC: Dein Skylander bleibt stehen.",
    "Auf dem Portal steht nichts.",
    "%s zur\xC3\xBC" "ckgerufen",
    "Falle",
    "Fahrzeug",
    "Braucht eine Pause",
    "Leer",
    "H\xC3\xA4lt %s gefangen",
    "Das Spiel will %s erst wieder auf dem Portal haben: Es ist mitten in etwas mit ihm (ein Laden, ein Gespr\xC3\xA4"
    "ch). Tausch danach.",
    "Das Spiel will den Skylander, den du gerade zur\xC3\xBC" "ckgerufen hast, erst wieder auf dem Portal haben: Es ist mitten "
    "in etwas mit ihm (Laden, Gespr\xC3\xA4"
    "ch). Tausch danach.",
    "Zur\xC3\xBC"
    "cklegen",
    "Sicherungen",
    "Noch keine Sicherungen dieser Figur: Die erste entsteht, wenn das Spiel sie zum ersten Mal "
    "speichert.",
    "Wiederherstellen",
    "Diese Sicherung wiederherstellen?",
    "Die Figur bekommt zur\xC3\xBC"
    "ck, was sie damals hatte. Was sie jetzt hat, wird vorher gesichert: Das l\xC3\xA4sst sich "
    "r\xC3\xBC"
    "ckg\xC3\xA4ngig machen.",
    "Ja",
    "Nein",
    "Ausw\xC3\xA4hlen",
    "%s steht auf dem Portal: Ruf die Figur zuerst zur\xC3\xBC" "ck.",
    "Sicherung vom %s wiederhergestellt",
    "Die Sicherung konnte nicht wiederhergestellt werden.",
    "Kein Spielstand",
    "Schnelltausch: %s",
    "Noch kein anderer Skylander gespielt",
    "Sensei, Kreationskristalle und die anderen Spielzeuge von Imaginators sind gesch\xC3\xBCtzt: Das Men\xC3\xBC kann sie "
    "nicht selbst machen. Sie erscheinen hier, sobald eine Datei des echten "
    "Spielzeugs im Figurenordner liegt, etwa von einem echten Portal gelesen (Portal auf "
    "\xE2\x80\x9E" "Automatisch\xE2\x80\x9C).",
    "Anpinnen",
    "L\xC3\xB6sen",
    "Entfernen",
    "SEELENSTEIN",
    "Seelenstein gefunden: %s ist jetzt dabei!",
    "Neuen Durchlauf starten?",
    "Neuer Durchlauf: Nur die Starter sind freigeschaltet.",
    "%s ist ersch\xC3\xB6pft: im n\xC3\xA4" "chsten Level wieder dabei.",
    "Level geschafft, neu im Durchlauf: %s",
    "Schurke in deiner Falle",
    "Schurke in neuer Falle",
    "Welche Falle?",
    "Deine Figuren",
    "Figuren deines Freundes",
    "Sie geh\xC3\xB6ren deinem Freund. Was du erspielst, bleibt auf ihnen.",
    "Noch keine Stufe und kein Gold von deinem PC",
    "Von deinen eigenen Figuren kann hier keine spielen.",
    "Spielmodus",
    "Shop",
    "Wer kommt in deinen Durchlauf?",
    "Niemand",
    "%s ist jetzt dabei.",
    "Ausverkauft bis zum n\xC3\xA4" "chsten neuen Level.",
    "Level geschafft: Such dir im Portal-Men\xC3\xBC einen Skylander aus.",
    "Level geschafft. Neue Skylander kommen jetzt nur noch durch Seelensteine.",
    "Mini-Skylander",
    "Dein erster Skylander",
    "\xC3\x96" "ffnen",
    "Spielen",
    "%s ist gefallen und nicht mehr im Durchlauf.",
    "Gefallen",
    "Weg, bis du einen neuen Durchlauf startest.",
    "In %s. F\xC3\xBCr diesen Durchlauf weg.",
    "In %s, auf Stufe %u. F\xC3\xBCr diesen Durchlauf weg.",
    "Alle sind gefallen, der Durchlauf ist vorbei.\nNeu anfangen: Optionen > Spielmodus > Neuer Durchlauf.",
    "Neuer Durchlauf: Such dir deinen ersten Skylander aus.",
    "Spieler 2 bis 4 fragen nach echten Figuren",
    "Danach fragen",
    "Nicht mehr fragen",
    "Spieler %u h\xC3\xA4tte gern %s",
    "Ein anderer Spieler fragt schon nach %s",
    "Auf dem echten Portal stand noch kein Skylander. Stell jeden einmal drauf, dann steht er hier.",
    "%s stand noch nie auf dem echten Portal",
    "Der Spielmodus konnte nicht gespeichert werden.",
    "Der Spielmodus wurde inzwischen ge\xC3\xA4ndert. Es wurde nichts gel\xC3\xB6scht.",
    "Halten zum Schlie\xC3\x9F" "en",
    "Sicherung vom %s wiederhergestellt. Die Figur teilt vorerst nichts (siehe Sicherungen).",
    "Sicherung vom %s wiederhergestellt. Schaltest du den geteilten Fortschritt wieder ein, teilt die Figur vorerst "
    "nichts (siehe Sicherungen).",
    "Fortschritt wieder teilen",
    "Diese Figur teilt ihren Fortschritt wieder, ab dem n\xC3\xA4" "chsten Aufstellen.",
    "(vor dem Teilen)",
    "Sicherung vom %s wiederhergestellt, aber die Figur bekommt den geteilten Fortschritt wieder: "
    "shared_progress.txt im Figurenordner lie\xC3\x9F sich nicht schreiben.",
    "Das hat nicht geklappt: shared_progress.txt im Figurenordner lie\xC3\x9F sich nicht schreiben.",
    "Diesen Stand f\xC3\xBCr alle Versionen nehmen",
    "Diesen Stand f\xC3\xBCr alle nehmen?",
    "Jede Version dieses Skylanders bekommt beim n\xC3\xA4" "chsten Aufstellen genau diese Stufe, dieses Gold und diese "
    "Verbesserungen, auch wenn sie jetzt mehr hat. Vorher wird jede gesichert. Versionen aus einer Sicherung "
    "behalten ihren Stand.",
    "Alle Versionen bekommen den Stand dieser Figur, ab dem n\xC3\xA4" "chsten Aufstellen.",
    "N\xC3\xA4" "chste Version",
    "P / Rechtsklick",
    "Version %u von %u",
    "Aus: Die Karte zeigt eine Version, \xE2\x80\x9EN\xC3\xA4" "chste Version\xE2\x80\x9C wechselt sie",
    "\xC3\x84ltere Skylander sind hier schw\xC3\xA4" "cher",
    "In Imaginators machen Skylander aus den fr\xC3\xBCheren Spielen nur 0,65-mal so viel Schaden und bekommen 1,5-mal so "
    "viel ab, wie auf der Konsole.\n\nEin Schalter nimmt das weg: \xE2\x80\x9E\xC3\x84ltere Skylander in voller "
    "St\xC3\xA4rke\xE2\x80\x9C, auch in "
    "den Einstellungen (F4) unter Extras.",
    "Schalter einschalten",
    "So lassen",
    "So lassen und nicht mehr anzeigen",
    "Diese Truhe braucht das Titel-Update 1.1.0.",
};
static_assert(std::size(kEnglish) == size_t(Text::kCount));
static_assert(std::size(kGerman) == size_t(Text::kCount));

// Whether the texts are German. Asked anew about once a second: the menus set it when they open, but messages come before
// that too (a Skylander fell, a level finished) and were English until the first menu.
bool German() {
  static std::atomic<bool> german{false};
  static std::atomic<int64_t> asked{INT64_MIN};
  const int64_t now =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  if (const int64_t last = asked; last == INT64_MIN || now - last >= 1000) {
    german = menu_draw::GermanText();
    asked = now;
  }
  return german;
}

const char* T(Text text) { return texts::Pick(German(), kEnglish[size_t(text)], kGerman[size_t(text)]); }

// Element names as the German game shows them (systemdata_de.mua _elementNames: "Technologie-",
// "Gespenster-Skylander"). Light and Dark are not in Swap Force.
std::string_view ElementLabel(Element element) {
  if (German()) {
    switch (element) {
      case Element::kMagic:
        return "Magie";
      case Element::kEarth:
        return "Erde";
      case Element::kWater:
        return "Wasser";
      case Element::kFire:
        return "Feuer";
      case Element::kTech:
        return "Technologie";
      case Element::kUndead:
        return "Gespenster";
      case Element::kLife:
        return "Leben";
      case Element::kAir:
        return "Luft";
      case Element::kLight:
        return "Licht";
      case Element::kDark:
        return "Schatten";
      case Element::kKaos:
        return "Kaos";
      case Element::kNone:
        return "-";
    }
  }
  // texts: "Magic", "Earth", "Water", "Fire", "Tech", "Undead", "Life", "Air", "Light", "Dark"
  std::string_view name = portal::ElementName(element);  // a literal
  return name.empty() ? "-" : texts::T(name.data());
}

// The German words are the games' own (Imaginators' German text: "Fahrzeug", "Kreationskristall",
// "Falle", "Mini-Skylander", "Riese", "Eons Elite", read 2026-10-21 and 2026-12-25; "Swap Force" from Trap
// Team's); names the German games keep in English (LightCore, Trap Master, SuperChargers) stay as they
// are. No game names a chase variant. Core of Light's figure library says the same.
std::string BadgeLabel(const std::string& badge) {
  if (badge == "Items") return T(Text::kItems);
  if (German()) {
    if (badge.rfind("Series ", 0) == 0) return "Serie " + badge.substr(7);
    if (badge == "Variant") return "Variante";
    if (badge == "Chase") return "Seltene Variante";
    if (badge == "Giant") return "Riese";
    if (badge == "Swapper") return "Swap Force";
    if (badge == "Eon's Elite") return "Eons Elite";
    if (badge == "Sidekick" || badge == "Mini") return "Mini-Skylander";
    if (badge == "Trap") return "Falle";
    if (badge == "Vehicle") return "Fahrzeug";
    if (badge == "Vehicle Variant") return "Fahrzeug-Variante";
    if (badge == "Sensei Variant") return "Sensei-Variante";
    if (badge == "Villain Sensei") return "Schurken-Sensei";
    if (badge == "Villain Variant") return "Schurken-Variante";
    if (badge == "Creation Crystal") return "Kreationskristall";
    if (badge == "Unreleased") return "Unver\xC3\xB6" "ffentlicht";
  }
  // texts: "Series", "Variant", "Chase", "Giant", "Swapper", "Eon's Elite", "Sidekick", "Mini", "Trap", "Vehicle", "Item"
  return texts::T(badge);
}

// The version badge as a card shows it under the name: "S2" for Series 2, else the badge.
// Swappers have none (their card says SWAP), and neither have items.
std::string ShortBadge(const SkylanderInfo& sky) {
  if (sky.category == "Items") return {};
  const std::string badge = portal::VersionBadge(sky);
  if (badge.rfind("Series ", 0) == 0) return "S" + badge.substr(7);
  if (badge == "Swapper") return {};
  return BadgeLabel(badge);
}

// The order elements are listed in, as on the game's own element screens.
constexpr Element kElementOrder[] = {Element::kMagic,  Element::kEarth, Element::kWater,
                                     Element::kFire,   Element::kTech,  Element::kUndead,
                                     Element::kLife,   Element::kAir,   Element::kLight,
                                     Element::kDark,   Element::kKaos,  Element::kNone};

int ElementRank(Element element) {
  for (int i = 0; i < int(std::size(kElementOrder)); ++i) {
    if (kElementOrder[i] == element) return i;
  }
  return int(std::size(kElementOrder));
}

// --- Colours ----------------------------------------------------------------------------------

ImVec4 ElementRgb(Element element) {
  switch (element) {
    case Element::kMagic:
      return {0.62f, 0.32f, 0.86f, 1};
    case Element::kEarth:
      return {0.72f, 0.50f, 0.25f, 1};
    case Element::kWater:
      return {0.18f, 0.55f, 0.92f, 1};
    case Element::kFire:
      return {0.95f, 0.33f, 0.16f, 1};
    case Element::kTech:
      return {0.98f, 0.66f, 0.12f, 1};
    case Element::kUndead:
      return {0.55f, 0.52f, 0.70f, 1};
    case Element::kLife:
      return {0.32f, 0.74f, 0.30f, 1};
    case Element::kAir:
      return {0.45f, 0.82f, 0.98f, 1};
    case Element::kLight:
      return {0.98f, 0.90f, 0.50f, 1};
    case Element::kDark:
      return {0.33f, 0.25f, 0.52f, 1};
    case Element::kKaos:
      return {0.80f, 0.22f, 0.50f, 1};
    case Element::kNone:
      break;
  }
  // Items (and anything without an element): gold.
  return {0.80f, 0.60f, 0.24f, 1};
}

ImU32 ElementColor(Element element, float brightness = 1.0f, int alpha = 255) {
  ImVec4 c = ElementRgb(element);
  return IM_COL32(int(std::min(1.0f, c.x * brightness) * 255),
                  int(std::min(1.0f, c.y * brightness) * 255),
                  int(std::min(1.0f, c.z * brightness) * 255), alpha);
}

std::string_view GameShortName(std::string_view game) {
  if (game == "Spyro's Adventure") return "SSA";
  return game;
}

// --- Drawing helpers ----------------------------------------------------------------------------

// An element symbol in one colour. `outlined` adds a dark rim and drop shadow, for symbols drawn
// over busy or similarly coloured backgrounds.
void DrawElementIcon(ImDrawList* dl, ImVec2 c, float r, Element element, ImU32 col,
                     bool outlined = false) {
  const int alpha = int((col >> IM_COL32_A_SHIFT) & 0xFF);
  const ImU32 detail = IM_COL32(10, 8, 20, alpha * 2 / 3);
  const ImU32 glow = IM_COL32(255, 255, 255, alpha * 2 / 5);
  if (outlined) {
    const ImU32 rim = IM_COL32(12, 10, 26, alpha * 4 / 5);
    DrawElementShape(dl, {c.x + r * 0.06f, c.y + r * 0.10f}, r, element, rim, rim, rim);
    const float o = std::max(1.0f, r * 0.07f);
    for (const ImVec2 d : {ImVec2{-o, 0}, ImVec2{o, 0}, ImVec2{0, -o}, ImVec2{0, o}}) {
      DrawElementShape(dl, {c.x + d.x, c.y + d.y}, r, element, rim, rim, rim);
    }
  }
  DrawElementShape(dl, c, r, element, col, detail, glow);
}

// The game's own picture for a key (SetArtImageProvider), or a null id while there is none.
ImTextureID ArtTexture(const std::string& key);

// "element:magic": the key of the game's symbol for an element; empty for none.
std::string ElementKey(Element element) {
  switch (element) {
    case Element::kMagic: return "element:magic";
    case Element::kEarth: return "element:earth";
    case Element::kWater: return "element:water";
    case Element::kFire: return "element:fire";
    case Element::kTech: return "element:tech";
    case Element::kUndead: return "element:undead";
    case Element::kLife: return "element:life";
    case Element::kAir: return "element:air";
    case Element::kLight: return "element:light";
    case Element::kDark: return "element:dark";
    case Element::kKaos: return "element:kaos";
    default: return {};
  }
}

// One of the menus' own symbols (assets/README.md), in the order they have in the picture; below, with their texture.
enum class Symbol { kMagicItem, kLevel, kTrap, kVehicle, kSidekick, kRandomGem };
bool DrawSymbol(ImDrawList* dl, ImVec2 c, float r, Symbol symbol, ImU32 col);

// The symbol as a medallion that goes with the game's element symbols: white on a dark disc. False without the picture.
bool DrawSymbolBadge(ImDrawList* dl, ImVec2 c, float r, Symbol symbol, int alpha = 255) {
  dl->AddCircleFilled({c.x, c.y + r * 0.08f}, r * 1.04f, IM_COL32(0, 0, 0, alpha / 3));
  dl->AddCircleFilled(c, r, IM_COL32(24, 34, 70, alpha));
  dl->AddCircle(c, r * 0.96f, IM_COL32(120, 170, 235, alpha * 2 / 3), 0, r * 0.07f);
  return DrawSymbol(dl, c, r * 0.66f, symbol, IM_COL32(255, 255, 255, alpha));
}

// The element as a medallion: the game's own element symbol when there is one, else a gold
// ring, a disc shaded in the element colour and a drawn symbol in white on top.
// `none`: the symbol without an element (SymbolOf).
void DrawElementBadge(ImDrawList* dl, ImVec2 c, float r, Element element, int alpha = 255,
                      Symbol none = Symbol::kMagicItem) {
  if (element == Element::kNone && DrawSymbolBadge(dl, c, r, none, alpha)) return;
  if (ImTextureID art = ArtTexture(ElementKey(element))) {
    dl->AddCircleFilled({c.x, c.y + r * 0.08f}, r * 1.02f, IM_COL32(0, 0, 0, alpha / 3));
    dl->AddImage(art, {c.x - r * 1.08f, c.y - r * 1.08f}, {c.x + r * 1.08f, c.y + r * 1.08f},
                 {0, 0}, {1, 1}, IM_COL32(255, 255, 255, alpha));
    return;
  }
  dl->AddCircleFilled({c.x, c.y + r * 0.08f}, r * 1.04f, IM_COL32(0, 0, 0, alpha / 3));
  // Kaos (only Imaginators has a picture of his): his mark as the games show it, white and glowing on a dark disc. As a
  // pink coin it stood out beside Trap Team's own symbols.
  if (element == Element::kKaos) {
    for (int i = 0; i < 8; ++i) {
      const int shade = 18 + 7 * i;
      dl->AddCircleFilled({c.x, c.y - r * 0.03f * float(i)}, r * (1.0f - 0.08f * float(i)),
                          IM_COL32(shade, shade, shade + 6, alpha));
    }
    dl->AddCircle(c, r * 0.97f, IM_COL32(6, 6, 12, alpha), 0, r * 0.07f);
    for (int i = 0; i < 3; ++i) {
      const ImU32 glow = IM_COL32(225, 225, 255, alpha / 7);
      DrawElementShape(dl, c, r * (0.90f - 0.04f * float(i)), element, glow, glow, glow);
    }
    const ImU32 white = IM_COL32(255, 255, 255, alpha);
    DrawElementShape(dl, c, r * 0.76f, element, white, white, white);
    return;
  }
  for (int i = 0; i < 8; ++i) {
    const float k = float(i) / 7.0f;
    dl->AddCircleFilled({c.x - r * 0.10f * k, c.y - r * 0.12f * k}, r * (1.0f - 0.55f * k),
                        ElementColor(element, 0.42f + 0.75f * k, alpha));
  }
  dl->AddCircle(c, r * 0.97f, IM_COL32(244, 196, 84, alpha), 0, r * 0.12f);
  dl->AddCircle(c, r * 0.86f, IM_COL32(90, 56, 12, alpha * 3 / 4), 0, r * 0.04f);
  dl->PathArcTo(c, r * 0.97f, 3.6f, 4.6f, 12);
  dl->PathStroke(IM_COL32(255, 244, 205, alpha * 3 / 4), 0, r * 0.05f);
  DrawElementIcon(dl, c, r * 0.56f, element, IM_COL32(255, 255, 255, alpha), true);
}

// A Portal of Power for the preview figure to stand on: a dark round base, a silver rim and a
// glowing top in `glow` (the figure's element colour), as a real portal lights up for the figure on
// it. Animated like the games' portal: the light above pulses, a swirl turns on the top and sparks
// rise from it. `c` is the middle of the top, `w` the width. Returns the lowest point drawn.
float DrawPortalOfPower(ImDrawList* dl, ImVec2 c, float w, ImU32 glow) {
  const float rx = w * 0.5f, ry = w * 0.15f, h = w * 0.12f;
  const float t = menu_draw::Animated() ? float(ImGui::GetTime()) : 0.5f;
  const int gr = int(glow & 0xFF), gg = int((glow >> 8) & 0xFF), gb = int((glow >> 16) & 0xFF);
  // The glow colour, lightened towards white by `k` (0 the colour, 1 white).
  auto tint = [&](float k, int alpha) {
    return IM_COL32(int(gr + (255 - gr) * k), int(gg + (255 - gg) * k), int(gb + (255 - gb) * k),
                    std::clamp(alpha, 0, 255));
  };
  const float pulse = 0.8f + 0.2f * std::sin(t * 2.4f);
  // Light rising from the top, behind the figure.
  const ImVec2 beam0{c.x - rx * 0.62f, c.y - w * 0.95f}, beam1{c.x + rx * 0.62f, c.y};
  dl->AddRectFilledMultiColor(beam0, beam1, tint(0.45f, 0), tint(0.45f, 0), tint(0.45f, int(80 * pulse)),
                              tint(0.45f, int(80 * pulse)));
  // A soft glow on the "floor".
  for (int i = 6; i >= 1; --i) {
    const float k = float(i) / 6.0f;
    dl->AddEllipseFilled({c.x, c.y + h}, {rx * (1.0f + 0.35f * k), ry * (1.0f + 0.35f * k)},
                         tint(0.3f, int((14 * (1.0f - k) + 4) * pulse)));
  }
  // Rings of light running out over the "floor", one every 2.2 s, as the portal sends out its
  // power (the owner's wish for a portal more like the game's, SwapForceRecomp #57).
  for (int k = 0; k < 2; ++k) {
    float phase = t / 2.2f + float(k) * 0.5f;
    phase -= std::floor(phase);
    const float grow = 1.0f + 0.55f * phase;
    dl->AddEllipse({c.x, c.y + h}, {rx * grow, ry * grow}, tint(0.5f, int(110 * (1.0f - phase) * pulse)), 0, 48,
                   std::max(1.0f, w * 0.01f * (1.0f - 0.5f * phase)));
  }
  // The base: its side, then the top.
  const ImU32 side = IM_COL32(22, 24, 40, 255);
  dl->AddEllipseFilled({c.x, c.y + h}, {rx, ry}, side);
  dl->AddRectFilled({c.x - rx, c.y}, {c.x + rx, c.y + h}, side);
  // The band of light round its side under the rim, as the real portal glows all round: the side's
  // front half, a wide soft band and a thin bright one. Filled between two arcs, so both end flush
  // with the side's left and right edge and seem to run on round the back (as strokes they ended
  // in a flat cut that stuck out past the side, the owner, 2026-10-25).
  auto band = [&](float middle, float half, ImU32 col) {
    constexpr int kSegments = 48;
    // Without the anti-aliased fringe, which would show as a brighter seam between the pieces.
    const ImDrawListFlags flags = dl->Flags;
    dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
    struct Restore {
      ImDrawList* dl;
      ImDrawListFlags flags;
      ~Restore() { dl->Flags = flags; }
    } restore{dl, flags};
    for (int i = 0; i < kSegments; ++i) {
      const float a0 = 3.14159265f * float(i) / kSegments, a1 = 3.14159265f * float(i + 1) / kSegments;
      const ImVec2 p0{c.x + std::cos(a0) * rx, c.y + middle + std::sin(a0) * ry};
      const ImVec2 p1{c.x + std::cos(a1) * rx, c.y + middle + std::sin(a1) * ry};
      dl->AddQuadFilled({p0.x, p0.y - half}, {p1.x, p1.y - half}, {p1.x, p1.y + half}, {p0.x, p0.y + half}, col);
    }
  };
  band(h * 0.45f, h * 0.25f, tint(0.25f, int(70 * pulse)));
  band(h * 0.45f, std::max(0.5f, h * 0.06f), tint(0.6f, int(170 * pulse)));
  dl->PathEllipticalArcTo({c.x, c.y + h}, {rx, ry}, 0, 0, 3.14159265f, 32);
  dl->PathStroke(IM_COL32(90, 100, 140, 220), 0, std::max(1.0f, w * 0.008f));
  dl->AddEllipseFilled(c, {rx, ry}, IM_COL32(52, 58, 86, 255));
  // The rim's ridges.
  for (int i = 0; i < 32; ++i) {
    const float a = float(i) / 32.0f * 6.2831853f;
    const float ca = std::cos(a), sa = std::sin(a);
    dl->AddLine({c.x + ca * rx * 0.9f, c.y + sa * ry * 0.9f}, {c.x + ca * rx * 0.985f, c.y + sa * ry * 0.985f},
                IM_COL32(120, 132, 168, 200), std::max(1.0f, w * 0.006f));
  }
  dl->AddEllipse(c, {rx, ry}, IM_COL32(190, 200, 225, 255), 0, 48, std::max(1.5f, w * 0.014f));
  dl->AddEllipse(c, {rx * 0.88f, ry * 0.88f}, IM_COL32(96, 106, 140, 255), 0, 48,
                 std::max(1.0f, w * 0.008f));
  // The glowing middle, from the colour at the edge to white in the centre.
  for (int i = 0; i < 8; ++i) {
    const float k = float(i) / 7.0f;
    dl->AddEllipseFilled(c, {rx * (0.80f - 0.55f * k), ry * (0.80f - 0.55f * k)},
                         tint(0.15f + 0.85f * k, int((150 + 90 * k) * (0.9f + 0.1f * pulse))));
  }
  // A swirl turning on the top: a faint full ring, and two bright arcs opposite each other running
  // round it, brightest in the middle and fading at both ends (the owner: the arcs ended abruptly,
  // SwapForceRecomp #67).
  const float swirl_width = std::max(1.0f, w * 0.012f);
  dl->AddEllipse(c, {rx * 0.6f, ry * 0.6f}, tint(0.8f, 45), 0, 48, swirl_width);
  for (int k = 0; k < 2; ++k) {
    const float a0 = t * 1.7f + float(k) * 3.14159265f;
    constexpr int kPieces = 14;
    constexpr float kLength = 1.6f;
    for (int i = 0; i < kPieces; ++i) {
      const float s0 = a0 + kLength * float(i) / kPieces, s1 = a0 + kLength * float(i + 1) / kPieces;
      const float fade = std::sin(3.14159265f * (float(i) + 0.5f) / kPieces);
      dl->PathEllipticalArcTo(c, {rx * 0.6f, ry * 0.6f}, 0, s0, s1, 3);
      dl->PathStroke(tint(0.8f, int(45 + 150 * fade)), 0, swirl_width);
    }
  }
  // Sparks rising from the top and fading out, each on its own path and time.
  constexpr int kSparks = 14;
  for (int i = 0; i < kSparks; ++i) {
    float phase = t * 0.42f + float(i) * 0.618034f;
    phase -= std::floor(phase);
    const float angle = float(i) * 2.399963f;  // spread around the top
    // Around the rim, so they show beside the figure's picture.
    const float x = c.x + std::cos(angle) * rx * 0.88f * (1.0f - 0.3f * phase) +
                    std::sin(t * 1.3f + float(i)) * rx * 0.05f;
    const float y = c.y + std::sin(angle) * ry * 0.5f - phase * w * 0.85f;
    const float size = std::max(1.0f, w * 0.014f * (1.0f - 0.5f * phase));
    const int alpha = int(220 * (1.0f - phase) * std::min(1.0f, phase * 6.0f));
    dl->AddCircleFilled({x, y}, size * 2.2f, tint(0.4f, alpha / 5));
    dl->AddCircleFilled({x, y}, size, tint(0.85f, alpha));
  }
  return c.y + h + ry;
}
// --- Figure library ---------------------------------------------------------------------------

uint32_t Key(uint16_t id, uint16_t variant) { return (uint32_t(id) << 16) | variant; }
uint32_t Key(const SkylanderInfo& sky) { return Key(sky.id, sky.variant); }

std::filesystem::path Utf8Path(const std::string& utf8) {
  return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

std::string PathUtf8(const std::filesystem::path& path) {
  const std::u8string u8 = path.u8string();
  return std::string(u8.begin(), u8.end());
}

std::filesystem::path FiguresDir() { return Utf8Path(REXCVAR_GET(portal_figures_dir)); }

struct OwnedFigure {
  std::filesystem::path path;
  const SkylanderInfo* sky = nullptr;      // what it stands for: `catalog`, or a copy (SplitToys)
  const SkylanderInfo* catalog = nullptr;  // the catalog's entry for the file's id and variant
  uint16_t id = 0, variant = 0;            // the file's own (`catalog` may be the plainest of another variant)
  uint32_t uid = 0;                        // the toy's serial number (RealPortalBridge::UidOf)
  std::optional<portal::FigureStats> stats;  // with Shared progress on: as they will be on the portal
  bool played = false;                       // a game ever kept something on it
  std::optional<portal::TrapContents> trap;  // a trap's villain (TrapTeamRecomp #17)
  std::filesystem::file_time_type mtime{};
  // A co-op guest's own figure, by its entry in their list: on their PC, so `path` is empty and nothing here writes to
  // it. `held`: what it holds has come (stats, trap, uid).
  std::optional<portal::NetworkGuestFigure> guest;
  bool held = true;
};

bool EverPlayed(const OwnedFigure& figure) { return figure.played; }
// OwnedFigure::played, by what the file itself holds.
bool HoldsProgress(const std::optional<portal::FigureStats>& s) {
  return s && (s->play_seconds || s->xp || s->gold || s->last_played);
}

// Who a trap holds, as its card and the portal overview show it (TrapTeamRecomp #17: two players
// lost track of which trap held which villain): the villain's name, or "Empty".
std::string TrapVillainText(const portal::TrapContents& trap) {
  if (trap.villain_id == 0) return T(Text::kTrapEmpty);
  const portal::TrapVillain* villain = portal::FindTrapVillain(trap.villain_id, trap.variant);
  if (!villain) villain = portal::FindTrapVillain(trap.villain_id, false);
  return villain ? std::string(villain->name) : "?";
}

// One version of a character: a figure, or a swapper's top half with its own bottom.
struct Version {
  const SkylanderInfo* sky = nullptr;
  const SkylanderInfo* bottom = nullptr;
};

// A character with all its versions, or a magic item / adventure pack (`item`, one version).
struct Character {
  std::string name;       // the card's key (the pills, the debut map); the catalog's name for all but crystals
  std::string title;      // shown on the card when not empty (a creation crystal's Imaginator: its nickname)
  std::string favourite;  // the name favourites use when not empty (a crystal: the catalog's, as Core of Light)
  const std::string& Shown() const { return title.empty() ? name : title; }
  const std::string& FavouriteKey() const { return favourite.empty() ? name : favourite; }
  Element element = Element::kNone;
  std::string debut_game;
  bool swapper = false;
  bool item = false;
  bool sidekick = false;  // a companion (IsCompanion): goes on next to the player's Skylander
  std::vector<Version> versions;  // catalog (release) order

  bool HasVersionFrom(std::string_view game) const {
    for (const Version& v : versions) {
      if (v.sky->game == game) return true;
    }
    return false;
  }
};

// A recently placed combination of figure files (two for a swapper).
struct RecentEntry {
  std::vector<std::filesystem::path> paths;  // none for a co-op guest's own figure: that one is `guest`
  std::optional<portal::GuestMarkEntry> guest;
  std::vector<const SkylanderInfo*> figures;
  bool pinned = false;  // on top of the tab, kept when newer ones come
};

// A game tab has one row per element; the items tab one row per game.
// What a game's tab shows (new look): LB / RB go through the kinds the game has, LT / RT through the games.
enum class Kind { kSkylanders, kCrystals, kItems, kVehicles, kTraps, kSidekicks };

struct Tab {
  std::string title;
  Kind kind = Kind::kSkylanders;  // the tabs of one game stand next to each other with the same title
  std::string game;  // game tabs: every character with a version from this game
  bool recent = false;
  bool favourites = false;  // the player's favourite characters, grouped like a game tab
  bool all = false;         // every Skylander of the game tabs, grouped like one
  bool items = false;
  bool titled = false;                   // rows named by row_titles (items: games; vehicles: terrain)
  std::vector<Element> elements;         // game tabs: the element of each row
  std::vector<std::string> row_titles;   // items tab: the game of each row
  std::vector<std::vector<size_t>> rows;  // character indices per row
  std::vector<size_t> packs_from;  // items tab: where a row's adventure packs begin, its size without any
  std::vector<size_t> battle_from;  // and its battle packs, behind them
  size_t sidekicks = 0;            // items tab of the new look, with its one row: so many sidekicks come first
  std::optional<Text> empty_text;         // kept while empty, with this line instead of cards
};

// The items' page in sections: the magic items 0, the adventure packs 1 (300-399, Swap Force's Sheep Wreck Island and Tower
// of Time), the battle packs 2: what was sold for the battle mode, its arena Volcanic Vault, Giants' cannons and catapult,
// Swap Force's Arkeyan Crossbow and Fiery Forge (cakemc, 2026-12-23).
int ItemSection(uint32_t id) {
  if (id == 304 || id == 208 || id == 209 || id == 3302 || id == 3303) return 2;
  return (id >= 300 && id < 400) || id == 3300 || id == 3301 ? 1 : 0;
}

std::vector<std::string> AllowedGames() {
  std::vector<std::string> games;
  std::stringstream list(REXCVAR_GET(portal_menu_games));
  std::string game;
  while (std::getline(list, game, ';')) {
    if (!game.empty()) games.push_back(game);
  }
  if (games.empty()) {
    for (const SkylanderInfo& sky : portal::AllSkylanders()) {
      if (std::find(games.begin(), games.end(), sky.game) == games.end()) {
        games.emplace_back(sky.game);
      }
    }
  }
  return games;
}

bool Contains(const std::vector<std::string>& list, std::string_view value) {
  return std::find(list.begin(), list.end(), value) != list.end();
}

std::vector<std::string> SplitList(const std::string& value) {
  std::vector<std::string> items;
  std::stringstream list(value);
  std::string item;
  while (std::getline(list, item, ';')) {
    if (!item.empty()) items.push_back(item);
  }
  return items;
}

// The games of AllowedGames() the menu shows: without portal_menu_hidden_games, and all of them if
// that would leave none.
std::vector<std::string> ShownGames(const std::vector<std::string>& games) {
  const std::vector<std::string> hidden = SplitList(REXCVAR_GET(portal_menu_hidden_games));
  std::vector<std::string> shown;
  for (const std::string& game : games) {
    if (!Contains(hidden, game)) shown.push_back(game);
  }
  return shown.empty() ? games : shown;
}

// What goes on the portal next to a player's Skylander instead of being one, by the game the menu
// runs in (its newest game in portal_menu_games): up to Swap Force the sidekicks, which only tag
// along; in Trap Team the traps (one trap slot, as on the Traptanium portal); from SuperChargers on
// the vehicles (each driver's own). From Trap Team on the old sidekicks are Minis the game plays,
// so they go on as a player's Skylander (the colleague's reports, TrapTeamRecomp #11,
// SuperChargersRecomp #6, Core of Light #32: a trap or a vehicle lifted the player's Skylander).
enum class CompanionKind { kSidekick, kTrap, kVehicle };
CompanionKind GameCompanionKind() {
  const std::vector<std::string> games = SplitList(REXCVAR_GET(portal_menu_games));
  if (Contains(games, "SuperChargers") || Contains(games, "Imaginators")) return CompanionKind::kVehicle;
  if (Contains(games, "Trap Team")) return CompanionKind::kTrap;
  return CompanionKind::kSidekick;
}

bool IsItem(const SkylanderInfo* sky) { return sky && sky->category == "Items"; }

bool IsCompanion(const SkylanderInfo* sky) {
  if (!sky) return false;
  // An unreleased figure is the kind of its released twin: Instant Hot Streak is a vehicle, not a
  // player's Skylander (Core of Light #194; else it lifted the driver, Core of Light #32).
  if (sky->category == "Unreleased") {
    if (const SkylanderInfo* twin = portal::ReleasedTwin(*sky)) sky = twin;
  }
  switch (GameCompanionKind()) {
    // Trap Team's Minis in an older game are its sidekicks: the game takes them as one (it counts them on its "too
    // many magic items" screen), so they go on next to a player's Skylander, not as player 2's (Core of Light #216).
    case CompanionKind::kSidekick: return sky->category == "Sidekicks" || sky->category == "Minis";
    case CompanionKind::kTrap: return sky->category == "Traps";
    case CompanionKind::kVehicle: return sky->category == "Vehicles" || sky->category == "Vehicle Variants";
  }
  return false;
}

// The element a figure is drawn with: its character's, a trap's by its toy id (the trap cards in
// their element's colour, TrapTeamRecomp #13). The traps still form a group of their own.
Element ElementOf(const SkylanderInfo& sky) {
  const Element element = portal::FigureElement(sky);
  return element != Element::kNone ? element : portal::TrapElement(sky);
}

// The game asks for a companion instead of a Skylander (AutoOpenPortalMenuForCompanion): Trap
// Team's trap, a vehicle from SuperChargers on. A menu that opens meanwhile doesn't lift the
// player's Skylander (that made the game forget its request and ask for a Skylander, the owner's
// capture of 2026-10-25), starts on the companions and puts the chosen one on at once.
std::mutex g_request_mutex;
std::optional<Element> g_companion_request;  // the element asked for, kNone if any will do
// A vehicle's terrain asked for (AutoOpenPortalMenuForVehicle): its trait picture, "vehicle:land",
// "vehicle:sky" or "vehicle:sea"; empty if any will do.
std::string g_companion_terrain;

std::optional<Element> CompanionRequest() {
  std::lock_guard lock(g_request_mutex);
  return g_companion_request;
}

std::string CompanionTerrain() {
  std::lock_guard lock(g_request_mutex);
  return g_companion_terrain;
}

// The Nintendo characters and their vehicles: their toys work only on Nintendo's consoles, the
// Xbox 360 discs don't have them (the game only says the Skylander isn't supported; figure_info.cpp,
// ImaginatorsRecomp #7). Hidden unless portal_menu_nintendo.
bool IsNintendoOnly(const SkylanderInfo& sky) {
  return sky.id == 3423 || sky.id == 3424 || sky.id == 3233 || sky.id == 3240;
}

// The game's button for "leave the game" on its portal screen (portal_menu_leave_button).
uint16_t LeaveButton() {
  const uint16_t button = menu_input::ButtonByName(REXCVAR_GET(portal_menu_leave_button));
  return button ? button : uint16_t(rex::input::X_INPUT_GAMEPAD_B);
}

// A figure kind the game can't read (portal_menu_hidden_categories).
bool IsHiddenCategory(std::string_view category) {
  return Contains(SplitList(REXCVAR_GET(portal_menu_hidden_categories)), category);
}

bool IsPlayableCategory(std::string_view category) {
  return category != "Items" && category != "Unreleased";
}

// The game the menu runs in: the newest of portal_menu_games by release order (the catalog's game
// order), whatever order the list was written in; empty when the list is (no game known).
std::string RunningGame() {
  const std::vector<std::string> games = SplitList(REXCVAR_GET(portal_menu_games));
  std::string newest;
  for (const SkylanderInfo& sky : portal::AllSkylanders()) {
    if (sky.game != newest && Contains(games, sky.game)) newest = std::string(sky.game);
  }
  return newest;
}

bool OfferUnreleased(const SkylanderInfo& sky, const std::string& running_game, bool owned);
std::string FigureName(const SkylanderInfo& sky);  // as the game calls it, below

// Whether the running game can use this figure, for the ways past the menu's lists (quick swap, the swap wheel, the small
// preview): the recent and pinned lists are the same files in all six games, and a Skylander of a later game only gets
// the game's "can't be used" screen (2026-12-22). By the figure's number, as the menu's known_ids_: a later version of
// a character the game knows is fine. With no games set, everything is.
bool GameTakes(const SkylanderInfo& figure) {
  const std::vector<std::string> games = SplitList(REXCVAR_GET(portal_menu_games));
  if (games.empty()) return true;
  if (figure.category == "Unreleased") return OfferUnreleased(figure, RunningGame(), true);
  for (const SkylanderInfo& sky : portal::AllSkylanders()) {
    if (sky.id == figure.id && Contains(games, sky.game) && IsPlayableCategory(sky.category) &&
        !IsHiddenCategory(sky.category)) {
      return true;
    }
  }
  return false;
}

// A figure on the real portal that is nobody's Skylander in this game. Beyond the menu's items and companions: a trap where
// traps do nothing (SuperChargers, Imaginators), a vehicle, and a later version of a sidekick, which the catalog has under
// "Variants" (Gnarly Barkley Mini). Such a toy goes on beside the player's Skylander and never in its place.
bool StandsBeside(const SkylanderInfo& figure) {
  if (IsItem(&figure) || IsCompanion(&figure)) return true;
  if (figure.category == "Traps" || figure.category == "Vehicles" || figure.category == "Vehicle Variants") return true;
  if (figure.category != "Variants" || GameCompanionKind() != CompanionKind::kSidekick) return false;
  return std::ranges::any_of(portal::AllSkylanders(), [&](const SkylanderInfo& sky) {
    return sky.id == figure.id && sky.category != "Variants" && IsCompanion(&sky);
  });
}

// Whether an unreleased figure is offered (Core of Light #194): in its own game, where a test
// run saw it play (portal::IsPlayableUnreleased), and in a later one that was tried with it
// (portal::UnreleasedInLaterGame; where it is only its released twin, as the player's own file). Imaginators'
// unreleased toys are offered as the player's own files only, and untested: the menu can't make an
// Imaginators toy, and a player who has the file may try it. `owned`: the player has a file of it.
bool OfferUnreleased(const SkylanderInfo& sky, const std::string& running_game, bool owned) {
  if (sky.category != "Unreleased" || running_game.empty()) return false;
  if (sky.game != running_game) {
    const portal::LaterGame later = portal::UnreleasedInLaterGame(sky, running_game);
    return later == portal::LaterGame::kItself || (later == portal::LaterGame::kAsTwin && owned);
  }
  return portal::IsPlayableUnreleased(sky) || (sky.game == "Imaginators" && owned);
}

// Where the menu saves its options (portal_menu_hidden_games, portal_menu_owned_only); empty: not
// saved. UI thread only.
std::filesystem::path g_config_path;

void SetOption(std::string_view name, const std::string& value) {
  StoreSetting(g_config_path, name, value);
}

// SetOlderSkylanderHint, and whether the hint was shown since the game was started. UI thread only.
OlderSkylanderHint g_older_hint;
bool g_older_hint_shown = false;

bool g_title_update_missing = false;  // SetTitleUpdateMissing

// A chest the running game has no rewards for: it says "already emptied", which is wrong.
bool ChestNeedsUpdate(const SkylanderInfo& sky) { return g_title_update_missing && portal::NeedsTitleUpdate(sky); }

bool SettingOn(const std::string& name) {
  const std::string value = rex::cvar::GetFlagByName(name);
  return value == "true" || value == "1";
}

// Each player's recent list, kept across sessions, one line per placement with the figure files
// relative to portal_figures_dir ("Swap Force/Blast Zone Top.dump|Swap Force/Fire Kraken
// Bottom.dump" for a swapper). A file appears in one entry only: placing a half in a new
// combination removes its old combination, as with a real figure. Each game has its own list since 2026-12-22 (a player's
// wish: the Skylanders used in Trap Team aren't the ones used in Giants): "portal_menu_recent_p1_Trap Team.txt".
std::filesystem::path ListFile(const char* kind, uint32_t user) {
  const std::string game = RunningGame();
  return FiguresDir() / (std::string(kind) + std::to_string(user + 1) + (game.empty() ? "" : "_" + game) + ".txt");
}
std::filesystem::path RecentFile(uint32_t user) { return ListFile("portal_menu_recent_p", user); }
// Where to read a list from: its own file, or the one all games shared before while the game hasn't written its own yet.
std::filesystem::path ReadListFrom(const char* kind, uint32_t user) {
  const std::filesystem::path own = ListFile(kind, user);
  std::error_code ec;
  if (std::filesystem::exists(own, ec)) return own;
  return FiguresDir() / (std::string(kind) + std::to_string(user + 1) + ".txt");
}
std::filesystem::path ReadRecentFrom(uint32_t user) { return ReadListFrom("portal_menu_recent_p", user); }

// The Recent tab keeps this many entries per player, newest first.
constexpr size_t kMaxRecent = 12;

// Entries pinned to the top of the Recent tab (R3), one line per entry as in the recent list. A file of its own: the recent list goes on as
// it is, and the quick swap reads that one (SkylandersCoreOfLight #51).
std::filesystem::path PinnedFile(uint32_t user) { return ListFile("portal_menu_pinned_p", user); }
std::filesystem::path ReadPinnedFrom(uint32_t user) { return ReadListFrom("portal_menu_pinned_p", user); }

// The characters a player marked as favourites (R3 / F on a game tab's card), one character name
// per line. A file of its own, read and written like the pinned entries' one.
std::filesystem::path FavouritesFile(uint32_t user) {
  return FiguresDir() / ("portal_menu_favourites_p" + std::to_string(user + 1) + ".txt");
}

// A co-op guest's favourites, when theirs from home didn't come (NetworkGuestMarks; an older add-on on
// either side): not in the list of the host's player with that number.
std::filesystem::path GuestFavouritesFile(int guest) {
  return FiguresDir() / ("portal_menu_favourites_guest" + std::to_string(guest + 1) + ".txt");
}

// The co-op guest slot this controller belongs to, -1 for every other one.
int GuestSlotOf(DeviceId device) {
  return menu_input::IsDeviceGuest(device) ? NetworkPadSlotOfUser(menu_input::GuestHomeUser(device)) : -1;
}

// The version a player picked for a character (portal_menu_ask_version = false), menu_favourites.h. A co-op guest's (`guest`, their
// slot) apart from the host's player with that number, as their favourites.
std::filesystem::path VersionsFile(uint32_t user, int guest) {
  return FiguresDir() / ("portal_menu_versions_" + (guest >= 0 ? "guest" + std::to_string(guest + 1) : "p" + std::to_string(user + 1)) + ".txt");
}

std::vector<std::vector<std::filesystem::path>> LoadEntries(const std::filesystem::path& file) {
  std::vector<std::vector<std::filesystem::path>> recent;
  std::ifstream in(file);
  std::string line;
  while (std::getline(in, line)) {
    std::vector<std::filesystem::path> paths;
    std::stringstream parts(line);
    std::string part;
    while (std::getline(parts, part, '|')) {
      if (!part.empty()) paths.push_back(FiguresDir() / Utf8Path(part));
    }
    if (!paths.empty()) recent.push_back(std::move(paths));
  }
  return recent;
}

std::vector<std::vector<std::filesystem::path>> LoadRecentPaths(uint32_t user) {
  auto recent = LoadEntries(ReadRecentFrom(user));
  if (recent.size() > kMaxRecent) recent.resize(kMaxRecent);  // older files kept 16
  return recent;
}

void SaveEntries(const std::filesystem::path& file, const std::vector<std::vector<std::filesystem::path>>& entries) {
  std::ofstream out(file, std::ios::trunc);
  std::error_code ec;
  for (const auto& entry : entries) {
    for (size_t i = 0; i < entry.size(); ++i) {
      std::filesystem::path rel = std::filesystem::relative(entry[i], FiguresDir(), ec);
      out << (i ? "|" : "") << PathUtf8(ec ? entry[i] : rel);
    }
    out << "\n";
  }
}

void AddRecent(uint32_t user, const std::vector<std::filesystem::path>& paths) {
  auto recent = LoadRecentPaths(user);
  auto shares_file = [&](const std::vector<std::filesystem::path>& entry) {
    for (const auto& p : entry) {
      if (std::find(paths.begin(), paths.end(), p) != paths.end()) return true;
    }
    return false;
  };
  recent.erase(std::remove_if(recent.begin(), recent.end(), shares_file), recent.end());
  recent.insert(recent.begin(), paths);
  if (recent.size() > kMaxRecent) recent.resize(kMaxRecent);
  SaveEntries(RecentFile(user), recent);
}

// R3 in the Recent tab: on top of the tab, or back to where the recent list has it.
void TogglePinned(uint32_t user, const std::vector<std::filesystem::path>& paths) {
  auto pinned = LoadEntries(ReadPinnedFrom(user));
  const auto it = std::find(pinned.begin(), pinned.end(), paths);
  if (it != pinned.end()) {
    pinned.erase(it);
  } else {
    pinned.push_back(paths);
  }
  SaveEntries(PinnedFile(user), pinned);
}

// What a co-op guest played in this game since they joined, and pinned there: only in the game's memory. The lists above are
// this PC's players': a guest neither sees nor changes those of the player with their number. UI thread only.
struct GuestPlay {
  std::vector<std::filesystem::path> paths;  // files of this PC's
  int32_t own = -1;                          // or the guest's own figure, by its place in their list
  bool operator==(const GuestPlay&) const = default;
};
struct GuestSession {
  uint32_t list = 0;  // NetworkGuestListCount: gone with the guest, and the places are that list's
  std::vector<GuestPlay> played;  // newest first
  std::vector<GuestPlay> pinned;
  portal::WheelSlots wheel;
};
GuestSession& SessionOf(int guest) {
  static std::array<GuestSession, kNetworkPadSlots> sessions;
  GuestSession& session = sessions[size_t(guest)];
  if (const uint32_t list = NetworkGuestListCount(guest); list != session.list) {
    session = GuestSession{};
    session.list = list;
  }
  return session;
}

GuestPlay PlayOfFiles(const std::vector<std::filesystem::path>& paths) {
  GuestPlay play;
  for (const auto& path : paths) {  // spelled as LoadEntries does
    std::error_code ec;
    const auto rel = std::filesystem::relative(path, FiguresDir(), ec);
    play.paths.push_back(ec || rel.empty() ? path : FiguresDir() / rel);
  }
  return play;
}

// AddRecent for a guest.
void NoteGuestPlay(int guest, const GuestPlay& play) {
  std::vector<GuestPlay>& played = SessionOf(guest).played;
  std::erase_if(played, [&](const GuestPlay& entry) {
    return (play.own >= 0 && entry.own == play.own) || std::ranges::any_of(entry.paths, [&](const auto& path) {
             return std::ranges::find(play.paths, path) != play.paths.end();
           });
  });
  played.insert(played.begin(), play);
  if (played.size() > kMaxRecent) played.resize(kMaxRecent);
}

// The Skylanders a guest played, newest first: here, then the last ones at home, where those came along (NetworkGuestMarks).
std::vector<GuestPlay> GuestRecent(int guest) {
  std::vector<GuestPlay> out = SessionOf(guest).played;
  if (const std::optional<portal::GuestMarks> marks = NetworkGuestMarks(guest)) {
    for (const portal::GuestMarkEntry& entry : marks->recent) {
      const GuestPlay play{{}, entry.figures[0]};
      if (entry.figures[1] < 0 && std::ranges::find(out, play) == out.end()) out.push_back(play);
    }
  }
  return out;
}

// R3 / F on a game tab's card: the character is a favourite, or no longer one.
void ToggleFavourite(const std::filesystem::path& file, std::string_view name) {
  std::vector<std::string> favourites = portal::LoadFavourites(file);
  portal::ToggleFavourite(favourites, name);
  portal::SaveFavourites(file, favourites);
}

// L3 in the Recent tab: out of the tab, pinned or not. The figure's file stays.
void ForgetRecent(uint32_t user, const std::vector<std::filesystem::path>& paths) {
  const std::pair<std::filesystem::path, std::filesystem::path> lists[] = {{ReadRecentFrom(user), RecentFile(user)},
                                                                           {ReadPinnedFrom(user), PinnedFile(user)}};
  for (const auto& [from, to] : lists) {
    auto entries = LoadEntries(from);
    entries.erase(std::remove(entries.begin(), entries.end(), paths), entries.end());
    SaveEntries(to, entries);
  }
}

std::optional<FigureTrait> TraitOf(const SkylanderInfo* sky, const portal::FigureStats* stats = nullptr);

// Toys split off a catalog entry (Library::SplitToys): every copy made, kept for the menu's life
// (cards and lists point at them), by the catalog key and the toy's UID; and the files that stand
// for one, by normalized path, so a figure placed from such a file is that entry on the portal too
// (FigureIn). The copies are made on the UI thread; the file map is read from any thread.
std::deque<SkylanderInfo> g_split_entries;
std::map<std::pair<uint32_t, uint32_t>, const SkylanderInfo*> g_split_by_uid;
// The Imaginators' own names by their crystal's entry (Library::IndexOwned), for the screen only: a player's words, so the
// log and the problem reports keep the catalog's name (FigureName, ComboName). UI thread.
std::unordered_map<const SkylanderInfo*, std::string> g_imaginator_names;
// Their pictures (imaginator_picture.h, Core of Light #296), looked up with the names: the crystals share one catalog
// entry and so one picture otherwise.
struct ImaginatorPicture {
  std::filesystem::path file;
  std::filesystem::file_time_type time{};
};
std::unordered_map<const SkylanderInfo*, ImaginatorPicture> g_imaginator_pictures;
std::set<const SkylanderInfo*> g_split_set;
std::mutex g_file_skies_mutex;
std::unordered_map<std::string, const SkylanderInfo*> g_file_skies;
// The entry of each of the player's own creation crystals, by catalog key and UID, and the entries for crystals that are not
// theirs (a co-op guest's, one on the real portal without a file). Those must not be the catalog's own entry: it stands for
// the player's first crystal of that kind, with its name and picture (code review 2026-12-22). With g_file_skies_mutex.
std::map<std::pair<uint32_t, uint32_t>, const SkylanderInfo*> g_own_crystals;
std::map<std::pair<uint32_t, uint32_t>, const SkylanderInfo*> g_other_crystals;
std::deque<SkylanderInfo> g_other_crystal_entries;  // kept for the menu's life, as g_split_entries

// The entry for the crystal `uid` of the catalog's `sky`; any other figure's is `sky` itself. `uid` 0: not known, not theirs.
const SkylanderInfo* CrystalEntry(const SkylanderInfo* sky, uint32_t uid) {
  if (!sky || sky->category != "Creation Crystals") return sky;
  const auto key = std::make_pair(Key(*sky), uid);
  std::lock_guard lock(g_file_skies_mutex);
  if (const auto own = g_own_crystals.find(key); own != g_own_crystals.end()) return own->second;
  const auto kind = g_own_crystals.lower_bound({key.first, 0});
  if (kind == g_own_crystals.end() || kind->first.first != key.first) return sky;  // they have none: the entry is nobody's
  auto [other, is_new] = g_other_crystals.try_emplace(key, nullptr);
  if (is_new) other->second = &g_other_crystal_entries.emplace_back(*sky);
  return other->second;
}

// The copy of a real toy beside the player's own figure of the same kind (own_beside_toy.h, Core of Light #342): an entry
// of its own, one per figure for all the toys of it, a version on the same card. The own file keeps the catalog's. Made
// once and kept for the menu's life, as the split ones; made on the UI thread, read on any, with g_file_skies_mutex.
std::unordered_map<const SkylanderInfo*, const SkylanderInfo*> g_toy_entries;  // the figure's entry -> its toy's
std::unordered_map<const SkylanderInfo*, const SkylanderInfo*> g_toy_bases;    // and back

const SkylanderInfo* ToyEntry(const SkylanderInfo& sky) {
  std::lock_guard lock(g_file_skies_mutex);
  auto [made, is_new] = g_toy_entries.try_emplace(&sky, nullptr);
  if (is_new) {
    made->second = &g_split_entries.emplace_back(sky);
    g_split_set.insert(made->second);
    g_toy_bases.emplace(made->second, &sky);
  }
  return made->second;
}
// The figure whose toy's entry this is; nullptr for every other entry.
const SkylanderInfo* ToyBase(const SkylanderInfo* sky) {
  std::lock_guard lock(g_file_skies_mutex);
  const auto it = g_toy_bases.find(sky);
  return it == g_toy_bases.end() ? nullptr : it->second;
}
// For the log, behind the figure's name.
const char* ToyLogNote(const SkylanderInfo* sky) { return ToyBase(sky) ? " (the real toy's copy)" : ""; }
// For the screen: "Spyro (real toy)", "Spyro (Series 2, real toy)".
std::string WithToyNote(std::string name, const SkylanderInfo& sky) {
  if (!ToyBase(&sky)) return name;
  if (!name.ends_with(')')) return name + " (" + T(Text::kRealToy) + ")";
  name.pop_back();
  return name + ", " + T(Text::kRealToy) + ")";
}

// A Swapper's own bottom, from the player's file or the toy's, not another Swapper's.
bool IsOwnBottom(const SkylanderInfo& top, const SkylanderInfo* bottom) {
  const SkylanderInfo* own = portal::SwapperPartner(top);
  return own && bottom && Key(*own) == Key(*bottom);
}

// The entry of a co-op guest's figure: the catalog's, but one of its own for the second and further files of one kind (each
// is a figure with its own progress) and for every creation crystal (the catalog's entry stands for the host's, with its
// name and picture). Kept for the menu's life, as the other split entries. UI thread.
std::map<std::tuple<int, const SkylanderInfo*, uint32_t>, const SkylanderInfo*> g_guest_entries;
std::set<const SkylanderInfo*> g_guest_entry_set;

const SkylanderInfo* GuestEntry(int guest, const SkylanderInfo& sky, uint32_t copy) {
  if (!copy && sky.category != "Creation Crystals") return &sky;
  auto [made, is_new] = g_guest_entries.try_emplace(std::make_tuple(guest, &sky, copy), nullptr);
  if (is_new) {
    made->second = &g_split_entries.emplace_back(sky);
    g_split_set.insert(made->second);
    g_guest_entry_set.insert(made->second);
  }
  return made->second;
}

// A split toy's name (SplitToys) with its file's: the file's alone when the two differ only in their
// digits (a dump pack's "Bronze Mystery Chest 22" for the catalog's "Bronze Mystery Chest 1") or the file's only goes on
// ("Drill Sergeant (2)", not "Drill Sergeant (Drill Sergeant (2))"), else both
// ("Magic Brawler (Magic Lantern 0)"); the name alone without a note or when they are the same.
std::string WithFileNote(const std::string& name, const std::string& note) {
  if (note.empty() || note == name) return name;
  if (note.starts_with(name)) return note;
  auto letters = [](const std::string& text) {
    std::string out;
    for (char c : text) {
      if (c < '0' || c > '9') out += c;
    }
    return out;
  };
  return letters(note) == letters(name) ? note : name + " (" + note + ")";
}

// The entry a figure stands for: its file's own (SplitToys), else the catalog's.
const SkylanderInfo* SkyOfFile(const portal::FigureData& data,
                               const std::optional<std::filesystem::path>& path) {
  if (path) {
    std::lock_guard lock(g_file_skies_mutex);
    if (!g_file_skies.empty()) {
      auto it = g_file_skies.find(PathUtf8(path->lexically_normal()));
      if (it != g_file_skies.end()) return it->second;
    }
  }
  const SkylanderInfo* sky = portal::FindSkylander(portal::ReadFigureId(data), portal::ReadFigureVariant(data));
  if (!sky || sky->category != "Creation Crystals") return sky;
  return CrystalEntry(sky, portal::RealPortalBridge::UidOf(data));
}

// Items and sidekicks keep nothing on the figure (the details view's small panel, no backups).
bool HoldsNoProgress(const SkylanderInfo* sky) {
  return IsItem(sky) || (IsCompanion(sky) && GameCompanionKind() == CompanionKind::kSidekick);
}
// Whether an own file of it and a real toy's copy are two versions. Not where nothing is on the figure to choose between,
// and a creation crystal is told apart by its number already (Library::SplitToys).
bool KeepsSidesApart(const SkylanderInfo& sky) { return !HoldsNoProgress(&sky) && sky.category != "Creation Crystals"; }

// The figures the menu shows, as characters, versions and tabs: those of this PC's folder, or a co-op guest's own ones from
// the list and the data their side sent (SetGuest).
class Library {
 public:
  void Build(uint32_t user) {
    owned_.clear();
    by_path_.clear();
    characters_.clear();
    tabs_.clear();
    recent_.clear();
    ScanOwned();
    const std::vector<std::string> games = AllowedGames();
    // What the host hid of their figures says nothing about a guest's.
    const bool guest = FromGuest();
    const std::vector<std::string> shown = guest ? games : ShownGames(games);
    const std::string running_game = RunningGame();  // for OfferUnreleased
    // A guest's list is all there is: the menu can't make a file on their PC.
    const bool owned_only = guest || REXCVAR_GET(portal_menu_owned_only);
    // Asked for, a Skylander needs its toy, a Swapper both.
    const auto toy_there = [&](const SkylanderInfo* sky, const SkylanderInfo* bottom) {
      return IsItem(sky) || IsCompanion(sky) || (Owned(sky) && (!bottom || Owned(bottom)));
    };
    // A version is listed unless its game is hidden or, with "only my figures", neither of its
    // figures has a file.
    // Imaginators' toys only with a file: they carry 32 bytes in sector 0 (blocks 2 and 4) that the
    // game checks, and a blank figure, or a real dump with those two blocks zeroed, is "damaged"
    // (portal error reason 0; Air Strike, a Water crystal and a Bronze Mystery Chest, 2026-10-23).
    // The earlier games' figures have zeros there. The menu can't make such a toy, so only the
    // files there are of them (read from the real portal, docs/hybrid-portal.md) are offered.
    auto possible = [&](const SkylanderInfo* sky) {
      if (Contains(games, sky->game) && !Contains(shown, sky->game)) return false;
      return sky->game != "Imaginators" || Owned(sky);
    };
    auto listed = [&](const SkylanderInfo* sky, const SkylanderInfo* bottom) {
      return possible(sky) && (!owned_only || Owned(sky) || (bottom && Owned(bottom))) &&
             (!real_toys_only_ || toy_there(sky, bottom));
    };

    // Characters with all their versions (catalog order is release order). Figures from later
    // games count too when they carry the id of a character this game knows: the game goes by
    // the id, so "Eon's Elite Chop Chop" (id 30) plays as Chop Chop in Swap Force, while a
    // SuperChargers driver (own id) or a character new in a later game is unknown to it. They are
    // among a character's versions when the player has a file of them, or all of them with
    // portal_menu_later_versions, which adds their games' tabs too (portal::OffersVersion: "Version
    // 3 of 8" read as if Spyro's Adventure had eight Spyros; tne5 and the owner, 2026-12-24).
    const bool later_versions = REXCVAR_GET(portal_menu_later_versions);
    std::unordered_map<std::string, size_t> index;
    std::unordered_map<std::string, std::string> debut;  // character -> first game, unfiltered
    known_ids_.clear();
    std::vector<size_t> items;
    std::vector<std::string> playable;  // the run's characters this menu could put on (run::SetPlayable)
    std::vector<std::pair<std::string, std::string>> extras;  // its items, traps and crystals, as their cards name them
    // The catalog, each entry followed by the toys split off it (SplitToys) and the chase figures made as it
    // (portal::ChaseTwins, Core of Light #195: Spyro's Adventure's, versions of their character under their own name).
    std::unordered_map<const SkylanderInfo*, std::vector<const SkylanderInfo*>> twins;
    for (const SkylanderInfo& twin : portal::ChaseTwins()) {
      if (const SkylanderInfo* base = portal::ChaseTwinBase(twin)) twins[base].push_back(&twin);
    }
    // The one-off toys known by a file's name (a "Happy Birthday Ben" Starcast) only where such a file is: no menu
    // makes one.
    for (const SkylanderInfo& twin : portal::FileNameTwins()) {
      if (!Owned(&twin)) continue;
      if (const SkylanderInfo* base = portal::ChaseTwinBase(twin)) twins[base].push_back(&twin);
    }
    std::vector<const SkylanderInfo*> entries;
    // Chests of one kind share a card, as its versions (Core of Light #290): a split-off chest -> its catalog entry, and
    // that entry's card.
    std::unordered_map<const SkylanderInfo*, const SkylanderInfo*> split_from;
    std::unordered_map<const SkylanderInfo*, size_t> item_cards;
    const auto add_toy = [&](const SkylanderInfo* sky) {
      if (auto it = beside_.find(sky); it != beside_.end()) entries.push_back(it->second);
    };
    for (const SkylanderInfo& sky : portal::AllSkylanders()) {
      entries.push_back(&sky);
      add_toy(&sky);
      if (auto it = splits_.find(&sky); it != splits_.end()) {
        entries.insert(entries.end(), it->second.begin(), it->second.end());
        for (const SkylanderInfo* split : it->second) split_from.emplace(split, &sky);
      }
      if (auto it = twins.find(&sky); it != twins.end()) {
        for (const SkylanderInfo* twin : it->second) {
          entries.push_back(twin);
          add_toy(twin);
        }
      }
    }
    for (const SkylanderInfo* entry : entries) {
      const SkylanderInfo& sky = *entry;
      const bool game_allowed = std::find(games.begin(), games.end(), sky.game) != games.end();
      if (const std::string_view extra = portal::run::ExtraOf(sky); !extra.empty() && game_allowed && possible(&sky)) {
        extras.emplace_back(extra, IsItem(&sky) ? portal::ChestCardName(FigureName(sky)) : portal::run::ExtraName(extra, German()));
      }
      if (sky.category == "Items" && game_allowed) {
        if (guest || !listed(&sky, nullptr)) continue;  // magic items are the host's
        const auto from = split_from.find(&sky);
        const SkylanderInfo* kind = from == split_from.end() ? &sky : from->second;
        if (const auto [card, is_new] = item_cards.emplace(kind, characters_.size()); !is_new) {
          characters_[card->second].versions.push_back({&sky, nullptr});
          continue;
        }
        Character item;
        item.name = portal::DisplayName(sky.name);
        item.debut_game = sky.game;
        item.item = true;
        item.versions.push_back({&sky, nullptr});
        items.push_back(characters_.size());
        characters_.push_back(std::move(item));
        continue;
      }
      if (IsNintendoOnly(sky) && !REXCVAR_GET(portal_menu_nintendo)) continue;
      // Unreleased figures only where OfferUnreleased allows, as a version of the character with
      // their id (FavouriteName and FigureElement go by it): Instant Food Fight is listed under
      // Food Fight with the "Unreleased" badge (Core of Light #194).
      const bool unreleased = sky.category == "Unreleased";
      if (unreleased && !OfferUnreleased(sky, running_game, Owned(&sky) != nullptr)) continue;
      // Kinds the game can't read (sidekicks in Spyro's Adventure) aren't listed, and their ids
      // stay unknown, so a later game's figure with such an id isn't either.
      if ((!unreleased && !IsPlayableCategory(sky.category)) || IsHiddenCategory(sky.category)) {
        continue;
      }
      if (portal::GetSwapperHalf(sky) == SwapperHalf::kBottom) {
        // Bottoms belong to their swapper's character; only listed through it.
        if (game_allowed) known_ids_.emplace(sky.id, portal::FavouriteName(sky));
        // A guest puts on one figure at a time, so not both halves together (portal_rex/network_figures.h): each half
        // is a version of its own on the Swapper's card.
        if (!guest) continue;
      }
      // The character's name (menu_favourites.h: the favourites file keeps it, and Core of Light's
      // figure library takes the same).
      std::string name;
      if (game_allowed) {
        name = portal::FavouriteName(sky);
        known_ids_.emplace(sky.id, name);
      } else if (auto known = known_ids_.find(sky.id); known != known_ids_.end()) {
        name = known->second;  // a later game's version of a character this game knows
      } else {
        continue;
      }
      std::string title, favourite;
      if (std::string key = CrystalKey(sky); !key.empty()) {
        favourite = name;
        title = key.substr(kCrystalKey.size());
        name = std::move(key);
      }
      debut.emplace(name, sky.game);
      Version version{&sky, nullptr};
      if (!guest && portal::GetSwapperHalf(sky) == SwapperHalf::kTop) {
        version.bottom = portal::SwapperPartner(sky);
        // The toy's top with the toy's bottom, if that has an entry of its own.
        if (SideOf(&sky) == portal::FileSide::kToy) {
          if (auto it = beside_.find(version.bottom); it != beside_.end()) version.bottom = it->second;
        }
      }
      // A Nuzlocke run draws from everyone the menu can put on, and whoever is in it is listed, also with "only my
      // figures": a Skylander out of a pack without a file of it was in the run and nowhere to be found.
      if (possible(version.sky)) playable.emplace_back(portal::CharacterName(sky));
      const bool in_run = !guest && !real_toys_only_ && run::Nuzlocke() && portal::run::IsRunCharacter(sky) && !run::Hidden(sky);
      if (in_run ? !possible(version.sky) : !listed(version.sky, version.bottom)) continue;
      if (run::Hidden(sky)) continue;  // a Nuzlocke run shows only who is or was in it (the owner, 2026-12-22)
      if (!portal::OffersVersion(sky, Owned(version.sky) || Owned(version.bottom), running_game, later_versions)) continue;
      auto [it, inserted] = index.emplace(name, characters_.size());
      if (inserted) {
        Character character;
        character.name = name;
        character.title = std::move(title);
        character.favourite = std::move(favourite);
        character.element = portal::FigureElement(sky);
        character.debut_game = debut[name];
        // Not for a guest: whatever they pick goes on as their one figure, no builder and nothing beside it.
        character.swapper = !guest && portal::GetSwapperHalf(sky) == SwapperHalf::kTop;
        character.sidekick = !guest && IsCompanion(&sky);
        characters_.push_back(std::move(character));
      }
      characters_[it->second].versions.push_back(version);
      // Only the bottom is there twice: the same top with the toy's.
      if (version.bottom && SideOf(version.sky) == portal::FileSide::kOnly) {
        if (auto toy = beside_.find(version.bottom); toy != beside_.end()) {
          characters_[it->second].versions.push_back({version.sky, toy->second});
        }
      }
    }

    // Whoever is in a Nuzlocke run came in with every version above. "Only my figures" goes for them too: a player read
    // "Chrome Spyro" on Spyro's card without having one (2026-12-26).
    if (owned_only && !guest && !real_toys_only_ && run::Nuzlocke()) {
      for (Character& character : characters_) {
        if (character.item) continue;
        std::vector<bool> mine, fallen;
        for (const Version& version : character.versions) {
          mine.push_back(Owned(version.sky) || (version.bottom && Owned(version.bottom)));
          fallen.push_back(run::Fallen(*version.sky));
        }
        const std::vector<bool> list = portal::run::VersionsToList(mine, fallen);
        size_t at = 0;
        std::erase_if(character.versions, [&](const Version&) { return !list[at++]; });
      }
    }

    // Not from the shorter list of the toys at hand or a guest's: the run's draw is the same for every player.
    if (!real_toys_only_ && !guest) {
      run::SetPlayable(playable);
      run::SetExtras(extras);
    }

    if (!friend_title_.empty()) {
      BuildFriendTabs(user, games, shown, items);
      return;
    }

    // Recent first, then the favourites and one tab per game with every character that has a
    // version from that game (Drobot is in Spyro's Adventure with Series 1 and in Giants with
    // Series 2 and LightCore), grouped by element.
    if (!guest) {
      Tab recent;
      recent.title = T(Text::kRecent);
      recent.recent = true;
      tabs_.push_back(recent);
    }

    // The player's favourites (R3 / F on a game tab's card), grouped by element like a game tab.
    // The tab is only there while there is at least one. A guest's are the ones from their own PC.
    const std::optional<portal::GuestMarks> marks = NetworkGuestMarks(marks_slot_);
    favourites_ = guest && marks ? marks->favourites : portal::LoadFavourites(FavouritesPath(user));
    if (!guest) LoadVersions(user);
    std::vector<std::string> character_names;
    character_names.reserve(characters_.size());
    for (const Character& character : characters_) character_names.push_back(character.FavouriteKey());
    Tab favourite_tab;
    favourite_tab.title = T(Text::kFavourites);
    favourite_tab.favourites = true;
    for (size_t i : portal::FavouriteCharacters(character_names, favourites_)) {
      const Character& character = characters_[i];
      if (character.item) continue;
      auto e = std::find(favourite_tab.elements.begin(), favourite_tab.elements.end(),
                         character.element);
      if (e == favourite_tab.elements.end()) {
        favourite_tab.elements.push_back(character.element);
        favourite_tab.rows.emplace_back();
        e = favourite_tab.elements.end() - 1;
      }
      favourite_tab.rows[size_t(e - favourite_tab.elements.begin())].push_back(i);
    }
    if (!favourite_tab.rows.empty()) {
      std::vector<size_t> order(favourite_tab.elements.size());
      for (size_t i = 0; i < order.size(); ++i) order[i] = i;
      std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return ElementRank(favourite_tab.elements[a]) < ElementRank(favourite_tab.elements[b]);
      });
      Tab sorted;
      sorted.title = favourite_tab.title;
      sorted.favourites = true;
      for (size_t i : order) {
        sorted.elements.push_back(favourite_tab.elements[i]);
        sorted.rows.push_back(std::move(favourite_tab.rows[i]));
      }
      tabs_.insert(tabs_.end(), std::move(sorted));
    }

    // A guest's Recent is the one from their own PC. Each of its figures is one of their list; a Swapper needs both halves on,
    // and a guest puts on one figure at a time, so those are left out.
    if (guest && marks) {
      const auto add_own = [&](const portal::GuestMarkEntry& entry, bool is_pinned) {
        const SkylanderInfo* sky = entry.figures[1] < 0 ? GuestSky(entry.figures[0]) : nullptr;
        if (!sky || portal::GetSwapperHalf(*sky) != SwapperHalf::kNone || !known_ids_.contains(sky->id)) return;
        if (run::Nuzlocke() && run::Locked(*sky)) return;
        if (sky->category == "Unreleased" && !OfferUnreleased(*sky, running_game, true)) return;
        RecentEntry own;
        own.guest = entry;
        own.figures = {sky};
        own.pinned = is_pinned;
        recent_.push_back(std::move(own));
      };
      for (const portal::GuestMarkEntry& entry : marks->pinned) add_own(entry, true);
      for (const portal::GuestMarkEntry& entry : marks->recent) {
        if (std::find(marks->pinned.begin(), marks->pinned.end(), entry) == marks->pinned.end()) add_own(entry, false);
      }
      if (!recent_.empty()) {
        Tab recent;
        recent.title = T(Text::kRecent);
        recent.recent = true;
        tabs_.insert(tabs_.begin(), std::move(recent));
      }
    }
    std::vector<std::vector<std::filesystem::path>> pinned, played;
    if (!guest && marks_slot_ >= 0) {  // a guest without figures of their own
      const GuestSession& session = SessionOf(marks_slot_);
      for (const GuestPlay& play : session.pinned) pinned.push_back(play.paths);
      for (const GuestPlay& play : session.played) {
        if (!play.paths.empty()) played.push_back(play.paths);
      }
    } else if (!guest) {
      pinned = LoadEntries(ReadPinnedFrom(user));
      played = LoadRecentPaths(user);
    }
    auto add_recent = [&](const std::vector<std::filesystem::path>& paths, bool is_pinned) {
      RecentEntry entry;
      entry.pinned = is_pinned;
      for (const auto& path : paths) {
        auto it = by_path_.find(PathUtf8(path));
        if (it == by_path_.end() || !it->second->sky) continue;
        entry.paths.push_back(path);
        entry.figures.push_back(it->second->sky);
      }
      // One half of a Swapper is a toy, the other a file of the menu's: nothing to ask for.
      if (real_toys_only_ && entry.paths.size() != paths.size()) return;
      // An unreleased figure's file only where the list offers it (OfferUnreleased): its id is a
      // released character's that later games know, but most weren't tried with it.
      const bool unoffered =
          std::any_of(entry.figures.begin(), entry.figures.end(), [&](const SkylanderInfo* sky) {
            return sky->category == "Unreleased" && !OfferUnreleased(*sky, running_game, true);
          });
      const bool hidden = std::any_of(entry.figures.begin(), entry.figures.end(),
                                      [](const SkylanderInfo* sky) { return run::Nuzlocke() && run::Locked(*sky); });
      if (!entry.figures.empty() && !unoffered && !hidden && known_ids_.contains(entry.figures[0]->id)) {
        recent_.push_back(std::move(entry));
      }
    };
    for (const auto& paths : pinned) add_recent(paths, true);
    for (const auto& paths : played) {
      if (std::find(pinned.begin(), pinned.end(), paths) == pinned.end()) add_recent(paths, false);
    }
    // The game's own tabs, then (with later_versions) the later games that have a version of one
    // of its characters, in release order.
    std::vector<std::string> tab_games = shown;
    if (later_versions) {
      for (const SkylanderInfo& sky : portal::AllSkylanders()) {
        if (Contains(games, sky.game) || Contains(tab_games, sky.game)) continue;
        for (const Character& character : characters_) {
          if (!character.item && character.HasVersionFrom(sky.game)) {
            tab_games.emplace_back(sky.game);
            break;
          }
        }
      }
    }
    // With "only my figures", a character whose files are all from games without a tab here stands in the tab of its
    // first game, or in the first tab when that game is hidden: a Series 2 Spyro was nowhere to be found in Spyro's
    // Adventure, which plays it (evelynclover, 2026-12-23).
    const auto elsewhere = [&](const Character& character, const std::string& game) {
      return (owned_only || real_toys_only_) && game == (Contains(tab_games, character.debut_game) ? character.debut_game : tab_games.front()) &&
             std::none_of(tab_games.begin(), tab_games.end(), [&](const std::string& g) { return character.HasVersionFrom(g); });
    };
    for (const std::string& game : tab_games) {
      Tab tab;
      tab.title = game;
      for (size_t i = 0; i < characters_.size(); ++i) {
        if (characters_[i].item || !(characters_[i].HasVersionFrom(game) || elsewhere(characters_[i], game))) continue;
        auto e = std::find(tab.elements.begin(), tab.elements.end(), characters_[i].element);
        if (e == tab.elements.end()) {
          tab.elements.push_back(characters_[i].element);
          tab.rows.emplace_back();
          e = tab.elements.end() - 1;
        }
        tab.rows[size_t(e - tab.elements.begin())].push_back(i);
      }
      // Elements in the game's order; within one, the game's own kind (IsOwnKind), then the others
      // new in this game, then the returning ones; the sidekicks and Minis after them all, at the
      // bottom of the column in every tab. With portal_menu_owned_first the characters with an
      // owned version from this game come before the others, each group in that order.
      std::vector<size_t> order(tab.elements.size());
      for (size_t i = 0; i < order.size(); ++i) order[i] = i;
      std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return ElementRank(tab.elements[a]) < ElementRank(tab.elements[b]);
      });
      Tab sorted;
      sorted.title = tab.title;
      sorted.game = game;
      for (size_t i : order) {
        sorted.elements.push_back(tab.elements[i]);
        std::vector<size_t> chars = tab.rows[i];
        auto rank = [&](size_t c) {
          const Character& character = characters_[c];
          const bool later = REXCVAR_GET(portal_menu_owned_first) && !BestOwned(character, game) && !elsewhere(character, game);
          return (IsSmallOne(character) ? 8 : 0) + (later ? 4 : 0) +
                 (character.debut_game != game ? 2 : IsOwnKind(character) ? 0 : 1);
        };
        std::stable_sort(chars.begin(), chars.end(),
                         [&](size_t a, size_t b) { return rank(a) < rank(b); });
        // The group without an element (the traps) by their own elements, in the game's order,
        // the Kaos traps last (TrapTeamRecomp #13).
        if (tab.elements[i] == Element::kNone) {
          auto trap_rank = [&](size_t c) {
            return ElementRank(ElementOf(*characters_[c].versions.front().sky));
          };
          std::stable_sort(chars.begin(), chars.end(),
                           [&](size_t a, size_t b) { return trap_rank(a) < trap_rank(b); });
        }
        sorted.rows.push_back(std::move(chars));
      }
      // Imaginators' own toys come only with a file of them (listed() above): without any, its tab
      // stays and says why it is empty, instead of the game's newest toys just missing
      // (ImaginatorsRecomp #17).
      if (sorted.elements.empty() && game == "Imaginators" && Contains(games, game)) {
        sorted.empty_text = Text::kImaginatorsToysHint;
      }
      if (!sorted.elements.empty() || sorted.empty_text) tabs_.push_back(std::move(sorted));
    }

    AddAllTab(games);

    Tab item_tab = ItemTab(shown, items);
    if (menu_draw::NewLook()) {
      AddKinds(shown, item_tab);
    } else if (!item_tab.rows.empty()) {
      tabs_.push_back(std::move(item_tab));
    }
    // A guest none of whose figures may play now (a Nuzlocke run without any of them): the tab says so.
    if (guest && tabs_.empty()) {
      Tab none;
      none.title = T(Text::kGuestFigures);
      none.empty_text = Text::kGuestNone;
      tabs_.push_back(std::move(none));
    }
  }

  // The host's figures behind a co-op guest's own ones: every Skylander in one tab, with the traps, the vehicles and the
  // magic items as its other kinds (new look) or in a row and a tab of their own (classic). Never without a tab.
  void BuildFriendTabs(uint32_t user, const std::vector<std::string>& games, const std::vector<std::string>& shown,
                       const std::vector<size_t>& items) {
    favourites_.clear();
    LoadVersions(user);
    const Tab all = AllTab(friend_title_, games, !menu_draw::NewLook());
    Tab item_tab = ItemTab(shown, items);
    if (!menu_draw::NewLook()) {
      // The friend's Skylanders first: right behind the guest's own tabs, "Magic Items" would read as the guest's.
      tabs_.push_back(all);
      if (!item_tab.rows.empty()) tabs_.push_back(std::move(item_tab));
      return;
    }
    tabs_.push_back(all);
    AddKinds({}, item_tab);
    if (tabs_.empty()) tabs_.push_back(all);
  }

  // Magic items and adventure packs, one row per game.
  Tab ItemTab(const std::vector<std::string>& shown, const std::vector<size_t>& items) const {
    Tab item_tab;
    item_tab.title = T(Text::kItems);
    item_tab.items = true;
    item_tab.titled = true;
    for (const std::string& game : shown) {
      std::vector<size_t> row;
      for (size_t i : items) {
        if (characters_[i].debut_game == game) row.push_back(i);
      }
      if (row.empty()) continue;
      // The adventure packs behind the magic items: they are there for the level they open (the owner, 2026-12-22). The
      // battle packs last.
      const auto section = [&](size_t i) { return ItemSection(characters_[i].versions.front().sky->id); };
      std::stable_sort(row.begin(), row.end(), [&](size_t a, size_t b) { return section(a) < section(b); });
      const auto begin_of = [&](int s) {
        return size_t(std::count_if(row.begin(), row.end(), [&](size_t i) { return section(i) < s; }));
      };
      item_tab.packs_from.push_back(begin_of(1));
      item_tab.battle_from.push_back(begin_of(2));
      item_tab.row_titles.emplace_back(GameShortName(game));
      item_tab.rows.push_back(std::move(row));
    }
    return item_tab;
  }

  // New look (the owner's design, 2026-12-22): behind each game's Skylanders its magic items, vehicles and traps as tabs
  // of the same title, and all of them behind "All"; the favourites are split the same way. Vehicles, traps and
  // Imaginators' creation crystals leave the Skylanders' columns and get their own, by their element.
  void AddKinds(const std::vector<std::string>& shown, const Tab& items) {
    const auto kind_of = [&](size_t i) {
      const Character& character = characters_[i];
      if (character.item) return Kind::kItems;
      const std::string_view category = character.versions.front().sky->category;
      if (category == "Traps") return Kind::kTraps;
      // By their ids too: the unreleased crystals ("Corrupted Air Acorn 1") lay among the Skylanders.
      const uint16_t id = character.versions.front().sky->id;
      if (category == "Creation Crystals" || (id >= 680 && id <= 699)) return Kind::kCrystals;
      // Only where they tag along; from Trap Team on they are Minis to play as (GameCompanionKind).
      if (character.sidekick && GameCompanionKind() == CompanionKind::kSidekick) return Kind::kSidekicks;
      return category == "Vehicles" || category == "Vehicle Variants" ? Kind::kVehicles : Kind::kSkylanders;
    };
    const auto columns = [&](Tab& tab, const std::vector<size_t>& chars) {
      for (size_t i : chars) {
        const Element element = ElementOf(*characters_[i].versions.front().sky);
        auto e = std::find_if(tab.elements.begin(), tab.elements.end(),
                              [&](Element other) { return ElementRank(other) >= ElementRank(element); });
        const size_t at = size_t(e - tab.elements.begin());
        if (e == tab.elements.end() || *e != element) {
          tab.elements.insert(e, element);
          tab.rows.insert(tab.rows.begin() + at, std::vector<size_t>{});
        }
        tab.rows[at].push_back(i);
      }
    };
    std::vector<Tab> out;
    const auto add_items = [&](const Tab& like, const std::vector<size_t>& rows, const std::vector<size_t>& sidekicks) {
      Tab tab;
      tab.title = like.title;
      tab.game = like.game;
      tab.all = like.all;
      tab.kind = Kind::kItems;
      tab.items = tab.titled = true;
      std::vector<size_t> chars = sidekicks, packs, battle;
      tab.sidekicks = sidekicks.size();
      for (size_t row : rows) {
        const std::vector<size_t>& from = items.rows[row];
        const auto split = from.begin() + std::ptrdiff_t(items.packs_from[row]);
        const auto fight = from.begin() + std::ptrdiff_t(items.battle_from[row]);
        chars.insert(chars.end(), from.begin(), split);
        packs.insert(packs.end(), split, fight);
        battle.insert(battle.end(), fight, from.end());
      }
      tab.packs_from.push_back(chars.size());
      chars.insert(chars.end(), packs.begin(), packs.end());
      tab.battle_from.push_back(chars.size());
      chars.insert(chars.end(), battle.begin(), battle.end());
      if (chars.empty()) return;
      tab.rows.push_back(std::move(chars));
      tab.row_titles.emplace_back();
      out.push_back(std::move(tab));
    };
    const auto item_rows = [&](std::string_view game) {
      std::vector<size_t> rows;
      for (size_t r = 0; r < items.rows.size(); ++r) {
        if (game.empty() || items.row_titles[r] == GameShortName(game)) rows.push_back(r);
      }
      return rows;
    };
    // A game whose Skylanders aren't listed (only figures the player has) still has its magic items.
    for (const std::string& game : shown) {
      if (item_rows(game).empty() ||
          std::any_of(tabs_.begin(), tabs_.end(), [&](const Tab& tab) { return tab.game == game; })) {
        continue;
      }
      Tab tab;
      tab.title = tab.game = game;
      tabs_.push_back(std::move(tab));
    }
    for (Tab& tab : tabs_) {
      if (tab.game.empty() && !tab.all && !tab.favourites) {
        out.push_back(std::move(tab));
        continue;
      }
      std::array<std::vector<size_t>, 6> kinds;  // by Kind, without the Skylanders and the magic items
      for (size_t e = 0; e < tab.rows.size();) {
        std::vector<size_t> stay;
        for (size_t i : tab.rows[e]) {
          const Kind kind = kind_of(i);
          (kind == Kind::kSkylanders ? stay : kinds[size_t(kind)]).push_back(i);
        }
        tab.rows[e] = std::move(stay);
        if (!tab.rows[e].empty()) {
          ++e;
          continue;
        }
        tab.rows.erase(tab.rows.begin() + std::ptrdiff_t(e));
        tab.elements.erase(tab.elements.begin() + std::ptrdiff_t(e));
      }
      // Without the items the last column may hold only what has no element (Giants' Debug Minion): it goes to the end of
      // the column before it, not under a symbol of its own.
      if (tab.elements.size() > 1 && tab.elements.back() == Element::kNone) {
        const std::vector<size_t> rest = std::move(tab.rows.back());
        tab.rows.pop_back();
        tab.elements.pop_back();
        tab.rows.back().insert(tab.rows.back().end(), rest.begin(), rest.end());
      }
      if (tab.all) {
        // "All" is made without the vehicles and traps (AddAllTab).
        for (size_t i = 0; i < characters_.size(); ++i) {
          const Kind kind = kind_of(i);
          if (kind == Kind::kVehicles || kind == Kind::kTraps) kinds[size_t(kind)].push_back(i);
        }
      }
      const Tab like = tab;
      if (!tab.rows.empty() || tab.empty_text) out.push_back(std::move(tab));
      const auto add_kind = [&](Kind kind) {
        if (kinds[size_t(kind)].empty()) return;
        Tab own;
        own.title = like.title;
        own.game = like.game;
        own.all = like.all;
        own.favourites = like.favourites;
        own.kind = kind;
        columns(own, kinds[size_t(kind)]);
        out.push_back(std::move(own));
      };
      // A magic item can't be a favourite, a sidekick can.
      if (like.favourites) add_kind(Kind::kSidekicks);
      else add_items(like, item_rows(like.game), kinds[size_t(Kind::kSidekicks)]);
      add_kind(Kind::kCrystals);
      add_kind(Kind::kVehicles);
      add_kind(Kind::kTraps);
    }
    tabs_ = std::move(out);
  }

  // The tabs of the same title around `tab`: a game's kinds.
  std::pair<size_t, size_t> KindsOf(size_t tab) const {
    size_t from = tab, to = tab + 1;
    while (from > 0 && tabs_[from - 1].title == tabs_[tab].title) --from;
    while (to < tabs_.size() && tabs_[to].title == tabs_[tab].title) ++to;
    return {from, to};
  }

  // Every Skylander of the game tabs in one tab before them (twiztedgh on Discord, 2026-12-21): a row per element, in it
  // by the game the character first came out in, one card per character with all its versions. No traps or vehicles, they
  // have their own tab where the game takes them. With a single game tab (Spyro's Adventure) it would be the same list
  // twice, so it isn't there.
  void AddAllTab(const std::vector<std::string>& games) {
    size_t first = tabs_.size(), game_tabs = 0;
    for (size_t t = 0; t < tabs_.size(); ++t) {
      if (tabs_[t].game.empty()) continue;
      first = std::min(first, t);
      if (!tabs_[t].rows.empty()) ++game_tabs;
    }
    if (game_tabs < 2) return;
    Tab tab = AllTab(T(Text::kAllTab), games, false);
    if (!tab.rows.empty()) tabs_.insert(tabs_.begin() + first, std::move(tab));
  }

  // Every Skylander, a row per element; with `companions` the traps and vehicles too.
  Tab AllTab(std::string title, const std::vector<std::string>& games, bool companions) const {
    std::vector<size_t> chars;
    for (size_t i = 0; i < characters_.size(); ++i) {
      const Character& character = characters_[i];
      if (character.item) continue;
      const std::string_view category = character.versions.front().sky->category;
      if (!companions && (category == "Traps" || category == "Vehicles" || category == "Vehicle Variants")) continue;
      chars.push_back(i);
    }
    const auto debut = [&](size_t i) {
      return std::find(games.begin(), games.end(), characters_[i].debut_game) - games.begin();
    };
    std::stable_sort(chars.begin(), chars.end(), [&](size_t a, size_t b) {
      const auto element_a = ElementRank(characters_[a].element), element_b = ElementRank(characters_[b].element);
      if (element_a != element_b) return element_a < element_b;
      const bool small_a = IsSmallOne(characters_[a]), small_b = IsSmallOne(characters_[b]);
      return small_a != small_b ? small_b : debut(a) < debut(b);
    });
    Tab tab;
    tab.title = std::move(title);
    tab.all = true;
    for (size_t i : chars) {
      if (tab.elements.empty() || tab.elements.back() != characters_[i].element) {
        tab.elements.push_back(characters_[i].element);
        tab.rows.emplace_back();
      }
      tab.rows.back().push_back(i);
    }
    return tab;
  }

  // The character a figure plays as in this game ("Chop Chop" for Eon's Elite Chop Chop, the
  // swapper's name for either half); empty for items and figures the game doesn't know.
  // A crystal: its card's key, from the figure's own data when the caller has it (a placed figure: the folder's file of
  // that crystal may be another Imaginator's, or there is none for a real toy's copy; code review 2026-12-15).
  std::string CharacterOf(const SkylanderInfo& sky, const std::optional<portal::FigureData>& data = std::nullopt) const {
    if (std::string key = CrystalKey(sky, data); !key.empty()) return key;
    auto it = known_ids_.find(sky.id);
    return it == known_ids_.end() ? std::string() : it->second;
  }

  // The kind of toy its game is named after or came with: Giants, Swappers, Trap Masters, SuperChargers, Senseis.
  static bool IsOwnKind(const Character& character) {
    if (portal::GetSwapperHalf(*character.versions.front().sky) != SwapperHalf::kNone) return true;
    const std::string_view category = character.versions.front().sky->category;
    return category == "Giants" || category == "Trap Masters" || category == "SuperChargers" || category == "Senseis" ||
           category == "Villain Senseis";
  }

  // A sidekick or a Mini, the same toy under two names (figure_info.h).
  static bool IsSmallOne(const Character& character) {
    const std::string_view category = character.versions.front().sky->category;
    return category == "Sidekicks" || category == "Minis";
  }

  // The game's companions (its traps or vehicles) as a tab of their own, a row per element, for
  // when the game asks for one (CompanionRequest). Its index; nullopt where the companions are
  // sidekicks or there are none.
  std::optional<size_t> AddCompanionTab() {
    const CompanionKind kind = GameCompanionKind();
    if (kind == CompanionKind::kSidekick) return std::nullopt;
    // Traps by element; vehicles by terrain, as the game asks for them ("Bitte platziere ein
    // Landfahrzeug"), named by the game's trait ("Landfahrzeug", SetFigureTraitProvider).
    const bool by_terrain = kind == CompanionKind::kVehicle;
    Tab tab;
    tab.title = T(kind == CompanionKind::kTrap ? Text::kTrapsTab : Text::kVehiclesTab);
    tab.titled = by_terrain;
    std::vector<std::string> keys;
    for (size_t i = 0; i < characters_.size(); ++i) {
      const Character& character = characters_[i];
      if (!character.sidekick || character.versions.empty()) continue;
      const Element element = character.element != Element::kNone
                                  ? character.element
                                  : ElementOf(*character.versions.front().sky);
      std::string key(ElementLabel(element));
      if (by_terrain) {
        const std::optional<FigureTrait> trait = TraitOf(character.versions.front().sky);
        key = trait ? trait->name : std::string("?");
      }
      auto k = std::find(keys.begin(), keys.end(), key);
      if (k == keys.end()) {
        keys.push_back(key);
        tab.elements.push_back(by_terrain ? Element::kNone : element);
        tab.rows.emplace_back();
        k = keys.end() - 1;
      }
      tab.rows[size_t(k - keys.begin())].push_back(i);
    }
    if (tab.rows.empty()) return std::nullopt;
    // Rows in the game's element order (by name for terrains), cards by element within a row.
    std::vector<size_t> order(tab.rows.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
      return by_terrain ? keys[a] < keys[b] : ElementRank(tab.elements[a]) < ElementRank(tab.elements[b]);
    });
    auto element_of = [&](size_t c) {
      const Character& character = characters_[c];
      return character.element != Element::kNone ? character.element
                                                 : ElementOf(*character.versions.front().sky);
    };
    Tab sorted;
    sorted.title = tab.title;
    sorted.titled = tab.titled;
    for (size_t i : order) {
      std::vector<size_t> row = std::move(tab.rows[i]);
      std::stable_sort(row.begin(), row.end(), [&](size_t a, size_t b) {
        return ElementRank(element_of(a)) < ElementRank(element_of(b));
      });
      sorted.elements.push_back(tab.elements[i]);
      if (by_terrain) sorted.row_titles.push_back(keys[i]);
      sorted.rows.push_back(std::move(row));
    }
    tabs_.push_back(std::move(sorted));
    return tabs_.size() - 1;
  }

  const std::vector<Tab>& tabs() const { return tabs_; }

  // For the next Build: the figures of the co-op guest in slot `guest` (their add-on's list) in place of the folder's.
  void SetGuest(int guest, std::vector<portal::NetworkGuestFigure> list) {
    guest_slot_ = guest;
    guest_list_ = std::move(list);
  }
  bool FromGuest() const { return guest_slot_ >= 0; }
  // For the next Build, in both libraries of a guest's menu: the favourites and picked versions are that guest's own ones
  // from home where they came (NetworkGuestMarks), and what changes goes there. Without them they have files of their own here,
  // and what they played and pinned is only remembered (SessionOf): nothing goes into the lists of this PC's players.
  void SetMarksOf(int guest) { marks_slot_ = guest; }
  // For the next Build: one tab of this title instead of the usual ones (BuildFriendTabs).
  void SetFriendTitle(std::string title) { friend_title_ = std::move(title); }
  bool FromFriend() const { return !friend_title_.empty(); }
  // How many of the guest's figures this game knows (its own characters and the later games' versions of them).
  size_t GuestCount() const {
    return size_t(std::count_if(storage_.begin(), storage_.end(),
                                [&](const OwnedFigure& figure) { return figure.guest && known_ids_.contains(figure.id); }));
  }
  // The entry of the guest's figure at this place in their list, or nullptr.
  const SkylanderInfo* GuestSky(int32_t index) const {
    const auto it = std::find_if(storage_.begin(), storage_.end(),
                                 [&](const OwnedFigure& figure) { return figure.guest && figure.guest->index == index; });
    return it == storage_.end() ? nullptr : it->sky;
  }
  // What the guest's figures hold comes after the list, one by one, and changes while one is played: those that hadn't
  // come yet are read again, and `shown` and `on` (places in the list) anyway. True when an Imaginator's name came or
  // changed: the cards go by it, so the library is to be built again.
  bool RefreshGuest(int32_t shown, int32_t on) {
    bool changed = false, named = false;
    for (OwnedFigure& figure : storage_) {
      if (figure.held && figure.guest->index != shown && figure.guest->index != on) continue;
      const auto data = NetworkGuestFigureData(guest_slot_, *figure.guest);
      if (!data) continue;
      const std::string before = figure.stats ? figure.stats->nickname : std::string();
      ReadHeld(figure, *data);
      changed = true;
      named |= figure.sky->category == "Creation Crystals" && before != (figure.stats ? figure.stats->nickname : std::string());
    }
    if (changed) IndexGuest();
    return named;
  }
  std::filesystem::path FavouritesPath(uint32_t user) const {
    return marks_slot_ >= 0 ? GuestFavouritesFile(marks_slot_) : FavouritesFile(user);
  }
  const std::vector<Character>& characters() const { return characters_; }

  // The index of the character (or item) a figure is a version of.
  std::optional<size_t> CharacterIndex(const SkylanderInfo* sky) const {
    if (!sky) return std::nullopt;
    for (size_t i = 0; i < characters_.size(); ++i) {
      for (const Version& v : characters_[i].versions) {
        if (v.sky == sky || v.bottom == sky) return i;
      }
    }
    return std::nullopt;
  }
  const std::vector<RecentEntry>& recent() const { return recent_; }

  // Whether this character is one of the player's favourites (FavouritesFile).
  bool IsFavourite(std::string_view name) const { return portal::HasFavourite(favourites_, name); }

  // The version the player picked for a character, by its catalog name; empty when none was.
  std::string PickedVersion(std::string_view name) const { return portal::PickedVersion(versions_, name); }
  void PickVersion(uint32_t user, std::string_view name, std::string_view version) {
    if (PickedVersion(name) == version) return;
    portal::SetPickedVersion(versions_, name, version);
    if (NetworkGuestMarks(marks_slot_)) {
      ChangeNetworkGuestMarks(marks_slot_, {portal::GuestMarkKind::kVersion, {}, std::string(name) + "\t" + std::string(version)});
    } else {
      portal::SaveFavourites(VersionsFile(user, marks_slot_), versions_);
    }
  }
  // R3 / F on a card of these figures: the character is a favourite, or no longer one.
  void ToggleFavouriteOf(uint32_t user, const std::string& name) const {
    if (const auto marks = FromGuest() ? NetworkGuestMarks(marks_slot_) : std::nullopt) {
      const bool is = portal::HasFavourite(marks->favourites, name);
      ChangeNetworkGuestMarks(marks_slot_, {is ? portal::GuestMarkKind::kNoFavourite : portal::GuestMarkKind::kFavourite, {}, name});
    } else {
      ToggleFavourite(FavouritesPath(user), name);
    }
  }

  const OwnedFigure* Owned(const SkylanderInfo* sky) const {
    if (!sky) return nullptr;
    // A chase twin is owned by a file of its name only, not by every file of its base figure (SplitToys).
    if (g_split_set.contains(sky) || portal::IsChaseTwin(sky)) {
      auto it = split_owned_.find(sky);
      return it == split_owned_.end() ? nullptr : &it->second;
    }
    auto it = owned_.find(Key(*sky));
    return it == owned_.end() ? nullptr : &it->second;
  }

  // Whether this entry is the player's own file, the copy of a real toy beside it (SplitToys), or the only one.
  portal::FileSide SideOf(const SkylanderInfo* sky) const {
    if (beside_.contains(sky)) return portal::FileSide::kOwn;
    const auto base = beside_.find(ToyBase(sky));
    return base != beside_.end() && base->second == sky ? portal::FileSide::kToy : portal::FileSide::kOnly;
  }

  // The player's trap file, of any shape of the villain's element, that holds `villain`: the one played last, or
  // nullptr (Core of Light discussion #79: the villain list places the player's own catch, as the game left it). By
  // the file's own id (the trap ids 210-220 are only traps'), so a shape the catalog doesn't know counts too (review).
  const OwnedFigure* TrapHolding(const portal::TrapVillain& villain) const {
    const OwnedFigure* best = nullptr;
    for (const OwnedFigure& figure : storage_) {
      if (figure.id != villain.trap_id || !figure.trap) continue;
      if (figure.trap->villain_id != villain.id || figure.trap->variant != villain.variant) continue;
      if (!best || figure.mtime > best->mtime) best = &figure;
    }
    return best;
  }

  // A creation crystal's card: the Imaginator made on it, under the name the player gave it in the game (Core of
  // Light #247: every crystal of one kind was a version on one card, named by a figure pack's file, "Air Lantern 0").
  // Empty for a blank crystal, one without a file, and every other figure: those keep the catalog's card. Two
  // Imaginators of the same name share a card, as versions told apart by their files' names (SplitNote). The key starts
  // with kCrystalKey, which no catalog name does, so an Imaginator called "Spyro" gets a card of its own, not a version
  // on Spyro's (code review 2026-12-15); the card shows the nickname (Character::title). With data (a placed figure) the
  // nickname comes from it, else from the folder's file of this catalog entry.
  static constexpr std::string_view kCrystalKey = "\x01" "crystal:";  // two literals: \x01c would be one hex escape
  std::string CrystalKey(const SkylanderInfo& sky, const std::optional<portal::FigureData>& data = std::nullopt) const {
    if (sky.category != "Creation Crystals") return {};
    std::string nickname;
    if (data) {
      if (const auto stats = portal::ParseFigureStats(*data)) nickname = stats->nickname;
    } else if (const OwnedFigure* owned = Owned(&sky); owned && owned->stats) {
      nickname = owned->stats->nickname;
    }
    return nickname.empty() ? std::string() : std::string(kCrystalKey) + nickname;
  }

  // For a toy that has others of its kind (SplitToys): its file's name, to tell them apart
  // ("Fire Acorn 1"); empty for every other figure. The same for two files of one kind in a guest's list.
  std::string SplitNote(const SkylanderInfo* sky) const {
    // A real toy's copy beside the own file has its note already (ShownName).
    if (!sky || ToyBase(sky) || !(g_split_set.contains(sky) || splits_.contains(sky))) return {};
    const OwnedFigure* owned = Owned(sky);
    if (owned && owned->guest) return owned->guest->name;
    return owned ? PathUtf8(owned->path.stem()) : std::string();
  }

  const OwnedFigure* OwnedAt(const std::filesystem::path& path) const {
    auto it = by_path_.find(PathUtf8(path));
    return it == by_path_.end() ? nullptr : it->second;
  }

  // The version played last, if any version (from `game`, if given) is owned.
  const OwnedFigure* BestOwned(const Character& character, std::string_view game = {}) const {
    const OwnedFigure* best = nullptr;
    for (const Version& v : character.versions) {
      if (!game.empty() && v.sky->game != game) continue;
      for (const SkylanderInfo* sky : {v.sky, v.bottom}) {
        const OwnedFigure* owned = Owned(sky);
        if (owned && (!best || owned->mtime > best->mtime)) best = owned;
      }
    }
    return best;
  }

  // Finds the tab, element and position of the character a figure belongs to, in the tab of the
  // figure's own game if it is listed there, in the "All" tab only when no other has it.
  bool Locate(const SkylanderInfo* sky, size_t& tab, size_t& element, size_t& position) const {
    std::vector<size_t> order;
    for (size_t t = 0; t < tabs_.size(); ++t) {
      if (tabs_[t].game == sky->game) order.insert(order.begin(), t);
      else order.push_back(t);
    }
    std::stable_partition(order.begin(), order.end(), [&](size_t t) { return !tabs_[t].all; });
    // The favourites after the games' tabs: a figure whose own game has no tab is in another game's too.
    std::stable_partition(order.begin(), order.end(), [&](size_t t) { return !tabs_[t].all && !tabs_[t].favourites; });
    for (size_t t : order) {
      for (size_t e = 0; e < tabs_[t].rows.size(); ++e) {
        const auto& chars = tabs_[t].rows[e];
        for (size_t p = 0; p < chars.size(); ++p) {
          for (const Version& v : characters_[chars[p]].versions) {
            if (v.sky == sky || v.bottom == sky) {
              tab = t;
              element = e;
              position = p;
              return true;
            }
          }
        }
      }
    }
    return false;
  }

  // All files anew (a restored figure shares its progress again: every version may show something else).
  void Rescan() { ScanOwned(); }
  // A figure file changed on disk (a backup put back from the details view): read again, so the
  // cards, the preview and the details view show what it holds now.
  void Reload(const std::filesystem::path& path) {
    const std::optional<portal::FigureData> data = portal::LoadFigureFile(path);
    if (!data) return;
    for (OwnedFigure& figure : storage_) {
      if (figure.path == path) Read(figure, *data);
    }
    IndexOwned();
  }

  // The files other players have on, for the next Build.
  void SetOthersFiles(std::vector<std::filesystem::path> files) { others_files_ = std::move(files); }

  // For the next Build: of the Skylanders only the toys that stood on the real portal once (portal/figure_wish.h).
  void SetRealToysOnly(bool only) { real_toys_only_ = only; }
  // What the toy with this serial number is, or nullptr.
  const SkylanderInfo* SkyOfToy(uint32_t uid) const {
    const auto it = std::ranges::find(storage_, uid, &OwnedFigure::uid);
    return !uid || it == storage_.end() ? nullptr : it->sky;
  }

 private:
  void LoadVersions(uint32_t user) {
    const std::optional<portal::GuestMarks> marks = NetworkGuestMarks(marks_slot_);
    versions_ = marks ? marks->versions : portal::LoadFavourites(VersionsFile(user, marks_slot_));
  }

  bool OthersHave(const std::filesystem::path& path) const {
    return std::find(others_files_.begin(), others_files_.end(), path) != others_files_.end();
  }

  static void Read(OwnedFigure& figure, const portal::FigureData& data) {
    std::error_code ec;
    figure.id = portal::ReadFigureId(data);
    figure.variant = portal::ReadFigureVariant(data);
    figure.catalog = portal::FindSkylander(figure.id, figure.variant);
    figure.sky = figure.catalog;
    figure.uid = portal::RealPortalBridge::UidOf(data);
    figure.stats = portal::ParseFigureStats(data);
    figure.played = HoldsProgress(figure.stats);
    figure.trap = portal::ReadTrapVillain(data);
    figure.mtime = std::filesystem::last_write_time(figure.path, ec);
  }

  // What a guest's figure holds. The time only orders the versions on a card, as the files' times do for the host's.
  static void ReadHeld(OwnedFigure& figure, const portal::FigureData& data) {
    figure.uid = portal::RealPortalBridge::UidOf(data);
    figure.stats = portal::ParseFigureStats(data);
    figure.played = HoldsProgress(figure.stats);
    figure.trap = portal::ReadTrapVillain(data);
    figure.mtime = std::filesystem::file_time_type(std::filesystem::file_time_type::duration(portal::PlayedOrder(figure.stats)));
    figure.held = true;
  }

  void ScanGuest() {
    std::vector<OwnedFigure> all;
    splits_.clear();
    beside_.clear();
    for (const portal::GuestLibraryFigure& listed : portal::GuestLibraryOf(guest_list_)) {
      OwnedFigure figure;
      figure.id = listed.figure.id;
      figure.variant = listed.figure.variant;
      figure.catalog = listed.sky;
      figure.sky = GuestEntry(guest_slot_, *listed.sky, listed.copy);
      figure.guest = listed.figure;
      figure.held = false;
      if (figure.sky != listed.sky) {
        // Behind the catalog's entry (Build); a chase figure's second file behind its base's, as the first.
        const SkylanderInfo* base = portal::IsChaseTwin(listed.sky) ? portal::ChaseTwinBase(*listed.sky) : nullptr;
        splits_[base ? base : listed.sky].push_back(figure.sky);
      }
      if (const auto data = NetworkGuestFigureData(guest_slot_, listed.figure)) ReadHeld(figure, *data);
      all.push_back(std::move(figure));
    }
    storage_ = std::move(all);
    IndexGuest();
  }

  // Every figure of the list has an entry of its own (GuestEntry). None of the globals about the host's files change.
  void IndexGuest() {
    owned_.clear();
    split_owned_.clear();
    by_path_.clear();
    for (const OwnedFigure& figure : storage_) {
      if (g_split_set.contains(figure.sky) || portal::IsChaseTwin(figure.sky)) {
        split_owned_[figure.sky] = figure;
      } else {
        owned_[Key(*figure.sky)] = figure;
      }
      if (figure.sky->category != "Creation Crystals") continue;
      const std::string nickname = figure.stats ? figure.stats->nickname : std::string();
      if (nickname.empty()) {
        g_imaginator_names.erase(figure.sky);
      } else {
        g_imaginator_names[figure.sky] = nickname;
      }
    }
  }

  void ScanOwned() {
    if (FromGuest()) {
      ScanGuest();
      return;
    }
    const auto start = std::chrono::steady_clock::now();
    std::vector<OwnedFigure> all;
    const bool shared = SharedProgressOn();
    std::vector<portal::SharedView> views;  // one for each of `all`
    size_t files = 0, unreadable = 0, unknown = 0;
    for (const portal::FigureCatalogEntry& entry : portal::ScanFigureCatalog(FiguresDir())) {
      std::optional<portal::FigureData> data = portal::LoadFigureFileKept(entry.path, entry.mtime, entry.size);
      ++files;
      if (!data) {
        ++unreadable;
        continue;
      }
      OwnedFigure figure;
      Read(figure, *data);
      if (!figure.sky) ++unknown;
      figure.path = entry.path;
      figure.mtime = entry.mtime;
      if (real_toys_only_ && figure.catalog && !IsItem(figure.catalog) && !IsCompanion(figure.catalog) &&
          !portal::IsRealToyFile(entry.path, FiguresDir())) {
        continue;
      }
      all.push_back(std::move(figure));
      if (shared) views.push_back({entry.path, *data});
    }
    // Shared progress: every version with the level, gold and upgrades it gets as it goes on (ShareBeforePlacing).
    portal::ShowShared(views, FiguresDir());
    for (size_t i = 0; i < views.size(); ++i) {
      if (views[i].changed) all[i].stats = portal::ParseFigureStats(views[i].data);
    }
    storage_ = std::move(all);
    IndexOwned();
    // A figure that isn't offered although its file is there (Core of Light #369): the log says whether the file was read.
    static std::array<size_t, 3> told{SIZE_MAX, SIZE_MAX, SIZE_MAX};
    if (const std::array<size_t, 3> now{files, unreadable, unknown}; now != told) {
      told = now;
      REXLOG_INFO("Portal menu: {} figure files in the folder, {} can't be read, {} are of no figure I know", files, unreadable,
                  unknown);
    }
    if (const auto took = std::chrono::steady_clock::now() - start; took > std::chrono::milliseconds(300)) {
      REXLOG_INFO("Portal menu: reading {} figure files took {} ms", storage_.size(),
                  std::chrono::duration_cast<std::chrono::milliseconds>(took).count());
    }
  }

  void IndexOwned() {
    owned_.clear();
    split_owned_.clear();
    by_path_.clear();
    SplitToys();
    for (const OwnedFigure& figure : storage_) {
      by_path_[PathUtf8(figure.path)] = &figure;
      if (!figure.sky) continue;
      // With several files for one figure, the one played last stands for it; one that another player has on only when
      // there is no other.
      const auto better = [this](const OwnedFigure& a, const OwnedFigure& b) {
        const bool a_free = !OthersHave(a.path), b_free = !OthersHave(b.path);
        return a_free != b_free ? a_free : a.mtime > b.mtime;
      };
      if (figure.sky != figure.catalog) {
        auto it = split_owned_.find(figure.sky);
        if (it == split_owned_.end() || better(figure, it->second)) split_owned_[figure.sky] = figure;
        continue;
      }
      auto it = owned_.find(Key(*figure.sky));
      if (it == owned_.end() || better(figure, it->second)) owned_[Key(*figure.sky)] = figure;
    }
    std::erase_if(g_imaginator_names, [](const auto& named) { return !g_guest_entry_set.contains(named.first); });
    g_imaginator_pictures.clear();
    for (const OwnedFigure& figure : storage_) {
      if (!figure.sky || figure.sky->category != "Creation Crystals") continue;
      const OwnedFigure* owned = Owned(figure.sky);
      if (!owned) continue;
      const std::string nickname = owned->stats ? owned->stats->nickname : std::string();
      if (!nickname.empty()) g_imaginator_names[figure.sky] = nickname;
      ImaginatorPicture picture{portal::FindImaginatorPicture(FiguresDir(), owned->path, nickname, owned->uid)};
      if (picture.file.empty()) continue;
      std::error_code ec;
      picture.time = std::filesystem::last_write_time(picture.file, ec);
      g_imaginator_pictures[figure.sky] = std::move(picture);
    }
  }

  // Imaginators' creation crystals and chests are each a toy of its own (a crystal holds the
  // Imaginator made on it), and a dump pack has several of one kind ("Fire Acorn 0", "Fire Acorn
  // 1", ...): one catalog entry, other UIDs. With one card per entry the menu showed only the one
  // played last (ImaginatorsRecomp #18). The first UID by file name keeps the catalog's entry; each
  // other UID gets a copy of it, a version of its own on the crystal's or the chest's card (Core of Light #290: chests
  // had a card each).
  // Files with one UID are copies of one toy and stay one, as for every other figure.
  static bool SplitKind(const SkylanderInfo& sky) {
    return sky.game == "Imaginators" &&
           (sky.category == "Creation Crystals" || (sky.category == "Items" && sky.id == portal::kChestId));
  }

  void SplitToys() {
    splits_.clear();
    std::vector<OwnedFigure*> toys;
    for (OwnedFigure& figure : storage_) {
      figure.sky = figure.catalog;
      if (figure.sky && SplitKind(*figure.sky)) toys.push_back(&figure);
    }
    std::sort(toys.begin(), toys.end(),
              [](const OwnedFigure* a, const OwnedFigure* b) { return a->path < b->path; });
    std::unordered_map<const SkylanderInfo*, uint32_t> first_uid;  // catalog entry -> its UID
    std::unordered_map<std::string, const SkylanderInfo*> file_skies;
    // A file named like one of Spyro's Adventure's chase figures and holding its data is that figure (Core of Light
    // #195: "Chrome Spyro.dump" is Chrome Spyro on the cards and the portal, not Spyro). The file's own id and variant:
    // another variant of the base falls back to the base's entry, and isn't the chase figure (review).
    for (OwnedFigure& figure : storage_) {
      if (!figure.catalog) continue;
      if (const SkylanderInfo* twin = portal::ChaseTwinOfFile(figure.path, figure.id, figure.variant)) {
        figure.sky = twin;
        file_skies[PathUtf8(figure.path.lexically_normal())] = twin;
      }
    }
    for (OwnedFigure* figure : toys) {
      auto [first, inserted] = first_uid.emplace(figure->catalog, figure->uid);
      if (inserted || first->second == figure->uid) continue;
      auto [made, is_new] =
          g_split_by_uid.try_emplace(std::make_pair(Key(*figure->catalog), figure->uid), nullptr);
      if (is_new) {
        made->second = &g_split_entries.emplace_back(*figure->catalog);
        g_split_set.insert(made->second);
      }
      figure->sky = made->second;
      std::vector<const SkylanderInfo*>& split = splits_[figure->catalog];
      if (std::find(split.begin(), split.end(), figure->sky) == split.end()) split.push_back(figure->sky);
      file_skies[PathUtf8(figure->path.lexically_normal())] = figure->sky;
    }
    // Where there is a file of the player's own and the copy of a real toy of the same figure, the copy is an entry of its
    // own: the one played last stood for both, so after the toy had been on the portal the own one was nowhere to be
    // found (Core of Light #342).
    beside_.clear();
    std::vector<portal::SideFile> files;
    for (const OwnedFigure& figure : storage_) {
      const bool apart = figure.sky && KeepsSidesApart(*figure.sky);
      files.push_back({apart ? figure.sky : nullptr, portal::IsToyCopy(figure.path, figure.uid, FiguresDir())});
    }
    const std::vector<portal::FileSide> sides = portal::SidesOf(files);
    for (size_t i = 0; i < storage_.size(); ++i) {
      if (sides[i] != portal::FileSide::kToy) continue;
      OwnedFigure& figure = storage_[i];
      const SkylanderInfo* toy = ToyEntry(*figure.sky);
      beside_[figure.sky] = toy;
      figure.sky = toy;
      file_skies[PathUtf8(figure.path.lexically_normal())] = toy;
    }
    std::lock_guard lock(g_file_skies_mutex);
    g_file_skies = std::move(file_skies);
    g_own_crystals.clear();
    for (const OwnedFigure* figure : toys) {
      if (figure->catalog->category == "Creation Crystals") {
        g_own_crystals[{Key(*figure->catalog), figure->uid}] = figure->sky;
      }
    }
  }

  std::vector<OwnedFigure> storage_;
  std::vector<std::filesystem::path> others_files_;
  bool real_toys_only_ = false;  // SetRealToysOnly
  int guest_slot_ = -1;          // SetGuest
  int marks_slot_ = -1;          // SetMarksOf
  std::vector<portal::NetworkGuestFigure> guest_list_;
  std::string friend_title_;  // SetFriendTitle
  std::unordered_map<uint32_t, OwnedFigure> owned_;
  std::unordered_map<const SkylanderInfo*, OwnedFigure> split_owned_;  // the split-off toys' files
  // The toys split off each catalog entry in this scan, in file order (SplitToys).
  std::unordered_map<const SkylanderInfo*, std::vector<const SkylanderInfo*>> splits_;
  // The figures with an own file and a real toy's copy in this scan -> the copy's entry (SplitToys).
  std::unordered_map<const SkylanderInfo*, const SkylanderInfo*> beside_;
  std::unordered_map<std::string, const OwnedFigure*> by_path_;
  std::vector<Character> characters_;
  std::vector<Tab> tabs_;
  std::vector<RecentEntry> recent_;
  std::vector<std::string> favourites_;  // the player's favourite character names
  std::vector<std::string> versions_;    // the versions the player picked (menu_favourites.h)
  std::unordered_map<uint16_t, std::string> known_ids_;  // figure id -> character name
};

// --- Figure pictures and names ----------------------------------------------------------------

std::mutex g_provider_mutex;
FigureImageProvider g_image_provider;
FigureNameProvider g_name_provider;
ArtImageProvider g_art_provider;
FigureUpgradesProvider g_upgrades_provider;
HatInfoProvider g_hat_info_provider;
ItemDurationProvider g_item_duration_provider;
std::string g_pack_name;  // SetAdventurePackName; empty: the menu's own
FigureTraitProvider g_trait_provider;
FigureStatsTraitProvider g_stats_trait_provider;
rex::ui::ImmediateDrawer* g_immediate_drawer = nullptr;
// Uploaded pictures by figure. UI thread only.
std::unordered_map<uint32_t, std::unique_ptr<rex::ui::ImmediateTexture>> g_textures;
// Uploaded art by key. UI thread only.
std::unordered_map<std::string, std::unique_ptr<rex::ui::ImmediateTexture>> g_art_textures;
// The menus' stone frame (MenuFrameTexture), made once from the picture built into the program. UI thread only.
std::unique_ptr<rex::ui::ImmediateTexture> g_menu_frame;
bool g_menu_frame_tried = false;
ImVec2 g_menu_frame_size{};
// assets/menu_frame.png as bytes (CMakeLists.txt makes the include from it).
const uint8_t kMenuFramePng[] = {
#include "menu_frame_png.inc"
};
// The same for assets/menu_bar.png, the bar behind the new look's buttons (MenuBarTexture).
std::unique_ptr<rex::ui::ImmediateTexture> g_menu_bar;
bool g_menu_bar_tried = false;
ImVec2 g_menu_bar_size{};
const uint8_t kMenuBarPng[] = {
#include "menu_bar_png.inc"
};
// And for assets/menu_symbols.png (DrawSymbol).
std::unique_ptr<rex::ui::ImmediateTexture> g_menu_symbols;
bool g_menu_symbols_tried = false;
const uint8_t kMenuSymbolsPng[] = {
#include "menu_symbols_png.inc"
};
// And for assets/light_shards.png (DrawShards), with a small version of it.
std::unique_ptr<rex::ui::ImmediateTexture> g_light_shards, g_light_shards_small;
bool g_light_shards_tried = false;
float g_light_shards_aspect = 1;  // width by height
const uint8_t kLightShardsPng[] = {
#include "light_shards_png.inc"
};
// And for assets/setting_resolution.png (ResolutionStepsTexture).
std::unique_ptr<rex::ui::ImmediateTexture> g_resolution_steps;
bool g_resolution_steps_tried = false;
const uint8_t kResolutionStepsPng[] = {
#include "setting_resolution_png.inc"
};

// A picture not made yet costs a decode and an upload, on the UI thread. The menu's first open asks
// for dozens at once (a page of figures with their element and stat pictures), and making them all
// in one frame stalled its opening animation, on every first open of a session ("the portal
// animation lags the first time, after that it's fine", the owner, 2026-11-01). So a frame makes new
// pictures for about 4 ms, at least one; the rest come in the next frames, blank until then.
// UI thread only.
class PictureBudget {
 public:
  // True when this frame may make another new picture; then Spent() once it is made (or found to
  // be missing: a figure without a picture is asked for again every frame, which costs next to
  // nothing).
  bool Take() {
    const int frame = ImGui::GetFrameCount();
    if (frame != frame_) {
      if (made_) {
        REXLOG_DEBUG("Portal menu: {} new pictures in {:.1f} ms, {} asked for left to the next frames",
                     made_, spent_ms_, refused_);
      }
      frame_ = frame;
      made_ = 0;
      refused_ = 0;
      spent_ms_ = 0;
    }
    if (spent_ms_ >= kMsPerFrame) {
      ++refused_;
      return false;
    }
    start_ = Clock::now();
    return true;
  }
  void Spent(bool uploaded) {
    if (uploaded) ++made_;
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start_).count();
    spent_ms_ += ms;
    if (ms >= 2.0) REXLOG_DEBUG("Portal menu: one new picture took {:.1f} ms", ms);
  }

 private:
  static constexpr double kMsPerFrame = 4.0;
  int frame_ = -1;
  int made_ = 0;
  int refused_ = 0;
  double spent_ms_ = 0;
  Clock::time_point start_;
};
PictureBudget g_picture_budget;
// Tells the budget, on the way out of a picture function, what that picture took.
struct PictureSpent {
  bool uploaded = false;
  ~PictureSpent() { g_picture_budget.Spent(uploaded); }
};

// The games read their figure pictures in the background and have none until then, just as for a figure they don't
// know. So another game's picture (OtherGamePicture) comes only a moment after the first ask, and gives way when the
// game's own arrives after all. UI thread only.
constexpr double kOwnPictureWaitSeconds = 1.0;
std::unordered_map<uint32_t, double> g_own_picture_asked;  // when each was first asked for and not there
std::set<uint32_t> g_borrowed_pictures;                    // keys of g_textures from another game
std::set<uint32_t> g_square_pictures;                      // keys of g_textures with a square picture (picture_shape.h)
// A replaced texture may still be in this frame's draw list: kept for a few frames.
std::vector<std::pair<int, std::unique_ptr<rex::ui::ImmediateTexture>>> g_replaced_textures;

// An Imaginator's own picture as a texture, by its file; read again when the file changed.
struct ImaginatorTexture {
  std::filesystem::file_time_type time{};
  std::unique_ptr<rex::ui::ImmediateTexture> texture;  // null: the file can't be shown
  bool square = false;
};
std::map<std::filesystem::path, ImaginatorTexture> g_imaginator_textures;

const ImaginatorTexture* ImaginatorTextureOf(const SkylanderInfo* sky) {
  const auto picture = g_imaginator_pictures.find(sky);
  if (picture == g_imaginator_pictures.end()) return nullptr;
  const auto held = g_imaginator_textures.find(picture->second.file);
  const ImaginatorTexture* before = held != g_imaginator_textures.end() ? &held->second : nullptr;
  if (before && before->time == picture->second.time) return before->texture ? before : nullptr;
  if (!g_picture_budget.Take()) return before && before->texture ? before : nullptr;
  PictureSpent spent;
  ImaginatorTexture made;
  made.time = picture->second.time;
  int width = 0, height = 0;
  std::vector<uint8_t> rgba;
  // The player's own can be any PNG: nothing a graphics card wouldn't take.
  if (ReadPng(picture->second.file, width, height, rgba) && width > 0 && height > 0 && width <= 4096 && height <= 4096 &&
      rgba.size() >= size_t(width) * height * 4) {
    made.texture = g_immediate_drawer->CreateTexture(uint32_t(width), uint32_t(height),
                                                     rex::ui::ImmediateTextureFilter::kLinear, false, rgba.data());
    made.square = portal::IsSquarePicture(rgba.data(), width, height);
    spent.uploaded = made.texture != nullptr;
  }
  const int frame = ImGui::GetFrameCount();
  std::erase_if(g_replaced_textures, [frame](const auto& old) { return frame - old.first > 4; });
  ImaginatorTexture& kept = g_imaginator_textures[picture->second.file];
  if (kept.texture) g_replaced_textures.emplace_back(frame, std::move(kept.texture));
  kept = std::move(made);
  return kept.texture ? &kept : nullptr;
}

// A face drawn larger than its picture is (the one over the portal; the games' are 128 to 256 texels wide) has stairs at its
// edges. A larger one with smooth edges (enlarge_picture.h) takes its place as soon as a thread has made it, one at a time.
// UI thread, `made` and `busy` with the mutex. LargeFace, below.
static struct LargeFaces {
  static constexpr size_t kKept = 64;
  struct Face {
    std::unique_ptr<rex::ui::ImmediateTexture> texture;
    ImTextureID of{};  // the picture it was made from: another game's gives way to the game's own
    int used = 0;      // the last frame it was drawn in
  };
  struct Made {
    uint32_t key = 0;
    ImTextureID of{};
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
    int factor = 0;
  };
  // By figure and how many times as large: a card needs less than the face over the portal, and a picture made smaller again
  // by half and more has stairs too.
  static uint64_t FaceKey(uint32_t key, int factor) { return uint64_t(key) << 3 | uint64_t(factor); }
  std::unordered_map<uint64_t, Face> faces;
  std::unordered_map<uint32_t, int> widths;  // of the pictures in g_textures
  std::mutex mutex;
  std::optional<Made> made;
  bool busy = false;
  std::thread thread;
  void Wait() {
    if (thread.joinable()) thread.join();
  }
  void Clear() {
    Wait();
    faces.clear();
    widths.clear();
    made.reset();
  }
  ~LargeFaces() { Wait(); }
} g_large_faces;

// The figure's picture as a texture, or null while there is none (yet).
ImTextureID FigureTexture(const SkylanderInfo* sky) {
  if (!sky || !g_immediate_drawer) return ImTextureID{};
  if (const ImaginatorTexture* own = ImaginatorTextureOf(sky)) return reinterpret_cast<ImTextureID>(own->texture.get());
  const uint32_t key = Key(*sky);
  ImTextureID borrowed{};
  if (auto it = g_textures.find(key); it != g_textures.end()) {
    const ImTextureID held = reinterpret_cast<ImTextureID>(it->second.get());
    if (!g_borrowed_pictures.contains(key)) return held;
    borrowed = held;
  }
  if (!g_picture_budget.Take()) return borrowed;
  PictureSpent spent;
  FigureImageProvider provider;
  {
    std::lock_guard lock(g_provider_mutex);
    provider = g_image_provider;
  }
  std::shared_ptr<const FigureImage> image = provider ? provider(sky->id, sky->variant) : nullptr;
  const bool own = image != nullptr;
  if (!own) {
    if (borrowed) return borrowed;
    // None of the game's own (yet): another game's, if one on this PC has left it.
    const double now = ImGui::GetTime();
    const double asked = g_own_picture_asked.try_emplace(key, now).first->second;
    if (provider && now - asked < kOwnPictureWaitSeconds) return ImTextureID{};
    image = OtherGamePicture(sky->id, sky->variant);
  }
  if (!image || image->width <= 0 || image->height <= 0 ||
      image->rgba.size() < size_t(image->width) * image->height * 4) {
    return borrowed;
  }
  auto texture = g_immediate_drawer->CreateTexture(uint32_t(image->width),
                                                   uint32_t(image->height),
                                                   rex::ui::ImmediateTextureFilter::kLinear, false,
                                                   image->rgba.data());
  if (!texture) return borrowed;
  ImTextureID id = reinterpret_cast<ImTextureID>(texture.get());
  const int frame = ImGui::GetFrameCount();
  std::erase_if(g_replaced_textures, [frame](const auto& old) { return frame - old.first > 4; });
  if (borrowed) {
    REXLOG_DEBUG("Portal menu: {}'s own picture came after another game's", sky->name);
    g_replaced_textures.emplace_back(frame, std::move(g_textures[key]));
    g_borrowed_pictures.erase(key);
  } else if (!own) {
    g_borrowed_pictures.insert(key);
  }
  if (portal::IsSquarePicture(image->rgba.data(), image->width, image->height)) {
    g_square_pictures.insert(key);
  } else {
    g_square_pictures.erase(key);
  }
  g_textures[key] = std::move(texture);
  g_large_faces.widths[key] = image->width;
  spent.uploaded = true;
  return id;
}

// `plain` is the face's picture, `size` how many pixels wide it is drawn: the larger one once it is made, `plain` until then.
ImTextureID LargeFace(const SkylanderInfo& sky, ImTextureID plain, float size) {
  LargeFaces& large = g_large_faces;
  const uint32_t key = Key(sky);
  const auto width = large.widths.find(key);
  if (width == large.widths.end() || size < float(width->second) * 1.25f) return plain;
  const int frame = ImGui::GetFrameCount();
  const int factor = std::clamp(int(std::ceil(size / float(width->second))), 2, 4);
  const uint64_t face_key = LargeFaces::FaceKey(key, factor);
  bool busy = false;
  std::optional<LargeFaces::Made> made;
  {
    std::lock_guard lock(large.mutex);
    made.swap(large.made);
    busy = large.busy;
  }
  if (made) {
    LargeFaces::Face& face = large.faces[LargeFaces::FaceKey(made->key, made->factor)];
    std::erase_if(g_replaced_textures, [frame](const auto& old) { return frame - old.first > 4; });
    if (face.texture) g_replaced_textures.emplace_back(frame, std::move(face.texture));
    face = {nullptr, made->of, frame};
    // Without one (nothing came out) it isn't tried again.
    if (!made->rgba.empty()) {
      face.texture = g_immediate_drawer->CreateTexture(uint32_t(made->width), uint32_t(made->height),
                                                       rex::ui::ImmediateTextureFilter::kLinear, false, made->rgba.data());
    }
  }
  if (const auto held = large.faces.find(face_key); held != large.faces.end() && held->second.of == plain) {
    held->second.used = frame;
    return held->second.texture ? reinterpret_cast<ImTextureID>(held->second.texture.get()) : plain;
  }
  if (busy) return plain;
  if (!large.faces.contains(face_key) && large.faces.size() >= LargeFaces::kKept) {
    // Room for one: the one not drawn for the longest time; none while all are on the screen.
    const auto oldest = std::min_element(large.faces.begin(), large.faces.end(),
                                         [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
    if (frame - oldest->second.used < 5) return plain;
    large.faces.erase(oldest);
  }
  FigureImageProvider provider;
  {
    std::lock_guard lock(g_provider_mutex);
    provider = g_image_provider;
  }
  std::shared_ptr<const FigureImage> image;
  if (g_borrowed_pictures.contains(key)) {
    image = OtherGamePicture(sky.id, sky.variant);
  } else if (provider) {
    image = provider(sky.id, sky.variant);
  }
  if (!image || image->width != width->second || image->height <= 0) return plain;
  large.Wait();
  {
    std::lock_guard lock(large.mutex);
    large.busy = true;
  }
  large.thread = std::thread([&large, key, plain, image, factor] {
    LargeFaces::Made out{key, plain, image->width * factor, image->height * factor,
                         portal::EnlargePicture(image->rgba, image->width, image->height, factor), factor};
    std::lock_guard lock(large.mutex);
    large.made = std::move(out);
    large.busy = false;
  });
  return plain;
}

// The name the game shows for the figure in its language, else the catalog's.
std::string FigureName(const SkylanderInfo& sky) {
  // The game knows a chase twin only as its base figure (same id and variant); its own name is the catalog's.
  if (portal::IsChaseTwin(&sky) || portal::IsChaseTwin(ToyBase(&sky))) return portal::DisplayName(sky.name);
  // Swap Force's two Adventure Packs have a German name only on that game's own disc; SuperChargers and Imaginators
  // showed the English one between the German others.
  const char* german_pack = !menu_draw::GermanText() ? nullptr
                            : sky.id == 3300         ? "Schafbruchinsel"
                            : sky.id == 3301         ? "Turm der Zeit"
                                                     : nullptr;
  FigureNameProvider provider;
  {
    std::lock_guard lock(g_provider_mutex);
    provider = g_name_provider;
  }
  if (provider) {
    if (auto name = provider(sky.id, sky.variant); name && !(german_pack && *name == sky.name)) return *name;
  }
  if (german_pack) return german_pack;
  return portal::DisplayName(sky.name);
}

ImTextureID ArtTexture(const std::string& key) {
  if (key.empty() || !g_immediate_drawer) return ImTextureID{};
  if (auto it = g_art_textures.find(key); it != g_art_textures.end()) {
    return reinterpret_cast<ImTextureID>(it->second.get());
  }
  if (!g_picture_budget.Take()) return ImTextureID{};
  PictureSpent spent;
  ArtImageProvider provider;
  {
    std::lock_guard lock(g_provider_mutex);
    provider = g_art_provider;
  }
  std::shared_ptr<const FigureImage> image = provider ? provider(key) : nullptr;
  if (!image || image->width <= 0 || image->height <= 0 ||
      image->rgba.size() < size_t(image->width) * image->height * 4) {
    return ImTextureID{};
  }
  auto texture = g_immediate_drawer->CreateTexture(uint32_t(image->width),
                                                   uint32_t(image->height),
                                                   rex::ui::ImmediateTextureFilter::kLinear, false,
                                                   image->rgba.data());
  if (!texture) return ImTextureID{};
  ImTextureID id = reinterpret_cast<ImTextureID>(texture.get());
  g_art_textures.emplace(key, std::move(texture));
  spent.uploaded = true;
  return id;
}

// A picture from another game's picture folder (OtherGameFile, below: "hat-12.png") as a texture;
// null while there is none.
std::shared_ptr<const FigureImage> OtherGameFile(const std::string& name);
ImTextureID OtherGameTexture(const std::string& name) {
  if (!g_immediate_drawer) return ImTextureID{};
  const std::string key = "other-game:" + name;
  if (auto it = g_art_textures.find(key); it != g_art_textures.end()) {
    return reinterpret_cast<ImTextureID>(it->second.get());
  }
  if (!g_picture_budget.Take()) return ImTextureID{};
  PictureSpent spent;
  std::shared_ptr<const FigureImage> image = OtherGameFile(name);
  if (!image || image->width <= 0 || image->height <= 0 ||
      image->rgba.size() < size_t(image->width) * image->height * 4) {
    return ImTextureID{};
  }
  auto texture = g_immediate_drawer->CreateTexture(uint32_t(image->width),
                                                   uint32_t(image->height),
                                                   rex::ui::ImmediateTextureFilter::kLinear, false,
                                                   image->rgba.data());
  if (!texture) return ImTextureID{};
  ImTextureID id = reinterpret_cast<ImTextureID>(texture.get());
  g_art_textures.emplace(key, std::move(texture));
  spent.uploaded = true;
  return id;
}

std::shared_ptr<const HatInfo> HatInfoFor(uint16_t hat) {
  HatInfoProvider provider;
  {
    std::lock_guard lock(g_provider_mutex);
    provider = g_hat_info_provider;
  }
  return provider ? provider(hat) : nullptr;
}

std::optional<int> ItemDurationFor(const SkylanderInfo& sky) {
  ItemDurationProvider provider;
  {
    std::lock_guard lock(g_provider_mutex);
    provider = g_item_duration_provider;
  }
  return provider ? provider(sky.id) : std::nullopt;
}

std::shared_ptr<const FigureUpgrades> UpgradesFor(const SkylanderInfo& sky) {
  FigureUpgradesProvider provider;
  {
    std::lock_guard lock(g_provider_mutex);
    provider = g_upgrades_provider;
  }
  return provider ? provider(sky.id, sky.variant) : nullptr;
}

// Whether this version of a Skylander has a Wow Pow in the running game, from the game's own upgrade lists (never in Spyro's
// Adventure, which has none). False while they are still being read.
bool HasWowPow(const SkylanderInfo& sky) {
  const auto upgrades = UpgradesFor(sky);
  return upgrades && std::any_of(upgrades->paths.begin(), upgrades->paths.end(), [](const FigureUpgradePath& path) {
           return path.kind == FigureUpgradePath::Kind::kWowPow && !path.upgrades.empty();
         });
}

// Whether this game knows the hat (its hat table has a name for it). A hat from a later game isn't
// worn here (Trap Team showed "Hut Nr. 269" for Enigma's SuperChargers hat; the owner, 2026-10-25:
// show it only in a game where the figure really wears it), so it isn't shown.
bool HatKnown(uint16_t hat) {
  auto info = HatInfoFor(hat);
  return info && !info->name.empty();
}

// The hat's name in the game's language, else its number.
std::string HatName(uint16_t hat) {
  if (auto info = HatInfoFor(hat); info && !info->name.empty()) return info->name;
  char text[64];
  std::snprintf(text, sizeof(text), T(Text::kHatNumber), unsigned(hat));
  return text;
}

// Whether a figure has bought an upgrade. Both paths share their bits, which count for the chosen
// path; the other one's are its alternate bits (the game's eTAFB_AlternateUpgradePath, from 11).
bool UpgradeOwned(const portal::FigureStats& s, const FigureUpgradePath& path, int path_index,
                  const FigureUpgrade& u) {
  if (u.bit < 0) return true;
  if (path.kind != FigureUpgradePath::Kind::kPath) return (s.upgrades >> u.bit) & 1;
  const int chosen = portal::UpgradePath(s);
  if (chosen == 0) return false;
  const int bit = chosen == path_index + 1 ? u.bit : u.alternate_bit;
  return bit >= 0 && ((s.upgrades >> bit) & 1);
}

// The details view's facts below the level bar: play time, hero points, when and where last
// played, the nickname.
std::vector<std::string> StatsLines(const portal::FigureStats& s) {
  const std::string dot = " \xC2\xB7 ";
  std::vector<std::string> lines;
  char text[256];
  char time[64];
  const unsigned minutes = s.play_seconds / 60;
  if (minutes >= 60) {
    std::snprintf(time, sizeof(time), T(Text::kHours), minutes / 60, minutes % 60);
  } else {
    std::snprintf(time, sizeof(time), T(Text::kMinutes), minutes);
  }
  std::string line = std::string(T(Text::kPlayTime)) + " " + time;
  if (s.hero_points) line += dot + T(Text::kHeroPoints) + " " + std::to_string(s.hero_points);
  lines.push_back(line);
  if (s.last_played) {
    const portal::FigureDate& d = *s.last_played;
    if (German()) {
      std::snprintf(text, sizeof(text), "%02u.%02u.%04u", unsigned(d.day), unsigned(d.month),
                    unsigned(d.year));
    } else {
      std::snprintf(text, sizeof(text), "%04u-%02u-%02u", unsigned(d.year), unsigned(d.month),
                    unsigned(d.day));
    }
    line = std::string(T(Text::kLastPlayed)) + texts::Colon() + text;
    std::string platforms;
    static const char* const kPlatforms[] = {"Wii", "Xbox 360", "PS3"};
    for (int i = 0; i < 3; ++i) {
      if (s.platforms & (1 << i)) platforms += (platforms.empty() ? "" : ", ") + std::string(kPlatforms[i]);
    }
    if (!platforms.empty()) line += " " + std::string(T(Text::kPlayedOn)) + " " + platforms;
    lines.push_back(line);
  }
  if (!s.nickname.empty()) lines.push_back(std::string(T(Text::kNickname)) + texts::Colon() + s.nickname);
  return lines;
}

// The gold symbol: the game's own ("ui:gold" from the art provider, e.g. its HUD coin), or a
// drawn coin while there is none.
void DrawGoldCoin(ImDrawList* dl, ImVec2 c, float r) {
  if (ImTextureID t = ArtTexture("ui:gold")) {
    const float h = r * 1.2f;  // the game's pictures leave a little room around the coin
    dl->AddImage(t, {c.x - h, c.y - h}, {c.x + h, c.y + h});
    return;
  }
  dl->AddCircleFilled(c, r, Rgba(250, 205, 70));
  dl->AddCircle(c, r * 0.72f, Rgba(196, 140, 30), 0, std::max(1.0f, r * 0.18f));
  dl->AddCircle(c, r, Rgba(130, 84, 10), 0, std::max(1.0f, r * 0.14f));
}

// The PC's clipboard. Dear ImGui's own functions reach it on Windows. Elsewhere theirs only work inside the program and the
// SDK sets no others, but its windows are SDL's, so SDL does it there. UI thread.
void CopyToClipboard(const std::string& text) {
#ifndef _WIN32
  if (SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) {
    if (!SDL_SetClipboardText(text.c_str())) REXLOG_WARN("Portal menu: nothing copied: {}", SDL_GetError());
    return;
  }
#endif
  ImGui::SetClipboardText(text.c_str());
}

std::string ClipboardText() {
#ifndef _WIN32
  if (SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) {
    char* text = SDL_GetClipboardText();
    std::string out = text ? text : "";
    SDL_free(text);
    return out;
  }
#endif
  const char* text = ImGui::GetClipboardText();  // null without a text in it
  return text ? text : "";
}

// "+2 Armor", "+0.5 ..." for a hat stat.
std::string StatText(const HatStat& stat) {
  char text[160];
  if (stat.value == float(int(stat.value))) {
    std::snprintf(text, sizeof(text), "%+d %s", int(stat.value), stat.name.c_str());
  } else {
    std::snprintf(text, sizeof(text), "%+.1f %s", stat.value, stat.name.c_str());
  }
  return text;
}

// The picture in a rounded square, or the element symbol when there is no picture.
void DrawFigurePicture(ImDrawList* dl, ImVec2 a, ImVec2 b, const SkylanderInfo* sky,
                       float rounding) {
  if (ImTextureID texture = FigureTexture(sky)) {
    // In a circle a square picture without its light rim.
    const bool circle = rounding * 2.0f >= (b.x - a.x) * 0.98f;
    const ImaginatorTexture* own = ImaginatorTextureOf(sky);
    const bool square = own ? own->square : g_square_pictures.contains(Key(*sky));
    const float in = circle && square ? portal::kSquarePictureInset : 0.0f;
    if (!own) texture = LargeFace(*sky, texture, b.x - a.x);
    dl->AddImageRounded(texture, a, b, {in, in}, {1 - in, 1 - in}, IM_COL32_WHITE, rounding);
    return;
  }
  const Element element = sky ? ElementOf(*sky) : Element::kNone;
  dl->AddRectFilled(a, b, ElementColor(element, 0.38f, 255), rounding);
  DrawElementIcon(dl, {(a.x + b.x) / 2, (a.y + b.y) / 2}, (b.x - a.x) * 0.32f, element,
                  ElementColor(element, 1.2f, 150));
}

// --- Players on the emulated portal -----------------------------------------------------------

// Which portal slots hold each player's figure (two for a swapper). The game itself only sees
// slots and assigns players by the order figures arrive; when one player's figure is lifted and
// another placed, that player gets it. UI thread only.
std::array<std::vector<int>, rex::input::kMaxGuestUsers> g_player_slots;
// The slot of the magic item / adventure pack put on through the menu, or -1. There is one, shared
// by all players: any player can replace it or take it off, and it stays on the portal when a
// player's figure is lifted.
int g_item_slot = -1;
// The slot of the sidekick put on through the menu, or -1, and the player who brought it. In
// Giants and Swap Force a sidekick only tags along behind a Skylander (it stores no data and isn't
// played), so like an item it goes on the portal next to the Skylanders and stays there when one
// is lifted. The game takes one at a time: with a second one it shows "too many Mini Skylanders on
// the portal" until one goes off (two players, one sidekick each, 2026-10-19). So there is one,
// shared like the item: any player can bring another (it replaces the first) or take it off.
int g_sidekick_slot = -1;
uint32_t g_sidekick_user = 0;
// A trap goes in that shared slot too (one at a time, a new one in place of the old one), a vehicle
// in its driver's own slot (SuperChargers in a race: each player drives one). Its story takes only one for both players
// ("too many vehicles on the portal", 2026-12-27): then the first of these slots is everybody's (SetOneVehicleForAll).
std::array<int, rex::input::kMaxGuestUsers> g_vehicle_slots = [] {
  std::array<int, rex::input::kMaxGuestUsers> slots;
  slots.fill(-1);
  return slots;
}();

std::atomic<bool> g_one_vehicle{false};

// Whether each player has a vehicle of their own now.
bool OwnVehicles();

// What the players ask for (portal/figure_wish.h). UI thread only.
portal::FigureWishes g_wishes;

// Whether this player asks for the host's toys instead of putting a copy on: any but the first, while a real portal is in use
// and the emulated one takes its toys (portal_mode "hybrid").
bool AsksForToys(uint32_t user) {
  return kFigureWishesOffered && REXCVAR_GET(portal_figure_wishes) && PlayerIndexOfUser(user) > 0 && RealPortalConnected() &&
         GetSoftwarePortal();
}

void ShowWishes();  // with the messages at the top, below

bool OwnVehicles() { return GameCompanionKind() == CompanionKind::kVehicle && !g_one_vehicle.load(); }

// The slots of the other players' vehicles that a change of `slot` takes along: none, or with one vehicle for all every one
// that is left from a race.
std::vector<int*> VehiclesBeside(const int& slot) {
  std::vector<int*> others;
  if (OwnVehicles() || &slot != &g_vehicle_slots[0]) return others;
  for (size_t i = 1; i < g_vehicle_slots.size(); ++i) {
    if (g_vehicle_slots[i] >= 0) others.push_back(&g_vehicle_slots[i]);
  }
  return others;
}

int& CompanionSlot(uint32_t user) {
  if (GameCompanionKind() != CompanionKind::kVehicle) return g_sidekick_slot;
  return g_vehicle_slots[OwnVehicles() ? user % g_vehicle_slots.size() : 0];
}

bool IsItemSlot(int slot) { return slot >= 0 && slot == g_item_slot; }

bool IsSidekickSlot(int slot) {
  return slot >= 0 && (slot == g_sidekick_slot ||
                       std::find(g_vehicle_slots.begin(), g_vehicle_slots.end(), slot) != g_vehicle_slots.end());
}

// A slot that belongs to no player's Skylander: the item or a sidekick.
bool IsExtraSlot(int slot) { return IsItemSlot(slot) || IsSidekickSlot(slot); }

bool OwnedByOther(int slot, uint32_t user) {
  for (uint32_t u = 0; u < g_player_slots.size(); ++u) {
    if (u != user && std::find(g_player_slots[u].begin(), g_player_slots[u].end(), slot) !=
                         g_player_slots[u].end()) {
      return true;
    }
  }
  return false;
}

const SkylanderInfo* FigureIn(int slot) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return nullptr;
  std::optional<portal::FigureData> data = software->Figure(slot);
  if (!data) return nullptr;
  return SkyOfFile(*data, software->Source(slot));
}

// Adventure packs are the items 300-399 (Spyro's Adventure's location pieces on, its battle arena too) and Swap Force's two.
bool IsAdventurePack(const SkylanderInfo* sky) {
  return IsItem(sky) && ((sky->id >= 300 && sky->id < 400) || sky->id == 3300 || sky->id == 3301);
}

// The element's medallion, an item's symbol.
void DrawFigureBadge(ImDrawList* dl, ImVec2 c, float r, const SkylanderInfo& sky, Element element) {
  if (IsAdventurePack(&sky) && DrawSymbolBadge(dl, c, r, Symbol::kLevel)) return;
  DrawElementBadge(dl, c, r, element);
}

// A special toy's symbol (DrawToyKindMark): this game's own, else one another game left. A game without one is asked again only
// every two seconds, not for every picture on the page.
ImTextureID ToyKindTexture(portal::ToyKind kind) {
  const std::string name = ToyKindKey(kind);
  if (name.empty()) return ImTextureID{};
  static std::map<std::string, std::chrono::steady_clock::time_point> asked;  // UI thread
  const auto now = std::chrono::steady_clock::now();
  if (auto it = asked.find(name); it != asked.end() && now - it->second < std::chrono::seconds(2)) return ImTextureID{};
  if (const ImTextureID art = ArtTexture("kind:" + name)) return art;
  if (const ImTextureID art = OtherGameTexture("kind-" + name + ".png")) return art;
  asked[name] = now;
  return ImTextureID{};
}

// The figure's trait, if the game names one: from its file's stats when there is one
// (SetFigureStatsTraitProvider), else from the toy (SetFigureTraitProvider).
std::optional<FigureTrait> TraitOf(const SkylanderInfo* sky, const portal::FigureStats* stats) {
  if (!sky) return std::nullopt;
  FigureTraitProvider provider;
  FigureStatsTraitProvider stats_provider;
  {
    std::lock_guard lock(g_provider_mutex);
    provider = g_trait_provider;
    stats_provider = g_stats_trait_provider;
  }
  if (stats && stats_provider) {
    if (auto trait = stats_provider(sky->id, sky->variant, *stats)) return trait;
  }
  return provider ? provider(sky->id, sky->variant) : std::nullopt;
}

// A trait's symbol in a dark round frame; nothing while its picture isn't there.
void DrawTraitSymbol(ImDrawList* dl, ImVec2 c, float r, const FigureTrait& trait) {
  ImTextureID t = ArtTexture(trait.image);
  if (!t) return;
  dl->AddCircleFilled(c, r, Rgba(10, 12, 30, 215));
  dl->AddCircle(c, r, Rgba(244, 196, 84, 200), 0, S(1.5f));
  const float s = r * 0.82f;
  dl->AddImage(t, {c.x - s, c.y - s}, {c.x + s, c.y + s});
}

// The game's word for an adventure pack, else the menu's.
std::string AdventurePackName() {
  {
    std::lock_guard lock(g_provider_mutex);
    if (!g_pack_name.empty()) return g_pack_name;
  }
  return T(Text::kAdventurePack);
}

// portal_mode "hybrid": whether this figure file is a figure standing on the real portal (the same
// UID). Two copies of one figure would overwrite each other's progress, so the menu doesn't put
// it on.
bool OnRealPortal(const std::filesystem::path& path) {
  const std::vector<uint32_t> uids = RealPortalUids();
  if (uids.empty()) return false;
  const std::optional<portal::FigureData> data = portal::LoadFigureFile(path);
  return data && std::find(uids.begin(), uids.end(), portal::RealPortalBridge::UidOf(*data)) !=
                     uids.end();
}

// Whether a figure like that (a sidekick, an item) stands on the real portal.
bool RealPortalHas(bool (*is)(const SkylanderInfo*)) {
  for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
    if (IsRealPortalCopy(slot) && is(FigureIn(slot))) return true;
  }
  return false;
}

// Whether a figure file is on the portal now: in a slot of the emulated portal (the game saves into
// the file while it is there, so a backup put back would be overwritten) or, in hybrid mode, the
// figure standing on the real portal.
bool FileOnPortal(const std::filesystem::path& path) {
  if (portal::SoftwarePortal* software = GetSoftwarePortal()) {
    for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
      const std::optional<std::filesystem::path> source = software->Source(slot);
      std::error_code ec;
      if (source && (*source == path || std::filesystem::equivalent(*source, path, ec))) return true;
    }
  }
  return OnRealPortal(path);
}

// A figure backup's date and time from its name ("2026-11-02 15-04-05.dump", figure_file.h
// BackUpFigureFile), written as the menu writes dates (StatsLines); the name itself for a file named
// some other way.
std::string BackupTime(const std::filesystem::path& backup) {
  const std::string name = PathUtf8(backup.stem());
  constexpr std::string_view kPattern = "0000-00-00 00-00-00";
  if (name.size() != kPattern.size()) return name;
  for (size_t i = 0; i < name.size(); ++i) {
    const bool digit = name[i] >= '0' && name[i] <= '9';
    if (kPattern[i] == '0' ? !digit : name[i] != kPattern[i]) return name;
  }
  const std::string year = name.substr(0, 4), month = name.substr(5, 2), day = name.substr(8, 2);
  const std::string time = name.substr(11, 2) + ":" + name.substr(14, 2);
  return German() ? day + "." + month + "." + year + ", " + time : year + "-" + month + "-" + day + ", " + time;
}

// `whole`: stays its whole time, the next message waits for it; any other one goes when the next comes.
void ShowToast(std::string text, float seconds = 2.4f, bool whole = false, bool edge = false);

// The player whose figure is in a slot. Figures placed some other way (start-up figure, the
// developer tools) belong to player 1.
uint32_t OwnerOf(int slot) {
  for (uint32_t u = 0; u < g_player_slots.size(); ++u) {
    if (std::find(g_player_slots[u].begin(), g_player_slots[u].end(), slot) !=
        g_player_slots[u].end()) {
      return u;
    }
  }
  return 0;
}

// The Skylanders the other players have on the portal, with whose they are.
struct OtherFigure {
  uint32_t owner = 0;
  const SkylanderInfo* sky = nullptr;
  int slot = 0;
};
std::vector<OtherFigure> OtherPlayersFigures(uint32_t user) {
  std::vector<OtherFigure> figures;
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return figures;
  for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
    if (!software->HasFigure(slot) || IsExtraSlot(slot)) continue;
    const SkylanderInfo* sky = FigureIn(slot);
    const uint32_t owner = OwnerOf(slot);
    if (sky && !IsItem(sky) && !IsCompanion(sky) && owner != user) figures.push_back({owner, sky, slot});
  }
  return figures;
}

// The same Skylander in the same version: Legendary Trigger Happy is another one than Trigger Happy (Core of Light #299), a
// second file of Trigger Happy isn't. A chase figure shares its base's id and variant, so the name counts too. A creation
// crystal is a kind, not a Skylander: two players' Imaginators may stand on the same one.
bool SameVersion(const SkylanderInfo* a, const SkylanderInfo* b) {
  return a && b && a->category != "Creation Crystals" && Key(*a) == Key(*b) && a->name == b->name;
}

// The player who has one of these figures on already, if it isn't `user`: the same file (two players' progress can't go into
// one), or the same version of the Skylander.
std::optional<uint32_t> OtherPlayerWith(uint32_t user, const std::vector<std::filesystem::path>& paths,
                                        const std::vector<const SkylanderInfo*>& figures) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  for (const OtherFigure& other : OtherPlayersFigures(user)) {
    const auto source = software ? software->Source(other.slot) : std::nullopt;
    for (const auto& path : paths) {
      // The same file under another spelling too (a start-up figure's or a script's path): SoftwarePortal refuses it as well,
      // and then this player's own Skylander would be off already.
      std::error_code ec;
      if (source && (source->lexically_normal() == path.lexically_normal() || std::filesystem::equivalent(*source, path, ec))) {
        return other.owner;
      }
    }
    for (const SkylanderInfo* sky : figures) {
      if (SameVersion(sky, other.sky)) return other.owner;
    }
  }
  return std::nullopt;
}

struct LiftedFigure {
  int slot = 0;
  std::optional<std::filesystem::path> path;
  std::optional<portal::FigureData> data;
  const SkylanderInfo* sky = nullptr;
};

// The slots of this player's Skylander: the ones the menu placed that still hold a figure; figures
// placed some other way (start-up figure, the developer tools, a script) belong to player 1.
std::vector<int> PlayerSkylanderSlots(uint32_t user) {
  std::vector<int> slots;
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software || user >= g_player_slots.size()) return slots;
  for (int slot : g_player_slots[user]) {
    if (software->HasFigure(slot)) slots.push_back(slot);
  }
  if (slots.empty() && user == 0) {
    for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
      if (software->HasFigure(slot) && !OwnedByOther(slot, user) && !IsExtraSlot(slot) &&
          !IsItem(FigureIn(slot)) && !IsCompanion(FigureIn(slot))) {
        slots.push_back(slot);
      }
    }
  }
  return slots;
}

// The Skylander standing in these slots was played in this level: one of `user`'s team (run_team_size), whoever put it
// there. It may have come along from the level before, or been on from the start.
void CountForTeam(uint32_t user, const std::vector<int>& slots) {
  std::vector<const SkylanderInfo*> figures;
  std::vector<SwapperHalf> halves;
  for (const int slot : slots) {
    const SkylanderInfo* sky = FigureIn(slot);
    if (!sky || IsItem(sky) || IsCompanion(sky)) continue;
    figures.push_back(sky);
    halves.push_back(portal::GetSwapperHalf(*sky));
  }
  if (const std::optional<size_t> lead = portal::LeadOf(halves)) run::Placed(user, *figures[*lead]);
}

// The slots given to `user`, for player 1 the start-up figure's too (portal_figure, slot 0). Not every other figure as
// PlayerSkylanderSlots: one nobody owns can be a friend's, from their linked copy of the game.
std::vector<int> OwnSlots(uint32_t user) {
  std::vector<int> slots = g_player_slots[user];
  portal::SoftwarePortal* software = GetSoftwarePortal();
  const std::string start = REXCVAR_GET(portal_figure);
  if (user != 0 || !software || start.empty() || OwnedByOther(0, user) || std::find(slots.begin(), slots.end(), 0) != slots.end()) return slots;
  const auto source = software->Source(0);
  if (source && source->lexically_normal() == Utf8Path(start).lexically_normal()) slots.push_back(0);
  return slots;
}

// hybrid: the name of this player's Skylander that stands on the real portal (the emulated portal
// has its copy), if there is one (an empty name for a figure the catalog doesn't know).
std::optional<std::string> RealSkylanderOf(uint32_t user) {
  for (int slot : PlayerSkylanderSlots(user)) {
    if (!IsRealPortalCopy(slot)) continue;
    const SkylanderInfo* sky = FigureIn(slot);
    return sky ? std::string(sky->name) : std::string();
  }
  return std::nullopt;
}

// hybrid: this player's one Skylander on the real portal if it is a swapper half (Core of Light
// #160: a top whose bottom's tag no longer answers, so only the top got a copy). The portal menu
// then puts on only the other half of what the player picks. Two real halves, or a real figure that
// is no half: nullptr.
const SkylanderInfo* RealLoneSwapperHalfOf(uint32_t user) {
  const SkylanderInfo* half = nullptr;
  int real = 0;
  for (int slot : PlayerSkylanderSlots(user)) {
    if (!IsRealPortalCopy(slot)) continue;
    ++real;
    half = FigureIn(slot);
  }
  return real == 1 && half && portal::GetSwapperHalf(*half) != SwapperHalf::kNone ? half : nullptr;
}

std::atomic<bool> g_keep_on_open{false};  // KeepSkylanderOnWhileMenuOpen
std::atomic<bool> g_pause_with_menu{false};  // PauseGameWhileMenuOpen
// Not while a friend plays along in their own copy (system link): stopped here, theirs would wait for this one or lose it.
bool GameMayStop() { return !rex::system::system_link::enabled(); }
portal::GameTime g_game_time;  // for the waits below: it stands still with the game
std::atomic<int> g_menu_holds{0};  // menus the game stands still for (SetGuestFramesHeld): the first holds, the last releases
// Each menu lets go exactly once what it held: opened over one another for a moment (Back + Y and the menu button in the
// same poll), the one that goes must not start the game behind the other.
void HoldGame() {
  if (g_menu_holds.fetch_add(1) != 0) return;
  rex::system::SetGuestFramesHeld(true);
  g_game_time.Hold(Clock::now());
  menu_input::SetGameStopped(true);
}
void LetGameGo() {
  if (g_menu_holds.fetch_sub(1) != 1) return;
  menu_input::SetGameStopped(false);
  g_game_time.Go(Clock::now());
  rex::system::SetGuestFramesHeld(false);
}

// Before our own hand takes figures off: the game gathers gold and experience and writes them up to 30 s later, and what
// still waited was lost (portal/save_wait.h). With nothing waiting it is over at once, as it is in a game that doesn't report
// its figures. A toy on the real portal isn't waited for or asked for: only a hand lifts it. UI thread only.
std::atomic<int> g_lift_waits{0};  // the ones below: until the last is over no real toy goes in unasked (AsksAboutToys)
constexpr auto kRoomPause = std::chrono::milliseconds(350);  // between one Skylander off and the next one on, as after a pick
class LiftWait {
 public:
  // `what`: whose, for the log ("player 1's Skylander").
  LiftWait(const std::vector<int>& slots, std::string what) : what_(std::move(what)), wait_(g_game_time.At(Clock::now())) {
    g_lift_waits.fetch_add(1);
    portal::SoftwarePortal* software = GetSoftwarePortal();
    for (const int slot : slots) {
      const std::optional<portal::FigureData> data = software && !IsRealPortalCopy(slot) ? software->Figure(slot) : std::nullopt;
      if (!data) continue;
      const uint32_t uid = portal::RealPortalBridge::UidOf(*data);
      if (const auto state = portal::GameFigureSaves().Of(uid); state.known) figures_.push_back({slot, uid, state.reports});
    }
  }
  ~LiftWait() {
    Ask(false);
    g_lift_waits.fetch_sub(1);
  }
  LiftWait(const LiftWait&) = delete;
  LiftWait& operator=(const LiftWait&) = delete;

  // Every frame until it says yes; the figures may go then. The game has to run meanwhile.
  bool Over() {
    if (over_) return true;
    portal::SoftwarePortal* software = GetSoftwarePortal();
    std::vector<portal::SaveWait::Figure> now;
    for (const Figure& f : figures_) {
      const std::optional<portal::FigureData> data = software ? software->Figure(f.slot) : std::nullopt;
      if (!data || portal::RealPortalBridge::UidOf(*data) != f.uid) continue;  // taken off by somebody else
      const auto state = portal::GameFigureSaves().Of(f.uid);
      std::optional<Clock::time_point> written = software->LastWrite(f.slot);
      if (written) written = g_game_time.At(*written);
      now.push_back({state.unsaved, state.reports != f.reports, written, state.whole});
    }
    const auto time = g_game_time.At(Clock::now());
    const portal::SaveWait::End end = wait_.Step(now, time);
    if (end == portal::SaveWait::End::kNotYet) {
      Ask(true);
      if (!told_ && wait_.Waited(time) >= kTellAfter) {
        told_ = true;
        PostPortalToast("The progress on the figure is still being saved.\nIt comes off right after that.",
                        "Der Fortschritt der Figur wird noch gespeichert.\nDanach kommt sie gleich vom Portal.", 4.0f);
      }
      return false;
    }
    over_ = true;
    Ask(false);
    if (!figures_.empty()) {
      REXLOG_INFO("Portal menu: {} goes off after {:.2f} s: {}", what_, double(wait_.Waited(time).count()) / 1000.0,
                  portal::SaveWaitText(end));
    }
    if (portal::MayHaveLost(end)) {
      PostPortalToast("The last gold and experience may be missing on the figure that just came off:\n"
                      "the game didn't write them in time.",
                      "Der Figur, die gerade vom Portal kam, fehlen vielleicht das letzte Gold und die letzte Erfahrung:\n"
                      "Das Spiel hat sie nicht rechtzeitig geschrieben.",
                      7.0f);
    }
    return true;
  }

 private:
  struct Figure {
    int slot;
    uint32_t uid;
    uint64_t reports;  // the game's, when the wait began
  };
  void Ask(bool now) {
    if (now || asked_) {
      for (const Figure& f : figures_) portal::GameFigureSaves().WriteNow(f.uid, now);
    }
    asked_ = now;
  }

  std::string what_;
  std::vector<Figure> figures_;
  portal::SaveWait wait_;
  static constexpr std::chrono::milliseconds kTellAfter{1500};  // most saves are done by then
  bool asked_ = false, over_ = false, told_ = false;
};
// The figures on these slots, 0 for none: a later look can tell whether they are still the same.
std::vector<uint32_t> UidsOn(const std::vector<int>& slots) {
  std::vector<uint32_t> uids;
  for (const int slot : slots) {
    const auto data = GetSoftwarePortal() ? GetSoftwarePortal()->Figure(slot) : std::nullopt;
    uids.push_back(data ? portal::RealPortalBridge::UidOf(*data) : 0);
  }
  return uids;
}
// Runs `then`, which takes the figures on these slots off, once the game has written them: at once (true) with nothing to
// write, else later on the UI thread. Below, with the messages.
bool AfterSave(const std::vector<int>& slots, std::string what, std::function<void()> then);
// Runs `then` once the game has seen the figures of these slots leave. UI thread only.
void AfterGone(std::vector<int> slots, std::function<void()> then);
std::atomic<int> g_menu_pauses{0};  // menus whose pause stands: the first one pauses, the last one resumes
constexpr uint16_t kStartButton = 0x0010;   // X_INPUT_GAMEPAD_START: opens Giants' pause menu
constexpr uint16_t kBackButton = 0x2000;    // X_INPUT_GAMEPAD_B: closes it (Start doesn't, 2026-11-18 test)

// `beside`: a swapper half that comes instead; the player's other half stays on for it.
std::vector<LiftedFigure> LiftPlayer(uint32_t user, SwapperHalf beside = SwapperHalf::kNone) {
  std::vector<LiftedFigure> lifted;
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return lifted;
  auto& slots = g_player_slots[user];
  slots = PlayerSkylanderSlots(user);
  // A figure standing on the real portal stays on: it only leaves by lifting the toy off
  // (TrapTeamRecomp #22: lifted here and swapped for another, its copy was gone while the toy
  // stayed, and the toy wasn't taken again until it was lifted off and put back on).
  std::vector<int> stays;
  for (int slot : slots) {
    if (IsRealPortalCopy(slot)) {
      stays.push_back(slot);
      continue;
    }
    if (beside != SwapperHalf::kNone) {
      const SkylanderInfo* sky = FigureIn(slot);
      const SwapperHalf half = sky ? portal::GetSwapperHalf(*sky) : SwapperHalf::kNone;
      if (half != SwapperHalf::kNone && half != beside) {
        stays.push_back(slot);
        continue;
      }
    }
    LiftedFigure figure;
    figure.slot = slot;
    figure.path = software->Source(slot);
    figure.data = software->Figure(slot);
    if (figure.data) figure.sky = SkyOfFile(*figure.data, figure.path);
    RemoveFigureFromSlot(slot);
    lifted.push_back(std::move(figure));
  }
  slots = stays;
  return lifted;
}

// A co-op guest's figures lifted here for good are off for that guest's add-on too, unless another of that guest's own comes
// instead (`instead_of`: the guest whose pick that is, -1 without one).
void GuestFiguresStayOff(const std::vector<LiftedFigure>& lifted, int instead_of = -1) {
  for (const LiftedFigure& f : lifted) {
    if (f.path || !f.data) continue;
    if (const int guest = NetworkGuestFigureSlot(f.slot, *f.data); guest >= 0) {
      NetworkGuestFigureStaysOff(guest, guest == instead_of);
    }
  }
}

int FreeSlot(uint32_t user, const std::vector<int>& preferred, const std::vector<int>& taken) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  auto usable = [&](int slot) {
    return !software->HasFigure(slot) && !OwnedByOther(slot, user) &&
           std::find(taken.begin(), taken.end(), slot) == taken.end();
  };
  for (int slot : preferred) {
    if (usable(slot)) return slot;
  }
  for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
    if (usable(slot)) return slot;
  }
  return -1;
}

// Skylanders out of health in this level (the owner, 2026-10-25: one that died stays out until
// the level ends): the game says so (Swap Force's and the later games' Dead state, the older games'
// "this Skylander needs a break"), and its card gets a red cross. It stays pickable, so a wrong
// mark never keeps a figure from being played: put on again, the mark goes once it has been on a
// while without the game saying so again, and stays if the game refuses it at once. Every mark goes
// when dev/where.h names another level. With a team size per level (run_team_size) or in a Soul Gem
// run (run_rules.h KeepsTiredOut) the menu keeps a marked Skylander off until then. UI thread only.
std::set<uint32_t> g_tired;  // Key(id, variant)
struct TiredCheck {
  uint32_t key;
  Clock::time_point since;
};
std::vector<TiredCheck> g_tired_checks;
constexpr auto kTiredCheckTime = std::chrono::seconds(10);
// With a team size per level (run_rules.h, Core of Light #52) a Skylander out of health stays out
// until the level ends, so the marks go when dev/where.h names another level.
std::string g_tired_level;
uint32_t g_tired_visit = 0;  // dev::LevelVisits then: left and come back is a new level too
std::set<uint32_t> g_saved_here;  // Key: the Nuzlocke run's second chance in this level, that figure doesn't fall twice in it

// The marks belong to the level they were made in: another level, and they go. Run before a mark is
// made too, so a mark made in a new level is that level's (a check only in IsTired would come later
// and take it away).
void FollowTiredLevel() {
  const uint32_t visit = dev::LevelVisits();
  if (std::string level = dev::CurrentLevel(); level != g_tired_level || visit != g_tired_visit) {
    if (visit != g_tired_visit) g_saved_here.clear();  // not for a level without a name for a moment
    g_tired_level = std::move(level);
    g_tired_visit = visit;
    if (!g_tired.empty()) REXLOG_INFO("Portal menu: a new level, the Skylanders out of health are back");
    g_tired.clear();
    g_tired_checks.clear();
  }
}

bool IsTired(const SkylanderInfo* sky) {
  // Twice a second at most: the menu asks for every card in every frame.
  static Clock::time_point level_checked{};
  if (const auto now = Clock::now(); now - level_checked > std::chrono::milliseconds(500)) {
    level_checked = now;
    FollowTiredLevel();
  }
  if (!sky || g_tired.empty()) return false;
  // Put on again and not refused in time: rested (another level).
  const auto now = Clock::now();
  std::erase_if(g_tired_checks, [&](const TiredCheck& check) {
    if (now - check.since < kTiredCheckTime) return false;
    if (g_tired.erase(check.key)) REXLOG_INFO("Portal menu: a Skylander marked as tired is back in play");
    return true;
  });
  return g_tired.contains(Key(*sky));
}

// Nobody `user` could still put on in this level is well: the level's full team, or everyone in a Nuzlocke run. Then only
// starting the level again helps, or the next one.
bool AllTired(uint32_t user) {
  std::vector<std::string> left = run::TeamMembers(user);
  if (const int32_t size = REXCVAR_GET(run_team_size); size <= 0 || left.size() < size_t(size)) {
    if (!run::Nuzlocke()) return false;
    left = run::CurrentStanding().alive;
  }
  std::set<std::string> tired;
  for (const uint32_t key : g_tired) {
    if (const SkylanderInfo* sky = portal::FindSkylander(uint16_t(key >> 16), uint16_t(key))) {
      tired.insert(portal::run::NameKey(portal::CharacterName(*sky)));
    }
  }
  return !left.empty() && std::ranges::all_of(left, [&](const std::string& name) { return tired.contains(portal::run::NameKey(name)); });
}

// Out of health, or the team is full: with what to do when that goes for everybody.
std::string WithWayOut(uint32_t user, std::string text) {
  return AllTired(user) ? text + "\n" + run_way_text::kStartAgain.In(German()) : text;
}

void PlaceForPlayer(uint32_t user, const std::vector<std::filesystem::path>& paths,
                    const std::vector<int>& preferred) {
  if (!GetSoftwarePortal()) return;
  auto& slots = g_player_slots[user];
  std::vector<int> taken = slots;
  std::vector<std::pair<int, std::filesystem::path>> figures;
  for (const auto& path : paths) {
    int slot = FreeSlot(user, preferred, taken);
    if (slot < 0) {
      REXLOG_WARN("Portal menu: no free portal slot for player {}", user + 1);
      break;
    }
    taken.push_back(slot);
    figures.emplace_back(slot, path);
  }
  for (const int slot : PlaceFiguresFromFiles(figures)) {
    slots.push_back(slot);
    if (const SkylanderInfo* sky = FigureIn(slot); sky && g_tired.contains(Key(*sky))) {
      g_tired_checks.push_back({Key(*sky), Clock::now()});
    }
  }
  // One of this level's team (run_team_size): a swapper's two halves count once, by the top's name, also with one of them on
  // the real portal.
  CountForTeam(user, slots);
}

void RestoreLifted(uint32_t user, const std::vector<LiftedFigure>& lifted) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return;
  auto& slots = g_player_slots[user];
  std::vector<std::pair<int, std::filesystem::path>> files;  // put back together, as a Swapper's halves
  for (const LiftedFigure& figure : lifted) {
    // Back already (the input script's putback, the real portal): not put on twice.
    if (software->HasFigure(figure.slot)) continue;
    // A co-op guest's figure the add-on took off meanwhile (the guest left): without a file nobody would get its
    // progress, and it would stay after the guest (code review 2026-12-14).
    if (!figure.path && figure.data && IsGoneNetworkFigure(figure.slot, *figure.data)) {
      REXLOG_INFO("Portal menu: player {}: the co-op guest's figure is gone, not put back", user + 1);
      continue;
    }
    if (figure.path) {
      files.emplace_back(figure.slot, *figure.path);
    } else if (figure.data && software->PlaceFigure(figure.slot, *figure.data)) {
      slots.push_back(figure.slot);
    }
  }
  for (const int slot : PlaceFiguresFromFiles(files, false)) slots.push_back(slot);  // not shared: the ones the game knows
}

// The Skylander taken off last (by the menu, the input script, the developer tools) from a slot
// that is still empty and not another player's, for the game that wants it back.
std::optional<LiftedFigure> TakenOffSkylander(uint32_t user) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return std::nullopt;
  std::optional<TakenOffFigure> newest;
  for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
    if (software->HasFigure(slot) || OwnedByOther(slot, user)) continue;
    std::optional<TakenOffFigure> taken = TakenOffFrom(slot);
    if (!taken || (newest && newest->order > taken->order)) continue;
    // the co-op guest's, gone with the guest
    if (!taken->path && IsGoneNetworkFigure(slot, taken->data)) continue;
    const SkylanderInfo* sky = SkyOfFile(taken->data, taken->path);
    if (sky && !IsItem(sky) && !IsCompanion(sky)) newest = std::move(taken);
  }
  if (!newest) return std::nullopt;
  LiftedFigure figure;
  figure.slot = newest->slot;
  figure.path = newest->path;
  figure.data = newest->data;
  figure.sky = SkyOfFile(newest->data, newest->path);
  return figure;
}

// The player whose Skylander the game wants back (PlayerSkylanderWantedBack) and that Skylander,
// the one taken off last when the game first asked, until it stops asking. UI thread only.
std::optional<uint32_t> g_wanted_back;
std::optional<LiftedFigure> g_wanted_figure;
std::atomic<uint32_t> g_wanted_back_count{0};  // WantedBackCount

// The item put on through the menu, if it's still there.
const SkylanderInfo* PortalItem() {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  int& slot = g_item_slot;
  if (!software || slot < 0 || !software->HasFigure(slot)) {
    slot = -1;
    return nullptr;
  }
  return FigureIn(slot);
}

// The companion (sidekick, trap, or this player's vehicle) put on through the menu, if it's still
// there.
const SkylanderInfo* PortalSidekick(uint32_t user) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  int& slot = CompanionSlot(user);
  if (!software || slot < 0 || !software->HasFigure(slot)) {
    slot = -1;
    return nullptr;
  }
  return FigureIn(slot);
}

// The player whose vehicle this file is, if it isn't `user`: SoftwarePortal refuses a file that is on already, and this
// player's own vehicle would be off by then. Traps, sidekicks and items share one slot and belong to nobody.
std::optional<uint32_t> OtherPlayersVehicle(uint32_t user, const std::filesystem::path& path) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software || !OwnVehicles()) return std::nullopt;
  for (uint32_t other = 0; other < g_vehicle_slots.size(); ++other) {
    const int slot = g_vehicle_slots[other];
    if (other == user || slot < 0 || !software->HasFigure(slot)) continue;
    const auto source = software->Source(slot);
    std::error_code ec;
    if (source && (source->lexically_normal() == path.lexically_normal() || std::filesystem::equivalent(*source, path, ec))) {
      return other;
    }
  }
  return std::nullopt;
}

// How often an item, a sidekick or this player's vehicle was changed (PutExtraFigure's `slot`): one that still waits for the
// one before it to leave (AfterGone) stays off when there was another change meanwhile. UI thread only.
std::map<const int*, uint32_t> g_extra_changes;

// Puts an item (or the sidekick) on the portal in place of the previous one; no path just
// takes the previous one off. A different slot each time, so the game sees the old one leave, and only once it did: Giants
// told of both in the same moment stays at "Loading" and never loads the new one (Core of Light #361, six of six there;
// 0.1 s between them was enough).
void PutExtraFigure(int& slot, uint32_t user, const std::optional<std::filesystem::path>& path) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return;
  // Chosen by two players before either was on: the first has it, the other keeps the one from before.
  if (path && OtherPlayersVehicle(user, *path)) {
    REXLOG_INFO("Portal menu: {} is another player's by now, player {} keeps the one before", portal::FigureLogName(*path),
                PlayerIndexOfUser(user) + 1);
    return;
  }
  const int old_slot = slot;
  if (slot >= 0 && software->HasFigure(slot)) RemoveFigureFromSlot(slot);
  slot = -1;
  std::vector<int> left{old_slot};
  for (int* other : VehiclesBeside(slot)) {
    if (software->HasFigure(*other)) RemoveFigureFromSlot(*other);
    left.push_back(std::exchange(*other, -1));
  }
  const uint32_t change = ++g_extra_changes[&slot];
  const std::vector<int> taken = left;
  if (!path) return;
  // Only Giants: the other five haven't shown it, and there both are told at once as before.
  if (RunningGame() != "Giants") left.assign(1, -1);
  AfterGone(left, [&slot, user, path = *path, taken, change] {
    if (g_extra_changes[&slot] != change) return;
    const int free = FreeSlot(user, {}, taken);
    if (free >= 0 && PlaceFigureFromFile(free, path)) slot = free;
    REXLOG_INFO("Portal menu: {} {} slot {}", portal::FigureLogName(path),
                slot >= 0 ? "placed in" : "could not be placed in", free);
  });
}

// `slot` is one of the globals above. The previous one's progress first (a vehicle's, a trap's).
void SetExtraFigure(int& slot, uint32_t user, const std::optional<std::filesystem::path>& path) {
  std::vector<int> before;
  if (slot >= 0) before.push_back(slot);
  for (const int* other : VehiclesBeside(slot)) before.push_back(*other);
  AfterSave(before, "the figure before it",
            [&slot, user, path] { PutExtraFigure(slot, user, path); });
}

// One vehicle for all: the first one on is everybody's, in the first place, also when player 1's was taken off and another
// player's is left. True if there is one.
bool FirstVehicleForAll() {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software || GameCompanionKind() != CompanionKind::kVehicle || OwnVehicles()) return false;
  for (uint32_t user = 0; user < g_vehicle_slots.size(); ++user) {
    if (g_vehicle_slots[user] < 0 || !software->HasFigure(g_vehicle_slots[user])) continue;
    if (user) {
      std::swap(g_vehicle_slots[0], g_vehicle_slots[user]);
      g_sidekick_user = user;
    }
    return true;
  }
  return false;
}

// The game went from its story to a race or back (SetOneVehicleForAll). To the story: player 1's vehicle stays for all, the
// others' go off, else the game stops with "too many vehicles". To a race: the shared one is its picker's.
void VehiclesFollowTheMode() {
  if (GameCompanionKind() != CompanionKind::kVehicle) return;
  if (OwnVehicles()) {
    const uint32_t user = g_sidekick_user % uint32_t(g_vehicle_slots.size());
    if (user && g_vehicle_slots[user] < 0) std::swap(g_vehicle_slots[0], g_vehicle_slots[user]);
    return;
  }
  if (g_vehicle_slots[0] >= 0) g_sidekick_user = 0;
  if (!FirstVehicleForAll()) return;
  std::vector<int> others;
  for (const int* other : VehiclesBeside(g_vehicle_slots[0])) others.push_back(*other);
  if (others.empty()) return;
  REXLOG_INFO("Portal menu: back in the story, one vehicle stays for all players");
  AfterSave(others, "the other players' vehicles", [] {
    portal::SoftwarePortal* software = GetSoftwarePortal();
    if (!software || OwnVehicles()) return;
    for (int* other : VehiclesBeside(g_vehicle_slots[0])) {
      if (software->HasFigure(*other)) RemoveFigureFromSlot(*other);
      *other = -1;
    }
  });
}

void SetPortalItem(uint32_t user, const std::optional<std::filesystem::path>& path) {
  SetExtraFigure(g_item_slot, user, path);
}

void SetPortalSidekick(uint32_t user, const std::optional<std::filesystem::path>& path) {
  SetExtraFigure(CompanionSlot(user), user, path);
  g_sidekick_user = user;
}

// An item change waits until the player's Skylander is back in the game: putting the figure back
// and taking the item off in the same moment made the game ask for a Skylander again. So the
// figure goes back first, and the item follows once the game is no longer busy with figures
// (SetGameBusyProvider), at least 0.7 s later and at most 10 s. A sidekick change goes the same
// way, together with an item change if both are pending. Each player's vehicle change waits for itself: two swap wheels can
// close within the same second.
struct PendingItem {
  uint32_t user = 0;
  bool item = false;  // an item change is pending
  std::optional<std::filesystem::path> path;  // nullopt: take it off
  struct Sidekick {
    uint32_t user = 0;
    std::optional<std::filesystem::path> path;  // nullopt: take it off
  };
  std::vector<Sidekick> sidekicks;  // one at most, except for vehicles: one per player
  uint64_t serial = 0;
};
std::mutex g_item_mutex;
std::condition_variable g_item_cv;
std::optional<PendingItem> g_pending_item;
uint64_t g_item_serial = 0;
bool g_item_stop = false;
std::thread g_item_thread;
std::function<bool()> g_game_busy;  // guarded by g_provider_mutex
rex::ui::WindowedAppContext* g_item_app_context = nullptr;

void ItemThread() {
  std::unique_lock lock(g_item_mutex);
  while (true) {
    g_item_cv.wait(lock, [] { return g_item_stop || g_pending_item.has_value(); });
    if (g_item_stop) return;
    const PendingItem item = *g_pending_item;
    const auto start = Clock::now();
    while (true) {
      g_item_cv.wait_for(lock, std::chrono::milliseconds(50));
      if (g_item_stop) return;
      if (!g_pending_item || g_pending_item->serial != item.serial) break;  // replaced
      const auto waited = Clock::now() - start;
      if (waited < std::chrono::milliseconds(700)) continue;
      std::function<bool()> busy;
      {
        std::lock_guard provider_lock(g_provider_mutex);
        busy = g_game_busy;
      }
      lock.unlock();
      const bool still_busy = busy && busy();
      lock.lock();
      if (g_item_stop) return;
      if (!g_pending_item || g_pending_item->serial != item.serial) break;
      if (still_busy && waited < std::chrono::seconds(10)) continue;
      g_pending_item.reset();
      if (g_item_app_context) {
        g_item_app_context->CallInUIThread([item] {
          if (item.item) SetPortalItem(item.user, item.path);
          for (const PendingItem::Sidekick& sidekick : item.sidekicks) SetPortalSidekick(sidekick.user, sidekick.path);
        });
      }
      break;
    }
  }
}

// Adds to a pending change (an item and a sidekick change can wait together).
PendingItem& PendingChange() {
  if (!g_pending_item) g_pending_item = PendingItem{};
  g_pending_item->serial = ++g_item_serial;
  if (!g_item_thread.joinable()) g_item_thread = std::thread(ItemThread);
  g_item_cv.notify_all();
  return *g_pending_item;
}

void ScheduleItemChange(uint32_t user, std::optional<std::filesystem::path> path) {
  std::lock_guard lock(g_item_mutex);
  PendingItem& change = PendingChange();
  change.user = user;
  change.item = true;
  change.path = std::move(path);
}

void ScheduleSidekickChange(uint32_t user, std::optional<std::filesystem::path> path) {
  const bool own_slot = OwnVehicles();
  std::lock_guard lock(g_item_mutex);
  PendingItem& change = PendingChange();
  std::erase_if(change.sidekicks, [&](const PendingItem::Sidekick& other) { return !own_slot || other.user == user; });
  change.sidekicks.push_back({user, std::move(path)});
}

void StopItemThread() {
  {
    std::lock_guard lock(g_item_mutex);
    g_item_stop = true;
    g_pending_item.reset();
  }
  g_item_cv.notify_all();
  if (g_item_thread.joinable()) g_item_thread.join();
}
// --- Menu input ---------------------------------------------------------------------------------

struct Actions {
  bool up = false, down = false, left = false, right = false;
  bool accept = false, back = false, details = false, lb = false, rb = false, lt = false,
       rt = false;
  bool take_off = false;  // Y: take the item off the portal
  bool open_again = false;  // the open button (chord) again: back, or while hidden, come up now
  bool pin = false, forget = false;  // R3, L3: pin or remove the entry in the Recent tab
  bool options = false;   // Start: options (shown games, only my figures, leave the portal)

  bool Any() const {
    return up || down || left || right || accept || back || details || lb || rb || lt || rt || take_off || options;
  }
};

// Edge and key-repeat detection for one controller.
class PadReader {
 public:
  Actions Read(const rex::input::X_INPUT_GAMEPAD& pad) {
    Actions a;
    const uint16_t buttons = pad.buttons;
    auto pressed = [&](uint16_t bit) { return (buttons & bit) && !(prev_ & bit); };
    a.accept = pressed(rex::input::X_INPUT_GAMEPAD_A);
    a.back = pressed(rex::input::X_INPUT_GAMEPAD_B);
    a.details = pressed(rex::input::X_INPUT_GAMEPAD_X);
    a.take_off = pressed(rex::input::X_INPUT_GAMEPAD_Y);
    // On release and only alone: both sticks pressed together open the player menu.
    constexpr uint16_t kSticks = rex::input::X_INPUT_GAMEPAD_LEFT_THUMB | rex::input::X_INPUT_GAMEPAD_RIGHT_THUMB;
    if (buttons & kSticks) {
      sticks_seen_ |= buttons & kSticks;
    } else {
      a.pin = sticks_seen_ == rex::input::X_INPUT_GAMEPAD_RIGHT_THUMB;
      a.forget = sticks_seen_ == rex::input::X_INPUT_GAMEPAD_LEFT_THUMB;
      sticks_seen_ = 0;
    }
    a.options = pressed(rex::input::X_INPUT_GAMEPAD_START);
    a.lb = pressed(rex::input::X_INPUT_GAMEPAD_LEFT_SHOULDER);
    a.rb = pressed(rex::input::X_INPUT_GAMEPAD_RIGHT_SHOULDER);
    const bool lt = pad.left_trigger > 128, rt = pad.right_trigger > 128;
    a.lt = lt && !prev_lt_;
    a.rt = rt && !prev_rt_;
    prev_lt_ = lt;
    prev_rt_ = rt;
    // The open button again closes the menu (while it still waits hidden: brings it up, Draw).
    if (menu_input::IsOpenChord(buttons) && !menu_input::IsOpenChord(prev_)) a.back = a.open_again = true;
    const float lx = float(int16_t(pad.thumb_lx)) / 32767.0f;
    const float ly = float(int16_t(pad.thumb_ly)) / 32767.0f;
    const bool dirs[4] = {
        (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_UP) || ly > 0.55f,
        (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_DOWN) || ly < -0.55f,
        (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_LEFT) || lx < -0.55f,
        (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT) || lx > 0.55f,
    };
    bool* outs[4] = {&a.up, &a.down, &a.left, &a.right};
    const auto now = Clock::now();
    for (int i = 0; i < 4; ++i) {
      if (dirs[i] && !held_[i]) {
        *outs[i] = true;
        next_repeat_[i] = now + std::chrono::milliseconds(350);
      } else if (dirs[i] && now >= next_repeat_[i]) {
        *outs[i] = true;
        next_repeat_[i] = now + std::chrono::milliseconds(90);
      }
      held_[i] = dirs[i];
    }
    prev_ = buttons;
    return a;
  }

  // Nothing counts until every button of the opening press is released.
  bool Released(const rex::input::X_INPUT_GAMEPAD& pad) const {
    return uint16_t(pad.buttons) == 0 && pad.left_trigger < 30 && pad.right_trigger < 30;
  }

 private:
  uint16_t prev_ = 0;
  uint16_t sticks_seen_ = 0;
  bool prev_lt_ = false, prev_rt_ = false;
  bool held_[4] = {};
  Clock::time_point next_repeat_[4]{};
};

Actions ReadKeyboard() {
  Actions a;
  auto key = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  auto once = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  a.up = key(ImGuiKey_UpArrow) || key(ImGuiKey_W);
  a.down = key(ImGuiKey_DownArrow) || key(ImGuiKey_S);
  a.left = key(ImGuiKey_LeftArrow) || key(ImGuiKey_A);
  a.right = key(ImGuiKey_RightArrow) || key(ImGuiKey_D);
  // The same keys the keyboard controller emulation uses: Space/Enter = A, Backspace = B,
  // L = X, P = Y, 1/3 = LB/RB, Q/E = LT/RT.
  a.accept = once(ImGuiKey_Enter) || once(ImGuiKey_KeypadEnter) || once(ImGuiKey_Space);
  a.back = once(ImGuiKey_Escape) || once(ImGuiKey_Backspace);
  a.details = once(ImGuiKey_L) || once(ImGuiKey_Tab);
  a.take_off = once(ImGuiKey_P);
  a.pin = once(ImGuiKey_F);
  a.forget = once(ImGuiKey_Delete);
  a.options = once(ImGuiKey_O);
  a.lb = once(ImGuiKey_1);
  a.rb = once(ImGuiKey_3);
  a.lt = once(ImGuiKey_Q);
  a.rt = once(ImGuiKey_E);
  return a;
}

void Merge(Actions& into, const Actions& from) {
  into.up |= from.up;
  into.down |= from.down;
  into.left |= from.left;
  into.right |= from.right;
  into.accept |= from.accept;
  into.back |= from.back;
  into.details |= from.details;
  into.lb |= from.lb;
  into.rb |= from.rb;
  into.lt |= from.lt;
  into.rt |= from.rt;
  into.take_off |= from.take_off;
  into.pin |= from.pin;
  into.forget |= from.forget;
  into.options |= from.options;
}

// --- Whose menu it is ---------------------------------------------------------------------------

// Each frame of an open menu: does it close although its player didn't close it? The player's controller dropped out and
// somebody else waits for the game: as with B, after a moment for it to come back. Alone with it the menu stays open, so the
// game doesn't go on without a controller. Or the player does nothing any more and another one closes it: B held, F6 or Esc.
class MenuGuard {
 public:
  bool Closes(const char* menu, uint32_t player, bool from_keyboard) {
    const ImGuiIO& io = ImGui::GetIO();
    const Actions keys = ReadKeyboard();
    const bool mouse = io.MouseDelta.x != 0 || io.MouseDelta.y != 0 || io.MouseWheel != 0 || io.MouseClicked[0];
    watch_ = menu_input::WatchMenu(mouse || keys.Any() || keys.pin || keys.forget);
    if (watch_.left && !from_keyboard) {
      REXLOG_INFO("{}: player {}'s controller is gone; it closes for the others", menu, player + 1);
      return true;
    }
    // Over the picture of the others, who play on: their B can't close it, so it goes by itself.
    if (watch_.quiet) {
      REXLOG_INFO("{}: player {} did nothing for 30 s while the others play on; it closes", menu, player + 1);
      return true;
    }
    const bool esc = watch_.may_close && !menu_input::KeyboardSteersMenu() && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (!watch_.pad_closes && !esc) return false;
    REXLOG_INFO("{}: player {} did nothing for a while, another player closes it ({})", menu, player + 1,
                esc ? "Esc" : "B held");
    return true;
  }
  void Reset() { watch_ = {}; }
  // Another player's controller could close it now: the buttons' line says so.
  bool Offers() const { return watch_.pad_may; }

 private:
  menu_input::MenuWatch watch_;
};

// --- The dialog ---------------------------------------------------------------------------------

// One line of the version list: what it puts on the portal.
struct Choice {
  std::string label;
  std::string badge;
  std::vector<const SkylanderInfo*> figures;
  // A trap's line for a villain (Core of Light discussion #79): the player's trap file that holds it (`holding`; then
  // figures[0] is that file's shape, for the picture), else a new trap of the card's shape (`trap_shape`) with the
  // villain inside.
  const portal::TrapVillain* villain = nullptr;
  std::filesystem::path holding;
  const SkylanderInfo* trap_shape = nullptr;
};

// "Blast Zone" + "Fire Kraken": Swap Force names a combination after the top's first word and
// the bottom's last ("Blast Kraken"). A matching pair keeps the swapper's own name.
std::string ComboName(const std::vector<const SkylanderInfo*>& figures) {
  if (figures.empty()) return {};
  if (figures.size() == 2) {
    if (IsOwnBottom(*figures[0], figures[1])) {
      return portal::DisplayName(portal::SwapperBaseName(*figures[0]));
    }
    const std::string top(portal::CharacterName(*figures[0]));
    const std::string bottom(portal::CharacterName(*figures[1]));
    if (!top.empty() && !bottom.empty()) {
      return top.substr(0, top.find(' ')) + " " + bottom.substr(bottom.rfind(' ') + 1);
    }
    return portal::DisplayName(portal::SwapperBaseName(*figures[0])) + " / " +
           portal::DisplayName(portal::SwapperBaseName(*figures[1]));
  }
  return FigureName(*figures[0]);
}

// The same for the screen: a creation crystal goes by its Imaginator's own name, as on its card (under the portal stood the
// catalog's "Fire Knight 0", auraoflucario991 on Discord, 2026-12-22). Not for the log (g_imaginator_names). And a real
// toy's copy beside the player's own figure says so.
std::string ShownName(const SkylanderInfo& sky) {
  const auto it = g_imaginator_names.find(&sky);
  return it == g_imaginator_names.end() ? WithToyNote(FigureName(sky), sky) : it->second;
}
std::string ShownComboName(const std::vector<const SkylanderInfo*>& figures) {
  if (figures.size() == 1) return ShownName(*figures[0]);
  return figures.empty() ? std::string() : WithToyNote(ComboName(figures), *figures[0]);  // a Swapper's level is its top's
}

// A small rounded label; returns its width.
float Pill(ImDrawList* dl, ImVec2 pos, std::string_view text, ImU32 bg, ImU32 fg,
           float size = 14) {
  const ImVec2 ts = TextSize(BoldFont(), S(size), text);
  const ImVec2 end{pos.x + ts.x + S(14), pos.y + ts.y + S(4)};
  dl->AddRectFilled(pos, end, bg, S(8));
  Label(dl, BoldFont(), S(size), {pos.x + S(7), CapCentredY((pos.y + end.y) / 2, S(size))}, fg,
        text);
  return end.x - pos.x;
}

float PillWidth(std::string_view text, float size = 14) {
  return TextSize(BoldFont(), S(size), text).x + S(14);
}

// A trap put on is the one played last from now on, also when the game doesn't write to it: with two traps of one
// shape the card stands for the newer file (IndexOwned), and it kept bringing the other one (Core of Light #252).
// Only the file's time changes. Other companions are one file per kind; their time stays the game's.
void MarkTrapPlayedLast(const std::filesystem::path& path) {
  std::error_code ec;
  std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now(), ec);
  if (ec) REXLOG_WARN("Portal menu: could not set a trap file's time: {}", ec.message());
}

class PortalMenuDialog final : public rex::ui::ImGuiDialog {
 public:
  PortalMenuDialog(rex::ui::ImGuiDrawer* drawer, std::function<void()> on_done, DeviceId device,
                   uint32_t user, bool from_keyboard, bool auto_opened,
                   const std::vector<std::filesystem::path>& quick_paths = {},
                   const std::vector<const SkylanderInfo*>& quick_figures = {},
                   const std::optional<portal::NetworkGuestFigure>& quick_guest = {})
      : ImGuiDialog(drawer),
        on_done_(std::move(on_done)),
        device_(device),
        user_(user),
        player_(PlayerIndexOfUser(user)),
        keyboard_(from_keyboard),
        auto_opened_(auto_opened) {
    // A quick swap shows nothing, so the others play on: only this player's controllers are kept from the game.
    own_input_only_ = !quick_paths.empty() || quick_guest;
    if (own_input_only_) {
      menu_input::SetUserHidden(user_, true);
    } else {
      menu_input::SetMenuOpen(true);
      // The settings menu (F4, Back + RB) closes it like B: the lifted figure goes back.
      menu_input::SetMenuCloser([this] { Cancel(); });
      // The game asks this player for a Skylander while others play (theirs fell): the others fight on.
      // Not when the keyboard steers it for a player without a controller: it plays as another one, whose Skylander
      // would walk with every key.
      const std::optional<DeviceId> keys = menu_input::KeyboardDevice();
      const bool own_controls = !keyboard_ || (keys && menu_input::UserOf(*keys) == user_);
      if (auto_opened_ && own_controls && !OtherPlayersFigures(user_).empty()) {
        menu_input::SetMenuOwner(user_);
        REXLOG_INFO("Portal menu: only player {}'s controllers are the menu's, the others play on", player_ + 1);
      }
      // The mouse goes with the keyboard, also when that isn't a controller of its own.
      menu_input::SetMenuSteeredBy(user_, device_, keyboard_ || menu_input::KeyboardUser() == user_);
    }
    // The keyboard steers the menu of the player it plays as.
    const std::optional<DeviceId> keyboard = menu_input::KeyboardDevice();
    keyboard_controls_ = keyboard_ || (keyboard && menu_input::UserOf(*keyboard) == user_);
    // The hints start with what opened the menu.
    menu_draw::UseKeyboardHints(keyboard_, true);
    software_ = GetSoftwarePortal() != nullptr;
    companion_request_ = CompanionRequest();
    if (software_) {
      std::vector<std::filesystem::path> others_files;
      for (const OtherFigure& other : OtherPlayersFigures(user_)) {
        // A real toy's copy or a friend's figure from their own PC has no file here, so it takes none.
        const auto source = GetSoftwarePortal()->Source(other.slot);
        if (!source) continue;
        taken_.emplace_back(source->lexically_normal(), other.owner);
        others_files.push_back(source->lexically_normal());
      }
      library_.SetOthersFiles(std::move(others_files));
      asks_ = !companion_request_ && AsksForToys(user_);
      library_.SetRealToysOnly(asks_);
      // A co-op guest's pad: their own figures are the menu, this PC's one tab behind them (decision #64; a player,
      // 2026-12-24: the other tabs were the host's without a word, and the progress went onto the friend's figure). Each
      // guest's from their own block, found by the player their pad plays as (more guests, SkylandersCoop plan step 5).
      guest_slot_ = GuestSlotOf(device_);
      if (guest_slot_ >= 0) LoadGuestFigures();
      library_.Build(user_);
      // After Build, which knows the chase figures by their files' names.
      for (const OtherFigure& other : OtherPlayersFigures(user_)) taken_versions_.emplace_back(other.sky, other.owner);
      // Asked for a trap or a vehicle: the Skylander stays on (lifting it made the game forget the
      // request); it comes off only if the player picks another Skylander after all. The same in a
      // game that keeps it on (KeepSkylanderOnWhileMenuOpen, Giants: its gold, #99), unless the player wants it off.
      stays_on_ = companion_request_.has_value() || (g_keep_on_open.load() && !REXCVAR_GET(portal_menu_take_off));
      // A quick swap that only asks changes nothing on the portal, so their Skylander plays on.
      if (asks_ && !quick_paths.empty()) stays_on_ = true;
      CountForTeam(user_, OwnSlots(user_));
      lift_time_ = Clock::now();
      if (!stays_on_) TakeOff();
      // What this player has on the portal, for the cards' pills: the Skylander just lifted (back on
      // with B), one left on (asked for a trap or a vehicle), and a real toy's copy, which stays.
      for (const LiftedFigure& figure : lifted_) {
        if (figure.sky) mine_on_.insert(library_.CharacterOf(*figure.sky, figure.data));
      }
      for (int slot : PlayerSkylanderSlots(user_)) {
        const SkylanderInfo* sky = FigureIn(slot);
        if (sky) {
          (IsRealPortalCopy(slot) ? mine_real_ : mine_on_)
              .insert(library_.CharacterOf(*sky, GetSoftwarePortal() ? GetSoftwarePortal()->Figure(slot)
                                                                     : std::optional<portal::FigureData>()));
        }
      }
      // The guest's own is on: the friend's of the same Skylander isn't.
      if (two_libraries_ && guest_on_ >= 0) mine_on_.clear();
      current_item_ = PortalItem();
      current_sidekick_ = PortalSidekick(user_);
      FindExtras();
      OpenFirstTab();
      if (companion_request_) OpenCompanionTab(*companion_request_);
      // On the one this player asks for already: A there withdraws it.
      if (const portal::FigureWish* wish = asks_ ? g_wishes.Of(user_) : nullptr) {
        const SkylanderInfo* sky = HostLibrary().SkyOfToy(wish->picked.front().uid);
        if (sky && library_.FromGuest()) SwapLibraries();
        if (sky && library_.Locate(sky, tab_, element_, selected_)) kind_ = CurrentTab().kind;
      }
    }
    // A quick swap (QuickSwap): the figures are chosen already; the dialog only lifts, waits and
    // places, and never comes up (the waiting state draws nothing).
    if (software_ && !quick_paths.empty()) {
      quick_ = true;
      ConfirmFiles(quick_paths, quick_figures);
      if (state_ != State::kWaiting) StartCancel();  // refused (on the real portal): put it back
    } else if (software_ && quick_guest && !quick_figures.empty()) {  // one of the co-op guest's own
      quick_ = true;
      ConfirmGuest(*quick_figures.front(), *quick_guest);
      if (state_ != State::kWaiting) StartCancel();
    }
    // Opened with a button, the figure was just lifted: the menu stays hidden while the game
    // reacts (the camera zooms out to the portal) and comes up with the game's own portal screen.
    // Without a lifted figure there is nothing to wait for.
    // The game plays on behind a menu that kept the Skylander on, so it is stopped (#26): its next frame waits until the
    // menu leaves its UI (rexglue-sdk frame_gate.h, as for the portal overview), or its own pause menu comes up behind ours.
    if (software_ && stays_on_ && g_pause_with_menu.load() && !auto_opened_ && !quick_ && !companion_request_ && !GameMayStop()) {
      REXLOG_INFO("Portal menu: the game plays on behind the menu, a friend's own copy plays along");
    } else if (software_ && stays_on_ && g_pause_with_menu.load() && !auto_opened_ && !quick_ && !companion_request_) {
      paused_game_ = true;
      still_picture_ = REXCVAR_GET(portal_menu_still_picture);
      if (still_picture_) {
        HoldGame();
        REXLOG_INFO("Portal menu: the game stands still behind the menu");
      } else {
        // Through the menu: a plain tap reaches the game only once the menu is closed (code review 2026-11-18).
        if (g_menu_pauses.fetch_add(1) == 0) menu_input::TapButtonThroughMenu(user_, kStartButton);
        REXLOG_INFO("Portal menu: the game paused behind the menu (Start)");
      }
    }
    // A swapper half of this player's still on the real portal after the lift (the other half came from the menu,
    // Core of Light #160): the game doesn't show its portal screen for a lone half, so the menu waited for its
    // fallback (portal_menu_open_delay_ms), and a second press in that time cancelled it. Nothing to wait for then.
    const bool real_half_left = software_ && !lifted_.empty() && RealLoneSwapperHalfOf(user_) != nullptr;
    revealed_ = auto_opened_ || !software_ || (lifted_.empty() && !save_wait_) || real_half_left;
    if (revealed_) reveal_time_ = Clock::now();
    if (real_half_left) REXLOG_INFO("Portal menu: a real half stays on for player {}, the menu comes up at once", player_ + 1);
    REXLOG_INFO("Portal menu: opened for player {}{}", player_ + 1,
                quick_               ? " (quick swap)"
                : companion_request_ ? " (the game asks for a trap or a vehicle)"
                : auto_opened_     ? " (the game asks for a Skylander)"
                                   : "");
  }

  ~PortalMenuDialog() override {
    if (state_ != State::kDone) ReleaseInput();
    ResumeGame();
    run::KeepModePage();  // the game ends with the page "Game mode" open
  }

  // Closes like the Back button: the lifted figure goes back on the portal.
  void Cancel() {
    if (state_ != State::kWaiting && state_ != State::kDone) StartCancel();
  }

  uint32_t user() const { return user_; }
  Clock::time_point opened_at() const { return opened_at_; }
  bool auto_opened() const { return auto_opened_; }
  bool revealed() const { return revealed_; }
  bool wants_back() const { return wants_back_; }

  // hybrid: the player put a figure on the real portal while the menu was open, so that one is theirs now, also when they
  // had just picked another. The menu closes without putting the lifted figure back, and the Skylander that is still on
  // (KeepSkylanderOnWhileMenuOpen) goes off once its progress is written; until 2026-12-26 it stayed and the toy never came
  // into play (Core of Light #323). `half`: the toy's, whose other half stays on. `usable`: the game can play it; a trap in
  // Giants or a later game's Skylander takes nobody off. False when the menu does nothing more about the figures on.
  bool RealFigurePlaced(SwapperHalf half, bool usable) {
    if (state_ == State::kDone) return false;
    if (state_ == State::kWaiting) {
      if (leave_ || !usable) return false;
      restore_ = false;
      if (asks_) return true;  // the toy this player just asked for: RealFigureArrived takes the rest off
      pending_paths_.clear();
      guest_pick_.reset();
    } else {
      LeaveModePage(false);
      pending_paths_.clear();
      restore_ = false;
      if (!held_extra_) item_change_ = sidekick_change_ = false;  // kept for a Skylander: the real one is it
      ResumeGame();
      state_ = State::kWaiting;
    }
    REXLOG_INFO("Portal menu: player {} put a figure on the real portal", player_ + 1);
    if (!usable) return false;
    // A whole swapper comes as two toys, one right after the other: then both of the menu's halves go.
    beside_ = toy_came_ && beside_ != half ? SwapperHalf::kNone : half;
    toy_came_ = true;
    if (save_wait_) return true;
    if (!lifted_.empty()) return false;
    TakeOff();
    return true;
  }

  // For a toy that waits outside the game (RoomFor): this player's Skylander is still on, or went off only just now.
  bool RoomMade() const { return !save_wait_ && (lifted_.empty() || Clock::now() - lift_time_ >= kRoomPause); }

  // The game started zooming out to the portal: come up shortly before its portal screen.
  void RevealSoon() {
    if (!revealed_) reveal_at_ = Clock::now() + std::chrono::milliseconds(600);
  }

  // The game shows its portal screen for this player: come up now if still waiting for it.
  void Reveal() {
    if (leave_ && !leave_asked_) leave_asked_ = Clock::now();
    if (revealed_ || state_ == State::kWaiting || state_ == State::kDone) return;
    revealed_ = true;
    reveal_time_ = Clock::now();
    REXLOG_INFO("Portal menu: shown {} ms after the open button",
                std::chrono::duration_cast<std::chrono::milliseconds>(reveal_time_ - lift_time_)
                    .count());
  }

  // The game wants the Skylander back that was taken off and takes no other
  // (PlayerSkylanderWantedBack): instead of the figures the menu says so, and A or B puts it back.
  // Taken off some other way than by this menu, it is `figure`.
  void WantBack(const std::optional<LiftedFigure>& figure) {
    if (state_ == State::kWaiting || state_ == State::kDone || !software_ || wants_back_) return;
    if (lifted_.empty() && figure) lifted_.push_back(*figure);
    std::vector<const SkylanderInfo*> figures;
    for (const LiftedFigure& figure : lifted_) {
      if (figure.sky) figures.push_back(figure.sky);
    }
    wanted_name_ = figures.empty() ? std::string() : ShownComboName(figures);
    wants_back_ = true;
    Reveal();
    state_ = State::kMessage;
    REXLOG_INFO("Portal menu: the game wants {} back from player {}",
                figures.empty() ? std::string("the Skylander") : ComboName(figures), player_ + 1);
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    // The co-op guest whose menu this is has gone: nobody can close it, and while it is open the game sees no controller
    // at all. As with B: a figure in hand goes back, unless it left with its guest (IsGoneNetworkFigure).
    if (state_ != State::kWaiting && state_ != State::kDone && CoopGuestGone(user_)) {
      REXLOG_INFO("Portal menu: player {} was a co-op guest who is gone; the menu closes", player_ + 1);
      StartCancel();
    }
    if (state_ == State::kWaiting || state_ == State::kDone || own_input_only_) {
      guard_.Reset();
    } else if (guard_.Closes("Portal menu", player_, keyboard_)) {
      StartCancel();
    }
    const QuietMouse quiet_mouse(io, !menu_input::KeyboardSteersMenu());
    // The game asks for a trap or a vehicle since this menu opened: what is chosen goes on at once, as in a menu opened
    // after the request, and the game isn't in its pause menu (it couldn't ask from there), so no B when this one closes.
    if (!companion_request_) {
      companion_request_ = CompanionRequest();
      if (companion_request_ && paused_game_ && still_picture_) {
        ResumeGame();
      } else if (companion_request_ && paused_game_) {
        paused_game_ = false;
        g_menu_pauses.fetch_sub(1);
        REXLOG_INFO("Portal menu: the game asks for a trap or a vehicle, no B for the pause");
      }
    }
    // Debug log: a frame of the menu that took long, and the menu's frames each second (both stall
    // its animation).
    struct SlowFrameLog {
      Clock::time_point start = Clock::now();
      ~SlowFrameLog() {
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        if (ms >= 8.0) REXLOG_DEBUG("Portal menu: a frame took {:.1f} ms", ms);
      }
    } slow_frame_log;
    ++frames_this_second_;
    if (Clock::now() - second_start_ >= std::chrono::seconds(1)) {
      REXLOG_DEBUG("Portal menu: {} frames in the last second", frames_this_second_);
      frames_this_second_ = 0;
      second_start_ = Clock::now();
    }
    SetScale(io.DisplaySize.y / 1080.0f);
    TrackMouse(io);
    if (save_wait_) {
      // The Skylander is still on: the game writes what it gained first. That can take seconds, so the player plays on with
      // it meanwhile, once they have picked.
      if (!save_wait_->Over()) {
        if (state_ == State::kWaiting && !leave_ && !plays_on_) {
          plays_on_ = true;
          ReleaseInput();
          own_input_only_ = true;  // from here on only this player's controllers, for the moment without a Skylander
        }
        return;
      }
      if (state_ == State::kWaiting && !restore_ && PickIsTaken()) {
        // On the real portal or another player's by now: the Skylander that is on stays.
        REXLOG_INFO("Portal menu: player {}: the one picked is in use by now, nothing changes", player_ + 1);
        save_wait_.reset();
        restore_ = true;
      } else {
        if (plays_on_) menu_input::SetUserHidden(user_, true);
        FinishTakeOff();
      }
      if (state_ == State::kWaiting && CoopGuestGone(user_)) {
        // Nobody is there any more for the one picked: as with B.
        restore_ = true;
        item_change_ = sidekick_change_ = false;
      } else if (state_ != State::kWaiting && (lifted_.empty() || RealLoneSwapperHalfOf(user_))) {
        Reveal();  // the game's portal screen won't come (the constructor's rules)
      }
    }
    if (state_ == State::kWaiting) {
      // Leaving with a Skylander that came off only now: the game first has to show its portal screen for this player
      // (0.9 s in Spyro's Adventure), and its "leave the game" there needs a moment. Without that screen nothing is pressed.
      if (leave_ && leave_lifted_) {
        const auto now = Clock::now();
        // The game asks only for its own two players; Spyro's Adventure's third and fourth leave with B as soon as their
        // Skylander is off (code review 2026-12-22: the wait held every controller for 5 s and nobody left).
        if (!leave_asked_ && user_ >= 2) leave_asked_ = lift_time_;
        if (leave_asked_ ? now - *leave_asked_ < std::chrono::milliseconds(700)
                         : now - lift_time_ < std::chrono::seconds(5)) {
          return;
        }
        if (!leave_asked_) leave_ = false;
      }
      // A quick swap waits longer: nobody picked anything, so the game has had no time yet to see
      // the figure gone.
      if (Clock::now() - lift_time_ >= std::chrono::milliseconds(quick_ ? 800 : 350)) {
        if (restore_) {
          RestoreLifted(user_, lifted_);
        } else {
          std::vector<int> preferred;
          for (const LiftedFigure& f : lifted_) preferred.push_back(f.slot);
          // A co-op guest's figure lifted here stays off now: off for that guest's add-on too, unless another of
          // that guest's own figures comes instead, which only this menu's own guest can pick (code review
          // 2026-12-14: its card kept "On the portal" and the add-on kept it on).
          GuestFiguresStayOff(lifted_, guest_pick_ ? guest_slot_ : -1);
          PlaceForPlayer(user_, pending_paths_, preferred);
          if (guest_pick_) PickNetworkFigure(guest_slot_, user_, *guest_pick_, preferred);
        }
        if (item_change_) ScheduleItemChange(user_, item_path_);
        // The companion the game asks for goes on at once: the game waits for it, so waiting until
        // it isn't busy held the vehicle back for 10 s (SuperChargersRecomp #8).
        if (sidekick_change_ && companion_request_) {
          SetPortalSidekick(user_, sidekick_path_);
        } else if (sidekick_change_) {
          ScheduleSidekickChange(user_, sidekick_path_);
        }
        // The game's own way out: "leave the game" on its portal screen for this player.
        // Again until the game stops asking (CloseAutoOpenedPortalMenu); players 3 and 4 aren't asked, once does it.
        if (leave_) {
          if (user_ < 2) {
            menu_input::TapButtonUntilEnd(user_, LeaveButton());
          } else {
            menu_input::TapButton(user_, LeaveButton());
            menu_input::NoteUserLeaves(user_);
          }
        }
        Finish();
      }
      return;
    }
    if (state_ == State::kDone) return;

    RefreshGuestFigures();
    Actions actions = ReadActions();
    // Opened by the game: an A meant for its own dialog doesn't pick a card (the owner's Chop Chop
    // on 2026-10-25, picked 0.9 s after the menu came up; SwapForceRecomp #72).
    if (auto_opened_ && Clock::now() - reveal_time_ < std::chrono::milliseconds(1000)) {
      actions.accept = false;
    }
    if (!revealed_) {
      // B: never mind, the figure goes back. The open button again: the player sees nothing yet and
      // wants the menu, so it comes up now (Core of Light #160: a second press within the wait used to
      // cancel it, and a player who kept pressing never saw it).
      if (actions.back && !actions.open_again) {
        StartCancel();
        return;
      }
      if (!actions.open_again && !ShouldReveal()) return;
      Reveal();
      actions = {};
    }
    if (!software_) state_ = State::kMessage;
    if (!run_offer_shown_ && state_ == State::kBrowsing) {
      run_offer_shown_ = true;
      if (!companion_request_ && (OpenPackPage() || OpenRunPage(false))) actions = {};
    }

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    if (first_frame_) {
      ImGui::SetNextWindowFocus();
      first_frame_ = false;
    }
    ImGui::Begin("##portal_menu", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int first_vertex = dl->VtxBuffer.Size;
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    if (NewLook() && state_ != State::kMessage) {
      DrawNewLook(dl, W, H, actions);
    } else if (NewLook()) {
      const MenuPage page = DrawMenuPage(dl, W, H, T(Text::kTitle), S(1400));
      const float r = S(230);
      const ImVec2 c{W / 2, page.a.y + S(270)};
      const ImU32 light = Rgba(150, 190, 240);
      DrawStonePortal(dl, c, r, light, false, Element::kNone, !menu_draw::Animated());
      DrawStonePortal(dl, c, r, light, true, Element::kNone, !menu_draw::Animated());
      const float below = c.y + r * kStonePortalBelow + S(40);
      DrawMessage(dl, {page.a.x - S(60), below - S(60)}, {page.b.x + S(60), below + S(120)}, actions);
      float x = page.hints.x;
      const int first_hint = dl->VtxBuffer.Size;
      for (const Button& h : FooterLine(page.b.x - page.a.x)) {
        x += Hint(dl, {x, page.hints.y}, h.glyph, h.colour, h.label, h.round, h.key);
      }
      CentreHints(dl, page, first_hint, x);
    } else {
      // The game stays visible, dimmed, around and slightly through the panel.
      dl->AddRectFilled({0, 0}, {W, H}, Rgba(6, 10, 30, 120));
      const ImVec2 p0{W * 0.06f, H * 0.07f}, p1{W * 0.94f, H * 0.93f};
      DrawPanel(dl, p0, p1);
      DrawHeader(dl, p0, p1);
      if (state_ == State::kMessage) {
        DrawMessage(dl, p0, p1, actions);
      } else {
        HandleInput(actions);
        DrawBody(dl, p0, p1);
      }
      DrawFooter(dl, p0, p1);
    }
    // Fades in over 0.2 s.
    FadeVertices(dl, first_vertex,
                 std::chrono::duration<float>(Clock::now() - reveal_time_).count() / 0.2f);
    ImGui::End();
  }

 private:
  enum class State {
    kBrowsing,
    kChoosing,
    kBuilding,
    kDetails,
    kOptions,
    kRun,  // a Soul Gem run's choice after a level, or its shop
    kOlderHint,  // older Skylanders are weaker in this game (SetOlderSkylanderHint)
    kMessage,
    kWaiting,
    kDone
  };

  // Hidden after the open button, the menu comes up with the game's own portal screen (Reveal from
  // AutoOpenPortalMenu); if the game doesn't show one (a second player just drops out), once it
  // is clearly not busy with the figure; at the latest after portal_menu_open_delay_ms.
  bool ShouldReveal() const {
    if (reveal_at_ && Clock::now() >= *reveal_at_) return true;
    const auto waited = Clock::now() - lift_time_;
    if (waited >= std::chrono::milliseconds(REXCVAR_GET(portal_menu_open_delay_ms))) return true;
    if (waited < std::chrono::milliseconds(700)) return false;
    std::function<bool()> busy;
    {
      std::lock_guard lock(g_provider_mutex);
      busy = g_game_busy;
    }
    return busy && !busy();
  }

  // The companions' tab (Library::AddCompanionTab), on the row of the element the game asks for
  // if it has one; vehicles on the row of the terrain asked for, on its first card of that element.
  void OpenCompanionTab(Element wanted) {
    const std::optional<size_t> index = library_.AddCompanionTab();
    if (!index) return;
    tab_ = *index;
    element_ = selected_ = scroll_row_ = 0;
    followed_row_ = SIZE_MAX;  // follow the choice again
    const Tab& tab = library_.tabs()[tab_];
    if (const std::string terrain = CompanionTerrain(); !terrain.empty()) {
      // The rows are sorted by the terrains' names, so the row is found by its cards' trait.
      for (size_t r = 0; r < tab.rows.size(); ++r) {
        const auto& row = tab.rows[r];
        const auto trait = row.empty() ? std::nullopt : TraitOf(library_.characters()[row.front()].versions.front().sky);
        if (!trait || trait->image != terrain) continue;
        element_ = r;
        for (size_t c = 0; wanted != Element::kNone && c < row.size(); ++c) {
          const Character& character = library_.characters()[row[c]];
          const Element element = character.element != Element::kNone ? character.element
                                                                       : ElementOf(*character.versions.front().sky);
          if (element == wanted) {
            selected_ = c;
            break;
          }
        }
        return;
      }
      return;
    }
    if (wanted == Element::kNone) return;  // any will do: the first row
    for (size_t e = 0; e < tab.elements.size(); ++e) {
      if (tab.elements[e] == wanted) {
        element_ = e;
        break;
      }
    }
  }

  // Recent opens first, on its first Skylander (the item and sidekick cards before it are there
  // to take off, not to be picked by a quick A); with nothing in it, the lifted figure's character. In the new look it takes
  // a few figures to open first: one or two on a page made for columns look like an empty menu.
  void OpenFirstTab() {
    if (two_libraries_ && !companion_request_) {
      OpenOwnTab();
      return;
    }
    tab_ = element_ = selected_ = scroll_row_ = 0;
    followed_row_ = SIZE_MAX;  // follow the choice again
    if (!library_.recent().empty()) selected_ = extras_.size();
    const bool few = library_.recent().empty() || (menu_draw::NewLook() && library_.recent().size() < 3);
    if (few && extras_.empty() && library_.tabs().size() > 1) {
      selected_ = 0;
      tab_ = 1;
      // The favourites and "All" come right after Recent: with nothing to open there, a game tab.
      while (tab_ + 1 < library_.tabs().size() && (library_.tabs()[tab_].favourites || library_.tabs()[tab_].all)) ++tab_;
      for (const LiftedFigure& figure : lifted_) {
        if (figure.sky && library_.Locate(figure.sky, tab_, element_, selected_)) break;
      }
    }
    kind_ = CurrentTab().kind;  // LT/RT keeps the kind that is open now, not the one before
  }

  // --- input ---

  void TrackMouse(ImGuiIO& io) {
    if (!mouse_start_) {
      mouse_start_ = io.MousePos;
    } else if (!mouse_moved_ && ImGui::IsMousePosValid(&io.MousePos) &&
               ImGui::IsMousePosValid(&*mouse_start_)) {
      const float dx = io.MousePos.x - mouse_start_->x, dy = io.MousePos.y - mouse_start_->y;
      mouse_moved_ = dx * dx + dy * dy > S(12) * S(12);
    }
  }

  bool MouseSelects(ImVec2 a, ImVec2 b) const {
    const ImGuiIO& io = ImGui::GetIO();
    return mouse_moved_ && ImGui::IsMouseHoveringRect(a, b) &&
           (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f);
  }

  Actions ReadActions() {
    Actions actions;
    // Every controller of this player steers the menu, and nobody else's.
    const std::vector<DeviceId> pads = menu_input::MenuPads(user_, device_);
    bool pads_released = true;
    for (DeviceId id : pads) {
      const std::optional<rex::input::X_INPUT_GAMEPAD> pad = menu_input::ReadPad(id);
      if (!pad) continue;
      PadReader& reader = pad_readers_[uint64_t(id)];
      pads_released = pads_released && reader.Released(*pad);
      const Actions read = reader.Read(*pad);
      if (!waiting_for_release_) Merge(actions, read);
      if (!waiting_for_release_ && read.Any()) menu_draw::UseKeyboardHints(false);
    }
    if (waiting_for_release_) {
      const bool keys_released =
          !ImGui::IsKeyDown(ImGuiKey_F6) && !ImGui::IsKeyDown(ImGuiKey_Enter);
      if (pads_released && keys_released) waiting_for_release_ = false;
      return {};
    }
    // Without a controller of this player's the keyboard helps out, as the mouse does (KeyboardSteersMenu).
    if (keyboard_controls_ || (menu_input::PadsOfUser(user_).empty() && menu_input::KeyboardSteersMenu())) {
      const Actions keys = ReadKeyboard();
      if (keys.Any()) menu_draw::UseKeyboardHints(true);
      Merge(actions, keys);
    }
    return actions;
  }

  const Tab& CurrentTab() const { return library_.tabs()[tab_]; }
  // The stats of the owner's file of the figure (the one played last), for traits kept on it.
  const portal::FigureStats* OwnedStats(const SkylanderInfo* sky) const {
    const OwnedFigure* owned = FileOf(sky);
    return owned && owned->stats ? &*owned->stats : nullptr;
  }
  // What the figure holds that the menu shows as `sky`: a file of this PC or the co-op guest's own figure, whichever
  // library is on the screen, never the owner's of the same Skylander for a guest's (Discord, 2026-12-22: a friend's
  // figures showed the host's level and gold).
  const OwnedFigure* FileOf(const SkylanderInfo* sky) const { return library_.Owned(sky); }

  // A creation crystal card in a Soul Gem run (Core of Light #71): locked only when every crystal on it is, each by
  // its own file's Imaginator class; one free or empty crystal leaves the card open (its list picks the crystal).
  // Only the crystals with a file count: a card also lists the catalog's other versions of the toy, which the menu
  // can't put on (Imaginators' toys are signed), and those, without stats, kept every card open (2026-12-03 test).
  bool CrystalCardLocked(const Character& character) const {
    if (!run::Active()) return false;
    bool any = false;
    for (const Version& v : character.versions) {
      if (!v.sky || !library_.Owned(v.sky)) continue;
      if (!run::CrystalLocked(*v.sky, OwnedStats(v.sky))) return false;
      any = true;
    }
    return any;
  }

  // The padlock on a card. Companions go on another way: of them only what the run locks as an item (run_items_locked).
  bool CardLocked(const Character& character, const SkylanderInfo& shown) const {
    if (run::ExtraLocked(shown)) return true;
    return !character.item && !character.sidekick && (run::Locked(shown) || CrystalCardLocked(character));
  }

  size_t ItemCount() const {
    const Tab& tab = CurrentTab();
    if (tab.recent) return extras_.size() + library_.recent().size();
    return tab.rows.empty() ? 0 : tab.rows[element_].size();
  }

  const Character* SelectedCharacter() const {
    const Tab& tab = CurrentTab();
    if (tab.recent && selected_ < extras_.size()) return &library_.characters()[extras_[selected_]];
    if (tab.recent || tab.rows.empty() || tab.rows[element_].empty()) return nullptr;
    const auto& chars = tab.rows[element_];
    return &library_.characters()[chars[std::min(selected_, chars.size() - 1)]];
  }

  // --- a co-op guest's two libraries ---
  //
  // `library_` is the one on the screen, `other_library_` waits behind it: LT / RT go through the tabs of both, the
  // guest's own first, and swap them on the way (SwitchTab).

  // The guest's list, when it has a figure this game knows. Without one (an older add-on, a guest without files) the menu
  // is the host's as for any player, with a line that says so (ShowsFriendNote).
  void LoadGuestFigures() {
    const std::vector<portal::NetworkGuestFigure> listed = NetworkGuestFigures(guest_slot_);
    guest_on_ = NetworkGuestFigureOn(guest_slot_);
    other_library_.SetGuest(guest_slot_, listed);
    other_library_.SetMarksOf(guest_slot_);
    other_library_.Build(user_);
    const size_t known = other_library_.GuestCount();
    two_libraries_ = known > 0;
    library_.SetMarksOf(guest_slot_);
    if (two_libraries_) library_.SetFriendTitle(T(Text::kFriendFigures));
    REXLOG_INFO("Co-op: player {}'s own figures: {} listed, {} this game knows", PlayerIndexOfUser(user_) + 1, listed.size(),
                known);
  }

  Library& HostLibrary() { return library_.FromGuest() ? other_library_ : library_; }

  // The other library onto the screen, on its first tab. What was built from the one before goes.
  void SwapLibraries() {
    std::swap(library_, other_library_);
    FindExtras();
    build_[0].columns.clear();
    build_[1].columns.clear();
    tab_ = element_ = selected_ = scroll_row_ = 0;
    followed_row_ = SIZE_MAX;  // follow the choice again
  }

  // The guest's own figures: on the one on the portal, else the first game's tab. With none that may play now, the
  // friend's.
  void OpenOwnTab() {
    if (!library_.FromGuest()) SwapLibraries();
    if (library_.characters().empty()) SwapLibraries();
    tab_ = element_ = selected_ = scroll_row_ = 0;
    followed_row_ = SIZE_MAX;  // follow the choice again
    const SkylanderInfo* on = library_.FromGuest() ? library_.GuestSky(guest_on_) : nullptr;
    if (!on || !library_.Locate(on, tab_, element_, selected_)) {
      const auto skipped = [&] { return library_.FromGuest() ? CurrentTab().recent || CurrentTab().favourites || CurrentTab().all : CurrentTab().items; };
      while (tab_ + 1 < library_.tabs().size() && skipped()) ++tab_;
    }
    kind_ = CurrentTab().kind;  // LT/RT keeps the kind that is open now, not the one before
  }

  // The card of this figure, in whichever library has it.
  bool GoTo(const SkylanderInfo* sky) {
    if (library_.Locate(sky, tab_, element_, selected_)) return true;
    if (!two_libraries_) return false;
    const size_t tab = tab_, element = element_, selected = selected_;
    SwapLibraries();
    if (library_.Locate(sky, tab_, element_, selected_)) return true;
    SwapLibraries();
    tab_ = tab;
    element_ = element;
    selected_ = selected;
    return false;
  }

  // The host's figures in a guest's menu: the line that says whose they are and where the progress stays. Not over the
  // magic items, which keep none.
  bool ShowsFriendNote() const { return guest_slot_ >= 0 && !library_.FromGuest() && !CurrentTab().items; }

  // The guest's figure with this entry is the one on the portal.
  bool GuestOn(const SkylanderInfo* sky) const {
    const OwnedFigure* owned = guest_on_ >= 0 ? library_.Owned(sky) : nullptr;
    return owned && owned->guest && owned->guest->index == guest_on_;
  }

  // Once a second: what the guest's figures hold comes after the list, and changes.
  void RefreshGuestFigures() {
    if (!library_.FromGuest()) return;
    if (Clock::now() - guest_read_ >= std::chrono::seconds(1)) {
      guest_read_ = Clock::now();
      const std::vector<const SkylanderInfo*> figures = PreviewFigures();
      const OwnedFigure* shown = figures.empty() ? nullptr : library_.Owned(figures.front());
      guest_named_ |= library_.RefreshGuest(shown && shown->guest ? shown->guest->index : -1, guest_on_);
    }
    // A crystal's card goes by its Imaginator's name: made again, on the same card.
    if (!guest_named_ || state_ != State::kBrowsing) return;
    guest_named_ = false;
    const std::vector<const SkylanderInfo*> figures = PreviewFigures();
    const size_t keep = selected_;
    RebuildLibrary();
    const Tab& tab = CurrentTab();
    if (tab.recent) selected_ = ItemCount() ? std::min(keep, ItemCount() - 1) : 0;
    for (size_t e = 0; !figures.empty() && e < tab.rows.size(); ++e) {
      for (size_t i = 0; i < tab.rows[e].size(); ++i) {
        const auto& versions = library_.characters()[tab.rows[e][i]].versions;
        if (std::none_of(versions.begin(), versions.end(), [&](const Version& v) { return v.sky == figures.front(); })) continue;
        element_ = e;
        selected_ = i;
        return;
      }
    }
  }

  const RecentEntry* SelectedRecent() const {
    if (!CurrentTab().recent || library_.recent().empty() || selected_ < extras_.size()) {
      return nullptr;
    }
    return &library_.recent()[std::min(selected_ - extras_.size(), library_.recent().size() - 1)];
  }

  // Nothing to ask for: no toy has a file yet.
  bool NoToysYet() const {
    return asks_ && !library_.FromGuest() && std::ranges::none_of(library_.characters(), [](const Character& c) { return !c.item && !c.sidekick; });
  }

  // A card on a game tab, or on the Favourites or "All" tab, which have the same cards.
  bool OnGameCardTab() const {
    const Tab& tab = CurrentTab();
    if (library_.FromFriend()) return false;  // a guest's favourites are their own figures
    return !tab.items && (tab.favourites || tab.all || (!tab.recent && !tab.game.empty()));
  }

  // The player who has this figure file on the portal, if it's another one.
  std::optional<uint32_t> TakenBy(const std::filesystem::path& path) const {
    // Asked for every card in every frame: compared as they are. ConfirmFiles looks again, with the path cleaned up.
    for (const auto& [file, owner] : taken_) {
      if (file == path) return owner;
    }
    return std::nullopt;
  }
  // Another player has this version on, or the file it would go on with. A guest's own figure is nobody else's.
  std::optional<uint32_t> TakenBy(const SkylanderInfo* sky) const {
    if (library_.FromGuest()) return std::nullopt;
    for (const auto& [version, owner] : taken_versions_) {
      if (SameVersion(sky, version)) return owner;
    }
    const OwnedFigure* owned = taken_.empty() ? nullptr : library_.Owned(sky);
    return owned ? TakenBy(owned->path) : std::nullopt;
  }
  std::optional<uint32_t> TakenBy(const Version& version) const {
    const auto owner = TakenBy(version.sky);
    return owner ? owner : TakenBy(version.bottom);
  }
  // A card is taken when each of its versions is: with a Legendary one free, the regular one is only taken in the list.
  std::optional<uint32_t> TakenBy(const Character& character) const {
    if (character.item || taken_versions_.empty()) return std::nullopt;
    std::optional<uint32_t> owner;
    for (const Version& v : character.versions) {
      owner = TakenBy(v);
      if (!owner) return std::nullopt;
    }
    return owner;
  }
  std::optional<uint32_t> TakenBy(const RecentEntry& entry) const {
    for (const auto& path : entry.paths) {
      if (auto owner = TakenBy(path)) return owner;
    }
    for (const SkylanderInfo* sky : entry.figures) {
      if (auto owner = TakenBy(sky)) return owner;
    }
    return std::nullopt;
  }

  // The current tab's versions first (Series 2 and LightCore in the Giants tab), then the rest.
  std::vector<Choice> ChoicesFor(const Character& character) const {
    std::vector<Choice> choices;
    const std::string& game = CurrentTab().game;
    for (int pass = 0; pass < 2; ++pass) {
      for (const Version& v : character.versions) {
        if (!game.empty() && (v.sky->game == game) != (pass == 0)) continue;
        if (game.empty() && pass == 1) continue;
        // Crystals and chests of one kind (SplitToys) by their file's name.
        std::string name = ShownName(*v.sky);
        // A guest's Swapper has its halves here: which one, where the name doesn't say it.
        if (const SwapperHalf half = portal::GetSwapperHalf(*v.sky);
            library_.FromGuest() && half != SwapperHalf::kNone && name.find('(') == std::string::npos) {
          name += std::string(" (") + T(half == SwapperHalf::kTop ? Text::kTop : Text::kBottom) + ")";
        }
        choices.push_back({WithFileNote(name, library_.SplitNote(v.sky)), portal::VersionBadge(*v.sky), {v.sky}});
      }
    }
    // A trap in Trap Team: after its shape (first, so A, A still places it as before), a line per villain of its
    // element, the six variant villains included (Core of Light discussion #79). The player's own trap holding that
    // villain goes on when there is one, else a new trap of the card's shape with the villain inside. The villains the
    // player has come first: Luminous, never caught, was right below a Light Owl holding Eye Five, one press too far
    // from a new trap (Core of Light #252).
    const SkylanderInfo* shape = ShownVersion(character).sky;
    if (GameCompanionKind() == CompanionKind::kTrap && character.sidekick && shape && shape->category == "Traps") {
      const size_t first_villain = choices.size();
      for (const portal::TrapVillain& villain : portal::AllTrapVillains()) {
        if (villain.trap_id != shape->id) continue;
        Choice line{std::string(villain.name), {}, {shape}, &villain, {}, shape};
        if (const OwnedFigure* owned = library_.TrapHolding(villain)) {
          line.holding = owned->path;
          if (owned->sky) line.figures = {owned->sky};
        }
        choices.push_back(std::move(line));
      }
      std::stable_partition(choices.begin() + first_villain, choices.end(),
                            [](const Choice& c) { return !c.holding.empty(); });
    }
    return choices;
  }

  // The one of an item card's toys that is on the portal, or nullptr.
  const SkylanderInfo* ItemOnPortal(const Character& character) const {
    if (!character.item || !current_item_) return nullptr;
    const bool here = std::any_of(character.versions.begin(), character.versions.end(),
                                  [&](const Version& v) { return v.sky == current_item_; });
    return here ? current_item_ : nullptr;
  }

  // The version a character's card stands for in the current tab, among the versions of the tab's game: the first one
  // the player has, which is the normal one (the catalog's order; checked for every card, 2026-12-22), else the first
  // (Series 2 Drobot in Giants). With portal_menu_card_last_played, and always for magic items, companions and
  // creation crystals (no normal one among them), the one played last. A file never played counts by its place, not its date: with a
  // folder of new figures the last one copied stood on the card, Dark Spyro for Spyro (auraoflucario991, 2026-12-22).
  // Without portal_menu_ask_version: OwnVersion.
  // Of an own figure with a real toy's copy beside it the card stands for the one played last, as when only that one could
  // be reached, until the player chose (portal_menu_ask_version = false keeps that, OwnVersion).
  const Version& ShownVersion(const Character& character) const {
    if (GoesOnAtOnce(character)) {
      if (const Version* own = OwnVersion(character)) return *own;
    }
    // A guest's one on the portal, as its card has the tick.
    for (const Version& v : character.versions) {
      if (library_.FromGuest() && GuestOn(v.sky)) return v;
    }
    // In a tab without a version from its own game ("only my figures", Library::Build) any version counts.
    const std::string game = character.HasVersionFrom(CurrentTab().game) ? CurrentTab().game : std::string();
    const Version* first = nullptr;
    const Version* best = nullptr;
    const OwnedFigure* best_owned = nullptr;
    const bool last_played = REXCVAR_GET(portal_menu_card_last_played) || character.item || character.sidekick ||
                             character.versions.front().sky->category == "Creation Crystals";
    // One that another player has on only when there is no other: the card shows what A can put on.
    const bool all_taken = TakenBy(character).has_value();
    for (const Version& v : character.versions) {
      if (!game.empty() && v.sky->game != game) continue;
      if (!all_taken && TakenBy(v)) continue;
      if (!last_played && best) break;
      if (!first) first = &v;
      for (const SkylanderInfo* sky : {v.sky, v.bottom}) {
        const OwnedFigure* owned = library_.Owned(sky);
        if (owned && (!best_owned || (EverPlayed(*owned) && (!EverPlayed(*best_owned) || owned->mtime > best_owned->mtime)))) {
          best_owned = owned;
          best = &v;
        }
      }
    }
    if (best) return LastPlayedSide(character, *best);
    if (first) return *first;
    // The tab's own game has none left: a version from another game.
    for (const Version& v : character.versions) {
      if (!all_taken && !TakenBy(v)) return v;
    }
    return character.versions.front();
  }

  // This version from the player's own file or from the real toy's copy, whichever was played last; itself where there is
  // only one of the two. A Swapper goes by its tops, or by its bottoms where the top is the same. Traps and vehicles by
  // their files' times alone (MarkTrapPlayedLast).
  const Version& LastPlayedSide(const Character& character, const Version& version) const {
    const auto play = [&](const SkylanderInfo* sky) {
      const OwnedFigure* owned = library_.Owned(sky);
      if (!owned) return portal::SidePlay{};
      return portal::SidePlay{character.sidekick || EverPlayed(*owned), int64_t(owned->mtime.time_since_epoch().count())};
    };
    const Version* last = &version;
    for (const Version& other : character.versions) {
      if (&other == &version || !SameVersion(other.sky, version.sky)) continue;
      const bool tops = other.sky != version.sky;
      if (library_.SideOf(tops ? other.sky : other.bottom) == portal::FileSide::kOnly) continue;
      if (portal::PlayedLater(play(tops ? last->sky : last->bottom), play(tops ? other.sky : other.bottom))) last = &other;
    }
    return *last;
  }

  // Whether A puts the card's version on without asking. Not for what has no normal version (see ShownVersion), nor for
  // swappers, whose two halves are chosen in the builder, nor for a guest's figures: two files of one kind differ only in
  // their progress, and it must not go onto the wrong one.
  bool GoesOnAtOnce(const Character& character) const {
    return !library_.FromGuest() && !REXCVAR_GET(portal_menu_ask_version) && !character.item && !character.sidekick && !character.swapper &&
           character.versions.front().sky->category != "Creation Crystals";
  }

  // The versions a card counts: all it has (portal::OffersVersion), or with the later games' tabs there (portal_menu_later_versions) only the
  // open tab's own, as every other version is counted in its own tab (tne5 and the owner, 2026-12-24).
  std::string VersionsGame(const Character& character) const {
    return REXCVAR_GET(portal_menu_later_versions) && character.HasVersionFrom(CurrentTab().game) ? CurrentTab().game
                                                                                                 : std::string();
  }
  // Which of them `sky` is, from 0, and how many there are; at == count when it is none of them.
  struct VersionPlace {
    size_t at = 0, count = 0;
  };
  VersionPlace PlaceOf(const Character& character, const SkylanderInfo* sky) const {
    const std::string game = VersionsGame(character);
    VersionPlace place{SIZE_MAX, 0};
    for (const Version& v : character.versions) {
      if (!game.empty() && v.sky->game != game) continue;
      if (v.sky == sky && place.at == SIZE_MAX) place.at = place.count;
      ++place.count;
    }
    place.at = std::min(place.at, place.count);
    return place;
  }

  // Whether the card can change to another version (StepVersion): two of them at least that no other player has on.
  bool StepsVersions(const Character& character) const {
    if (!GoesOnAtOnce(character)) return false;
    const std::string game = VersionsGame(character);
    size_t free = 0;
    for (const Version& v : character.versions) {
      free += (game.empty() || v.sky->game == game) && !TakenBy(v);
    }
    return free > 1;
  }

  // What is kept of a chosen version: its name, and which of the two files where there are both.
  std::string PickedNameOf(const SkylanderInfo& sky) const { return portal::PickedName(sky.name, library_.SideOf(&sky)); }

  // The name a card's version is kept under. One per tab where each tab counts its own versions.
  std::string VersionKey(const Character& character) const {
    const std::string game = VersionsGame(character);
    return game.empty() ? character.FavouriteKey() : character.FavouriteKey() + " @ " + game;
  }

  // Y on a card without portal_menu_ask_version: the next version, round and round. Kept at once, so the card is the
  // same one after a restart.
  void StepVersion() {
    const Character* character = SelectedCharacter();
    if (!character || !StepsVersions(*character)) return;
    const std::string game = VersionsGame(*character);
    const std::vector<Version>& versions = character->versions;
    const Version* shown = &ShownVersion(*character);
    const size_t from = size_t(shown - versions.data());
    for (size_t i = 1; i < versions.size(); ++i) {
      const Version& v = versions[(from + i) % versions.size()];
      if ((!game.empty() && v.sky->game != game) || TakenBy(v)) continue;
      library_.PickVersion(user_, VersionKey(*character), PickedNameOf(*v.sky));
      REXLOG_INFO("Portal menu: player {}: the card shows {}{}", player_ + 1, v.sky->name, ToyLogNote(v.sky));
      return;
    }
  }

  // The version the card was left on, with or without a figure file (A makes one); else the highest series there is a
  // file for; else, without a file from the tab's own game, any there is (an Eon's Elite). nullptr: none of these.
  const Version* OwnVersion(const Character& character) const {
    const std::string only = VersionsGame(character);
    std::string picked = library_.PickedVersion(VersionKey(character));
    if (picked.empty()) picked = library_.PickedVersion(character.FavouriteKey());
    const std::string& game = CurrentTab().game;
    const Version* highest = nullptr;
    const Version* any = nullptr;
    const Version* undecided = nullptr;  // chosen before there was an own file and a toy's copy of it
    bool own_game = false;
    int series = 1;
    for (const Version& v : character.versions) {
      if ((!only.empty() && v.sky->game != only) || TakenBy(v)) continue;
      const portal::PickFit fits = portal::FitsPick(picked, v.sky->name, library_.SideOf(v.sky));
      if (fits == portal::PickFit::kExact) return &v;
      if (fits == portal::PickFit::kVersion && !undecided) undecided = &v;
      if (!library_.Owned(v.sky)) continue;
      if (!any) any = &v;
      own_game |= game.empty() || v.sky->game == game;
      if (const int s = portal::SeriesOf(v.sky->name); s > series) {
        series = s;
        highest = &v;
      }
    }
    const Version* stands = undecided ? undecided : highest ? highest : own_game ? nullptr : any;
    return stands ? &LastPlayedSide(character, *stands) : nullptr;
  }

  // "Version 2 of 4" for the figure information; empty with one version only, and for what isn't a card's version (a
  // recent entry, a swapper being built).
  std::string VersionLine(const std::vector<const SkylanderInfo*>& figures) const {
    if (figures.empty() || (state_ == State::kDetails ? previous_state_ : state_) == State::kBuilding) return {};
    const Character* character = SelectedCharacter();
    if (!character || character->item) return {};
    const VersionPlace place = PlaceOf(*character, figures[0]);
    if (place.count < 2 || place.at == place.count) return {};
    char text[64];
    std::snprintf(text, sizeof(text), T(Text::kVersionOf), unsigned(place.at + 1), unsigned(place.count));
    return text;
  }

  // The name on a card: the character's, or the shown version's where the card stands for just that one.
  std::string CardName(const Character& character, const SkylanderInfo& shown) const {
    if (character.item) return portal::ChestCardName(FigureName(shown));
    return GoesOnAtOnce(character) ? ShownName(shown) : character.Shown();
  }

  // What the preview shows: the swapper being built, the highlighted choice or recent entry, or
  // the character's version played last (else its first).
  std::vector<const SkylanderInfo*> PreviewFigures() const {
    if (state_ == State::kOlderHint) return older_figures_;
    if (state_ == State::kBuilding || (state_ == State::kDetails && previous_state_ == State::kBuilding)) {
      const SkylanderInfo* top = BuiltHalf(0);
      const SkylanderInfo* bottom = BuiltHalf(1);
      if (!top || !bottom) return {};
      return {top, bottom};
    }
    if ((state_ == State::kChoosing ||
         (state_ == State::kDetails && previous_state_ == State::kChoosing)) &&
        !choices_.empty()) {
      return choices_[std::min(choice_, choices_.size() - 1)].figures;
    }
    if (const RecentEntry* entry = SelectedRecent()) return entry->figures;
    if (const Character* character = SelectedCharacter()) {
      if (const SkylanderInfo* on = ItemOnPortal(*character)) return {on};
      const Version& v = ShownVersion(*character);
      return v.bottom ? std::vector<const SkylanderInfo*>{v.sky, v.bottom}
                      : std::vector<const SkylanderInfo*>{v.sky};
    }
    return {};
  }

  // The titles at the top, from left to right: a tab each, in the new look a game with all its kinds. A co-op guest's own
  // library's first, then the friend's.
  struct Place {
    bool other = false;  // in other_library_
    size_t tab = 0;      // its (first) tab there
  };
  std::vector<Place> Places() const {
    std::vector<Place> places;
    const auto add = [&](const Library& library, bool other) {
      for (size_t t = 0; t < library.tabs().size(); t = menu_draw::NewLook() ? library.KindsOf(t).second : t + 1) {
        places.push_back({other, t});
      }
    };
    if (two_libraries_ && !library_.FromGuest()) add(other_library_, true);
    add(library_, false);
    if (two_libraries_ && library_.FromGuest()) add(other_library_, true);
    return places;
  }
  size_t PlaceShown(const std::vector<Place>& places) const {
    size_t shown = 0;
    for (size_t i = 0; i < places.size(); ++i) {
      if (!places[i].other && places[i].tab <= tab_) shown = i;
    }
    return shown;
  }
  std::vector<std::string> Titles(const std::vector<Place>& places) const {
    std::vector<std::string> titles;
    titles.reserve(places.size());
    for (const Place& place : places) titles.push_back((place.other ? other_library_ : library_).tabs()[place.tab].title);
    return titles;
  }

  void SwitchTab(int delta) {
    const std::vector<Place> places = Places();
    if (places.empty()) return;
    const int count = int(places.size());
    const Place to_place = places[size_t(((int(PlaceShown(places)) + delta) % count + count) % count)];
    if (to_place.other) SwapLibraries();
    tab_ = to_place.tab;
    if (menu_draw::NewLook()) {
      // To the same kind of the next game when it has one.
      if (CurrentTab().recent) kind_ = Kind::kSkylanders;
      const auto [from, to] = library_.KindsOf(tab_);
      for (size_t t = from; t < to; ++t) {
        if (library_.tabs()[t].kind == kind_) tab_ = t;
      }
    }
    ShowTab();
  }

  // LB / RB in the new look: the game's Skylanders, magic items, vehicles, traps.
  bool HasKinds() const {
    const auto [from, to] = library_.KindsOf(tab_);
    return menu_draw::NewLook() && to - from > 1;
  }
  void SwitchKind(size_t to) {
    tab_ = to;
    kind_ = CurrentTab().kind;
    ShowTab();
  }

  void ShowTab() {
    element_ = 0;
    selected_ = 0;
    scroll_row_ = 0;
    followed_row_ = SIZE_MAX;  // follow the choice again
    if (CurrentTab().items && current_item_) {
      size_t tab = 0;
      if (library_.Locate(current_item_, tab, element_, selected_) && tab != tab_) {
        element_ = selected_ = 0;
      }
    }
  }

  void SwitchRow(int delta) {
    const Tab& tab = CurrentTab();
    if (tab.recent || tab.rows.empty()) return;
    element_ = (element_ + tab.rows.size() + delta) % tab.rows.size();
    selected_ = 0;
    scroll_row_ = 0;
    followed_row_ = SIZE_MAX;  // follow the choice again
  }

  void HandleInput(const Actions& a) {
    if (state_ == State::kDetails) {
      if (backups_open_) {
        HandleBackups(a);
        return;
      }
      if (a.back || a.details) state_ = previous_state_;
      if (a.take_off && state_ == State::kDetails) OpenBackups();
      if (a.left) MoveDetailFocus(-1, 0);
      if (a.right) MoveDetailFocus(+1, 0);
      if (a.up) MoveDetailFocus(0, -1);
      if (a.down) MoveDetailFocus(0, +1);
      if (a.lb && detail_half_ > 0) --detail_half_, detail_focus_ = 0;
      if (a.rb && detail_half_ + 1 < PreviewFigures().size()) ++detail_half_, detail_focus_ = 0;
      return;
    }
    if (state_ == State::kOptions) {
      HandleOptions(a);
      return;
    }
    if (state_ == State::kRun) {
      HandleRun(a);
      return;
    }
    if (state_ == State::kOlderHint) {
      HandleOlderHint(a);
      return;
    }
    // A villain's line in a trap's list has no details of its own: they would be those of the shape's file played last
    // (review).
    const bool villain_line = state_ == State::kChoosing && choice_ < choices_.size() && choices_[choice_].villain;
    if (a.details && !villain_line) {
      previous_state_ = state_;
      state_ = State::kDetails;
      detail_half_ = 0;
      detail_focus_ = 0;
      backups_open_ = false;
      return;
    }
    if (state_ == State::kBuilding) {
      HandleBuilder(a);
      return;
    }
    if (state_ == State::kChoosing) {
      if (choices_.empty()) {
        state_ = State::kBrowsing;
        return;
      }
      if (a.up) choice_ = (choice_ + choices_.size() - 1) % choices_.size();
      if (a.down) choice_ = (choice_ + 1) % choices_.size();
      if (a.back) {
        choosing_companion_ = false;
        state_ = State::kBrowsing;
      }
      if (a.accept) ConfirmChoice(choices_[choice_]);
      return;
    }
    if (a.back) {
      StartCancel();
      return;
    }
    if (const Character* character = SelectedCharacter(); a.take_off && character && StepsVersions(*character)) {
      StepVersion();
      return;
    }
    if (a.take_off && current_item_) {
      ToggleItem(*current_item_);
      return;
    }
    if (a.options) {
      OpenOptions();
      return;
    }
    if (const RecentEntry* entry = SelectedRecent(); entry && (a.pin || a.forget)) {
      const std::vector<std::filesystem::path> paths = entry->paths;
      const size_t keep = selected_;
      if (entry->guest) {
        const auto kind = a.forget ? portal::GuestMarkKind::kForget
                          : entry->pinned ? portal::GuestMarkKind::kNotPinned
                                          : portal::GuestMarkKind::kPinned;
        ChangeNetworkGuestMarks(guest_slot_, {kind, *entry->guest, {}});
        if (a.forget) std::erase(SessionOf(guest_slot_).played, GuestPlay{{}, entry->guest->figures[0]});
      } else if (guest_slot_ >= 0) {  // TogglePinned and ForgetRecent for a guest without figures of their own
        GuestSession& session = SessionOf(guest_slot_);
        const GuestPlay play = PlayOfFiles(paths);
        const bool was_pinned = std::erase(session.pinned, play) > 0;
        if (a.forget) {
          std::erase(session.played, play);
        } else if (!was_pinned) {
          session.pinned.push_back(play);
        }
      } else if (a.pin) {
        TogglePinned(user_, paths);
      } else {
        ForgetRecent(user_, paths);
      }
      RebuildLibrary();
      // The same place in the list, not back to its start.
      selected_ = ItemCount() ? std::min(keep, ItemCount() - 1) : 0;
      return;
    }
    // R3 / F on a game tab's card: the character is a favourite, or no longer one. The Recent
    // tab's pin is above and the magic items tab has none.
    if (const Character* character = SelectedCharacter(); character && a.pin && OnGameCardTab()) {
      const SkylanderInfo* sky = character->versions.empty() ? nullptr : character->versions.front().sky;
      const std::string name = character->FavouriteKey();
      library_.ToggleFavouriteOf(user_, name);
      RebuildLibrary();
      // The same card, wherever it is now: the Favourites tab coming or going shifts the tabs
      // after Recent.
      if (sky) library_.Locate(sky, tab_, element_, selected_);
      return;
    }
    // A swapper in Recent: LB changes its top, RB its bottom, the other half stays (the owner's
    // idea, 2026-10-23: right after opening the menu, without looking for the character again).
    if (const RecentEntry* entry = SelectedRecentSwapper(); entry && (a.lb || a.rb)) {
      OpenBuilder(entry->figures[0], entry->figures[1], a.lb ? 0 : 1, entry);
      return;
    }
    if (a.lt) SwitchTab(-1);
    if (a.rt) SwitchTab(+1);
    if (HasKinds() && (a.lb || a.rb)) {
      const auto [from, to] = library_.KindsOf(tab_);
      const size_t kinds = to - from;
      SwitchKind(from + (tab_ - from + (a.rb ? 1 : kinds - 1)) % kinds);
    } else {
      if (a.lb) SwitchRow(-1);
      if (a.rb) SwitchRow(+1);
    }
    const size_t count = ItemCount();
    if (!count) return;
    if (InColumns()) {
      ColumnMove(int(a.right) - int(a.left), int(a.down) - int(a.up));
      if (a.accept) Activate();
      return;
    }
    if (a.left && selected_ > 0) --selected_;
    if (a.right && selected_ + 1 < count) ++selected_;
    const FieldGrid grid = Grid();
    const auto [row, col] = grid.Cell(std::min(selected_, count - 1));
    if (a.up && row > 0) selected_ = grid.At(row - 1, col);
    if (a.down && row + 1 < grid.Rows()) selected_ = grid.At(row + 1, col);
    if (a.accept) Activate();
  }

  void Activate() {
    if (const RecentEntry* entry = SelectedRecent()) {
      if (TakenBy(*entry)) return;
      if (entry->guest) {
        const std::vector<const SkylanderInfo*> figures = entry->figures;
        Confirm(figures);
      } else {
        ConfirmFiles(entry->paths, entry->figures);
      }
      return;
    }
    const Character* character = SelectedCharacter();
    if (!character) return;
    // A guest's own figure, whatever it is, goes on as their figure: with several versions or files, which one.
    if (library_.FromGuest()) {
      if (!LockedHere(*character)) OpenVersions(*character);
      return;
    }
    if (character->item) {
      // The one on the portal comes off; else, with several chests of one kind, which one.
      if (const SkylanderInfo* on = ItemOnPortal(*character)) {
        ToggleItem(*on);
        return;
      }
      choosing_companion_ = false;
      choices_ = ChoicesFor(*character);
      if (choices_.size() < 2) {
        ToggleItem(*ShownVersion(*character).sky);
        return;
      }
      choice_ = 0;
      choice_scroll_ = 0;
      followed_choice_ = SIZE_MAX;  // follow the choice again
      choices_frame_ = ImGui::GetFrameCount();
      state_ = State::kChoosing;
      return;
    }
    if (character->sidekick) {
      // The one on the portal comes off; else, with versions to choose from, which one
      // (SuperChargersRecomp #10: Shield Striker's two went on as the first).
      const bool on_portal =
          current_sidekick_ &&
          std::any_of(character->versions.begin(), character->versions.end(),
                      [&](const Version& v) { return v.sky->id == current_sidekick_->id; });
      choices_ = on_portal ? std::vector<Choice>{} : ChoicesFor(*character);
      if (choices_.size() > 1) {
        choosing_companion_ = true;
        choice_ = FirstChoice(*character);
        choice_scroll_ = 0;
        followed_choice_ = SIZE_MAX;  // follow the choice again
        choices_frame_ = ImGui::GetFrameCount();
        state_ = State::kChoosing;
        return;
      }
      ToggleSidekick(on_portal ? *current_sidekick_ : *ShownVersion(*character).sky);
      return;
    }
    if (TakenBy(*character)) return;
    if (LockedHere(*character)) return;
    // A creation crystal's lock is checked by the file that goes on (ConfirmFiles), not here: a card with several
    // crystals of one kind (SplitToys) shows the one played last, and a locked one must not keep the player from the
    // others in the list (2026-12-03 review).
    if (character->swapper) {
      // Starts with the version the card shows, whole.
      const Version& v = ShownVersion(*character);
      OpenBuilder(v.sky, v.bottom, 0, nullptr);
      return;
    }
    if (GoesOnAtOnce(*character)) {
      const SkylanderInfo* shown = ShownVersion(*character).sky;
      const std::string key = VersionKey(*character), name = PickedNameOf(*shown);
      Confirm({shown});
      // The card stays on it, unless it was refused (out of health, the team is full).
      if (state_ == State::kWaiting) library_.PickVersion(user_, key, name);
      if (state_ == State::kOlderHint) older_version_ = {key, name};
      return;
    }
    OpenVersions(*character);
  }

  // Locked in a run: the message at once, not after the list of its versions (nor after a new file for one of them).
  bool LockedHere(const Character& character) {
    const SkylanderInfo* sky = ShownVersion(character).sky;
    std::string why;
    if (!sky || !run::LockedMessage(*sky, German(), why)) return false;
    ShowToast(why, 3.5f);
    REXLOG_INFO("Portal menu: player {}: {} is locked in this run", player_ + 1, FigureName(*sky));
    return true;
  }

  // An item or a trap locked in the run can't go on; off it always comes.
  bool ExtraRefused(const SkylanderInfo& sky) {
    std::string why;
    if (!run::ExtraLocked(sky) || !run::LockedMessage(sky, German(), why)) return false;
    ShowToast(why, 3.5f);
    REXLOG_INFO("Portal menu: player {}: {} is locked in this run", player_ + 1, sky.name);
    return true;
  }

  // Another player's file (an item or a companion is nobody's own).
  std::optional<uint32_t> ChoiceTakenBy(const Choice& choice) const {
    return choosing_companion_ || choice.villain || choice.figures.empty() || IsItem(choice.figures.front())
               ? std::nullopt
               : TakenBy(choice.figures.front());
  }

  // The line of choices_ the list opens on: the first, the normal version. With the player's own file and a real toy's
  // copy of it, the one the card shows: A, A puts on what it always did.
  size_t FirstChoice(const Character& character) const {
    const SkylanderInfo* first = choices_.empty() || choices_[0].figures.empty() ? nullptr : choices_[0].figures.front();
    if (!first || library_.SideOf(first) == portal::FileSide::kOnly) return 0;
    const SkylanderInfo* shown = ShownVersion(character).sky;
    if (!SameVersion(first, shown)) return 0;
    const auto at = std::find_if(choices_.begin(), choices_.end(),
                                 [&](const Choice& c) { return !c.figures.empty() && c.figures.front() == shown; });
    return at == choices_.end() ? 0 : size_t(at - choices_.begin());
  }

  // "Which version?", or the only one goes on.
  void OpenVersions(const Character& character) {
    choosing_companion_ = false;
    choices_ = ChoicesFor(character);
    if (choices_.size() == 1) {
      Confirm(choices_[0].figures);
      return;
    }
    choice_ = FirstChoice(character);
    if (library_.FromGuest()) {
      const SkylanderInfo* shown = ShownVersion(character).sky;
      const auto at = std::find_if(choices_.begin(), choices_.end(),
                                   [&](const Choice& c) { return !c.figures.empty() && c.figures.front() == shown; });
      if (at != choices_.end()) choice_ = size_t(at - choices_.begin());
    }
    for (size_t i = 0; i < choices_.size() && ChoiceTakenBy(choices_[choice_]); ++i) choice_ = (choice_ + 1) % choices_.size();
    choice_scroll_ = 0;
    followed_choice_ = SIZE_MAX;  // follow the choice again
    choices_frame_ = ImGui::GetFrameCount();
    state_ = State::kChoosing;
  }

  // --- swapper builder: pick a top and a bottom, then place both ---
  //
  // Each half is a grid of the swapper characters with their pictures, one column per element in
  // the game's order (Swap Force has two swappers of each), the top grid above the bottom one, so
  // all of them are in view at once (the owner, 2026-10-23: the two long name lists were hard to
  // choose from). The stick moves through both grids, LB / RB jump to the top / bottom one, Y
  // switches a tile between the character's versions (Legendary, Dark, ...).

  struct BuildTile {
    Element element = Element::kNone;
    std::vector<const SkylanderInfo*> versions;  // this half of each version, catalog order
    size_t version = 0;                          // the one the tile shows
    const SkylanderInfo* sky() const { return versions[version]; }
  };
  struct BuildHalf {
    std::vector<std::vector<BuildTile>> columns;  // one per element, never empty
    size_t col = 0, row = 0;                      // the chosen tile
  };

  void MakeBuildGrids() {
    for (int half = 0; half < 2; ++half) {
      BuildHalf& grid = build_[half];
      grid = {};
      for (const Character& c : library_.characters()) {
        if (!c.swapper) continue;
        BuildTile tile;
        tile.element = c.element;
        const OwnedFigure* latest = nullptr;
        for (const Version& v : c.versions) {
          if (!v.bottom) continue;
          const SkylanderInfo* sky = half == 0 ? v.sky : v.bottom;
          // One half from the player's own file and a real toy's copy, the other only once.
          if (std::ranges::find(tile.versions, sky) != tile.versions.end()) continue;
          // A tile starts on the version of this half played last.
          const OwnedFigure* owned = library_.Owned(sky);
          if (owned && (!latest || owned->mtime > latest->mtime)) {
            latest = owned;
            tile.version = tile.versions.size();
          }
          tile.versions.push_back(sky);
        }
        if (tile.versions.empty()) continue;
        auto column = std::find_if(grid.columns.begin(), grid.columns.end(), [&](const auto& col) {
          return col.front().element == c.element;
        });
        if (column == grid.columns.end()) {
          grid.columns.emplace_back();
          column = grid.columns.end() - 1;
        }
        column->push_back(std::move(tile));
      }
      std::stable_sort(grid.columns.begin(), grid.columns.end(), [](const auto& a, const auto& b) {
        return ElementRank(a.front().element) < ElementRank(b.front().element);
      });
    }
  }

  const BuildTile* BuildTileAt(int half) const {
    const BuildHalf& grid = build_[half];
    if (grid.col >= grid.columns.size() || grid.row >= grid.columns[grid.col].size()) {
      return nullptr;
    }
    return &grid.columns[grid.col][grid.row];
  }
  const SkylanderInfo* BuiltHalf(int half) const {
    const BuildTile* tile = BuildTileAt(half);
    return tile ? tile->sky() : nullptr;
  }

  // Puts a half's choice on the tile of `sky`, showing that version.
  void SelectBuildHalf(int half, const SkylanderInfo* sky) {
    BuildHalf& grid = build_[half];
    for (size_t c = 0; c < grid.columns.size(); ++c) {
      for (size_t r = 0; r < grid.columns[c].size(); ++r) {
        BuildTile& tile = grid.columns[c][r];
        auto it = std::find(tile.versions.begin(), tile.versions.end(), sky);
        if (it == tile.versions.end()) continue;
        tile.version = size_t(it - tile.versions.begin());
        grid.col = c;
        grid.row = r;
        return;
      }
    }
  }

  // Opens on `top` + `bottom`, the top grid focused (`focus` 0) or the bottom one (1); `from` is
  // the recent entry being changed, whose file of the half that stays is kept.
  void OpenBuilder(const SkylanderInfo* top, const SkylanderInfo* bottom, int focus,
                   const RecentEntry* from) {
    if (build_[0].columns.empty()) MakeBuildGrids();
    if (build_[0].columns.empty() || build_[1].columns.empty()) return;
    SelectBuildHalf(0, top);
    SelectBuildHalf(1, bottom);
    build_focus_ = focus;
    build_keep_.reset();
    if (from) build_keep_ = *from;
    state_ = State::kBuilding;
  }

  // The highlighted recent entry if it is a swapper, a top with a bottom.
  const RecentEntry* SelectedRecentSwapper() const {
    const RecentEntry* entry = SelectedRecent();
    if (!entry || entry->figures.size() != 2) return nullptr;
    const bool swapper = portal::GetSwapperHalf(*entry->figures[0]) == SwapperHalf::kTop &&
                         portal::GetSwapperHalf(*entry->figures[1]) == SwapperHalf::kBottom;
    return swapper ? entry : nullptr;
  }

  void HandleBuilder(const Actions& a) {
    if (a.back) {
      state_ = State::kBrowsing;
      return;
    }
    if (a.lb) build_focus_ = 0;
    if (a.rb) build_focus_ = 1;
    BuildHalf& grid = build_[build_focus_];
    auto clamp_row = [&] { grid.row = std::min(grid.row, grid.columns[grid.col].size() - 1); };
    if (a.left && grid.col > 0) --grid.col, clamp_row();
    if (a.right && grid.col + 1 < grid.columns.size()) ++grid.col, clamp_row();
    // Up out of the bottom grid goes to the top one, down out of the top grid to the bottom one;
    // each keeps its own choice.
    if (a.up) {
      if (grid.row > 0) {
        --grid.row;
      } else {
        build_focus_ = 0;
      }
    }
    if (a.down) {
      if (grid.row + 1 < grid.columns[grid.col].size()) {
        ++grid.row;
      } else {
        build_focus_ = 1;
      }
    }
    if (a.take_off) {
      BuildTile& tile = grid.columns[grid.col][grid.row];
      tile.version = (tile.version + 1) % tile.versions.size();
    }
    if (a.accept) {
      const SkylanderInfo* top = BuiltHalf(0);
      const SkylanderInfo* bottom = BuiltHalf(1);
      if (top && bottom && !TakenBy(top) && !TakenBy(bottom)) {
        Confirm({top, bottom}, build_keep_ ? &*build_keep_ : nullptr);
      }
    }
  }

  // --- options ---

  struct OptionRow {
    enum class Kind {
      kLeave, kGame, kOwnedOnly, kOwnedFirst, kAskVersion, kWishes, kClassic, kGameMode
    } kind;
    std::string game;
  };

  std::vector<OptionRow> OptionRows() const {
    std::vector<OptionRow> rows;
    // Leaving only means something for a second player: player 1 alone would just be asked for a
    // Skylander again.
    if (user_ > 0) rows.push_back({OptionRow::Kind::kLeave, {}});
    for (const std::string& game : AllowedGames()) rows.push_back({OptionRow::Kind::kGame, game});
    rows.push_back({OptionRow::Kind::kOwnedOnly, {}});
    rows.push_back({OptionRow::Kind::kOwnedFirst, {}});
    rows.push_back({OptionRow::Kind::kAskVersion, {}});
    if (kFigureWishesOffered && RealPortalConnected()) rows.push_back({OptionRow::Kind::kWishes, {}});
    rows.push_back({OptionRow::Kind::kClassic, {}});
    rows.push_back({OptionRow::Kind::kGameMode, {}});
    return rows;
  }

  bool GameShown(const std::string& game) const {
    return Contains(ShownGames(AllowedGames()), game);
  }

  void OpenOptions() {
    LeaveModePage(true);
    option_ = 0;
    new_run_ask_ = false;
    state_ = State::kOptions;
  }

  // --- the page "Game mode" ---

  // Its rows, groups and texts come from portal/run_way_text.h, as the launcher's do.
  using PageRow = run_way_text::PageRow;
  using RowKind = run_way_text::RowKind;

  // The first page, or the group that is open. While a run goes the page is short and its rules are only to be looked at; New run
  // asks, then has a page of its own with the new one's rules, which counts with Start.
  std::vector<PageRow> ModeRows(const run_way_text::PageState& state) const {
    const run_way_text::Offers offers{.gem_random = true, .seller = REXCVAR_GET(run_seller_offered),
                                      .no_healing = run::NoHealingOffered(), .stars = REXCVAR_GET(run_stars_offered),
                                      .gates = run::OpenGatesOffered()};
    return mode_group_ ? run_way_text::GroupRows(*mode_group_, state.values, offers)
                       : run_way_text::FirstPage(state.values, offers, state.stage);
  }

  // The cursor on `row`, the first one when it isn't there.
  void GoToModeRow(PageRow row) {
    const std::vector<PageRow> rows = ModeRows(run::CurrentPageState());
    const auto it = std::find(rows.begin(), rows.end(), row);
    option_ = it == rows.end() ? 0 : size_t(it - rows.begin());
  }

  // It works on a copy (run_rules.h OpenModePage), so passing a mode on the way to another does nothing.
  void OpenModePage() {
    run::OpenModePage();
    game_mode_page_ = true;
    mode_group_.reset();
    code_panel_ = CodePanel::kNone;
    option_ = 0;
    if (run::CurrentPageState().run.lost) GoToModeRow(PageRow::kNewRun);  // nothing else goes on there
  }

  // Here its choices begin to count; `goes_on`: the menu stays open.
  void StoreModePage(bool goes_on) {
    const portal::run::Mode before = run::CurrentMode();
    const bool waits = run::UnderWay();
    const run::PageStored stored = run::CloseModePage();
    if (stored == run::PageStored::kUnchanged) return;
    const portal::run::Mode now = run::CurrentMode();
    REXLOG_INFO("Portal menu: game mode stored: {} ({} in the run){}", ModeName(now), run::FoundCount(),
                stored == run::PageStored::kNotKept ? ", for this session only" : "");
    if (stored == run::PageStored::kNotKept) ShowToast(T(Text::kModeNotSaved), 3.5f, true);
    if (now != before) {
      run_offer_shown_ = false;  // the packs come up when the options close
      std::string says = waits ? run_way_text::kRunWaits.In(German()) : "";
      if (now == portal::run::Mode::kSoulGems) {
        if (const run_way_text::PageState state = run::CurrentPageState(); !state.run.begun) {
          says += (says.empty() ? "" : "\n") + run_way_text::StartText(state, German());
        }
      }
      if (!says.empty()) ShowToast(says, 8.0f);
    }
    if (goes_on) RebuildLibrary();
  }

  void LeaveModePage(bool goes_on) {
    mode_group_.reset();
    code_panel_ = CodePanel::kNone;
    if (std::exchange(game_mode_page_, false)) StoreModePage(goes_on);
  }

  // For the log.
  static const char* ModeName(portal::run::Mode mode) {
    return mode == portal::run::Mode::kNormal ? "normal" : run_way_text::ModeName(mode).english;
  }

  // One change on the page, and what the page says then.
  static const portal::run::ModePage& EditMode(const std::function<void(portal::run::ModePage&)>& edit) {
    run::EditModePage(edit);
    return *run::Page();
  }

  // A on a switch or a row with values: only the copy changes, the lists stay.
  static void ChangeModeRow(PageRow row) {
    const std::string setting(run_way_text::SettingOf(row));
    const portal::run::ModePage& page = EditMode([&](auto& edit) {
      switch (row) {
        case PageRow::kRedraw: edit.StepRedraw(); break;
        case PageRow::kShopEvery: edit.StepShopEvery(); break;
        case PageRow::kPacks: edit.StepPacks(); break;
        case PageRow::kTeamSize: edit.StepTeamSize(); break;  // 1, 2, ... 6, no limit where there is another rule, 1 again
        case PageRow::kNoHealing: edit.SwitchNoHealing(); break;
        default: edit.Switch(setting); break;
      }
    });
    const char* on = page.On(setting) ? "on" : "off";
    switch (row) {
      case PageRow::kWay:
        REXLOG_INFO("Portal menu: run: new Skylanders by {}", page.On(setting) ? "Soul Gems" : "finished levels");
        break;
      case PageRow::kGemRandom: REXLOG_INFO("Portal menu: run: random Skylander in a Soul Gem {}", on); break;
      case PageRow::kGemFinish: REXLOG_INFO("Portal menu: run: a replay's Soul Gem counts at the end {}", on); break;
      case PageRow::kShopEvery: REXLOG_INFO("Portal menu: run: the shop after every {}. new level", page.Number(setting)); break;
      case PageRow::kShopMissed: REXLOG_INFO("Portal menu: run: missed Soul Gems first {}", on); break;
      case PageRow::kLevelRandom: REXLOG_INFO("Portal menu: run: random Skylander after a level {}", on); break;
      case PageRow::kStarsMore: REXLOG_INFO("Portal menu: run: all stars of a level bring one more {}", on); break;
      case PageRow::kStarShards: REXLOG_INFO("Portal menu: run: Light Shards for stars {}", on); break;
      case PageRow::kPick: REXLOG_INFO("Portal menu: run: one of three after a level {}", on); break;
      case PageRow::kRedraw: REXLOG_INFO("Portal menu: run: the packs can be drawn again {} times", page.Number(setting)); break;
      case PageRow::kShop: REXLOG_INFO("Portal menu: run: shop {}", on); break;
      case PageRow::kSeller: REXLOG_INFO("Portal menu: run: seller in the hub {}", on); break;
      case PageRow::kItemsLocked: REXLOG_INFO("Portal menu: run: items locked at first {}", on); break;
      case PageRow::kPacks: REXLOG_INFO("Portal menu: run: adventure packs by way {}", page.Number(setting)); break;
      case PageRow::kFallHere: REXLOG_INFO("Portal menu: run: fallen in this game only {}", on); break;
      case PageRow::kSecondChance: REXLOG_INFO("Portal menu: run: a second chance {}", on); break;
      case PageRow::kVersionsApart: REXLOG_INFO("Portal menu: run: versions on their own {}", on); break;
      case PageRow::kTeamSize: REXLOG_INFO("Portal menu: team size per level {}", page.Number(setting)); break;
      case PageRow::kNoHealing: REXLOG_INFO("Portal menu: no healing {}", on); break;
      case PageRow::kGatesOpen: REXLOG_INFO("Portal menu: elemental gates open for everyone {}", on); break;
      default: break;
    }
  }

  void HandleModePage(const Actions& a) {
    if (a.options) {
      LeaveModePage(true);
      state_ = State::kBrowsing;
      return;
    }
    if (a.back) {
      // One step back: out of the group, out of a new run's rules (the run there is goes on), then to the row of the options it
      // came from, the last one.
      if (const std::optional<PageRow> group = std::exchange(mode_group_, std::nullopt)) {
        GoToModeRow(*group);
      } else if (run::Page() && run::Page()->setup()) {
        EditMode([](auto& page) { page.CancelSetup(); });
        REXLOG_INFO("Portal menu: no new run after all");
        GoToModeRow(PageRow::kNewRun);
      } else {
        LeaveModePage(true);
        option_ = OptionRows().size() - 1;
      }
      return;
    }
    const run_way_text::PageState state = run::CurrentPageState();
    const std::vector<PageRow> rows = ModeRows(state);
    if (rows.empty()) return;
    option_ = std::min(option_, rows.size() - 1);
    if (a.up) option_ = (option_ + rows.size() - 1) % rows.size();
    if (a.down) option_ = (option_ + 1) % rows.size();
    if (!a.accept) return;
    const PageRow row = rows[option_];
    if (run_way_text::RowFixed(row, state)) return;  // the line under the list says why
    switch (run_way_text::KindOf(row)) {
      case RowKind::kMode: {
        // Normal game, Challenge, Soul Gem run, Nuzlocke (run_nuzlocke_offered), and again; each run stays as it is meanwhile.
        const portal::run::Mode mode = EditMode([](auto& page) { page.StepMode(REXCVAR_GET(run_nuzlocke_offered)); }).mode();
        REXLOG_INFO("Portal menu: game mode: {}", ModeName(mode));
        return;
      }
      case RowKind::kGroup:
        mode_group_ = row;
        option_ = 0;
        return;
      case RowKind::kSwitch:
      case RowKind::kSteps:
        ChangeModeRow(row);
        GoToModeRow(row);  // the shop's switch brings a row above it
        return;
      case RowKind::kOpen: break;
    }
    if (row == PageRow::kOpenShop) {
      StoreModePage(true);  // the shop of the run on the page, which leaves the page for it
      run::OpenModePage();
      OpenRunPage(true);
    } else if (row == PageRow::kRunCode) {
      const portal::run::ModeValues values = run::Page() ? run::Page()->values() : portal::run::ModeValues{};
      code_luck_ = state.stage == run_way_text::Stage::kSetup ? setup_seed_ : run::LuckFor(portal::run::ModeOf(values));
      code_ = portal::run::MakeRunCode(values, code_luck_);
      code_note_ = nullptr;
      code_choice_ = 0;
      code_panel_ = CodePanel::kShow;
    } else if (row == PageRow::kStartRun) {
      StartNewRun();
    } else {
      // Asks first (the owner, 2026-12-17): it is the last row, one press up from the first, and the run is gone for good.
      new_run_ask_ = true;
      new_run_ask_choice_ = 1;  // "No" first: A twice by mistake deletes nothing
    }
  }

  // The run's code to copy, or one from the clipboard; a pasted one's rules are told in words, and it asks before it counts.
  void HandleCode(const Actions& a) {
    if (a.up || a.down) code_choice_ = 1 - code_choice_;
    if (a.back) {
      code_panel_ = CodePanel::kNone;
    } else if (a.accept) {
      ChooseCode(code_choice_);
    }
  }

  // 0: copy, or yes; 1: paste, or no.
  void ChooseCode(int choice) {
    if (code_panel_ == CodePanel::kAsk) {
      code_panel_ = CodePanel::kNone;
      if (choice == 0) PlayCode();
      return;
    }
    if (choice == 0) {
      CopyToClipboard(code_);
      code_note_ = &run_way_text::kCodeCopied;
      return;
    }
    const std::optional<portal::run::RunCode> code = portal::run::ReadRunCode(ClipboardText());
    if (!code || code->unknown) {
      code_note_ = code ? &run_way_text::kCodeNewer : &run_way_text::kCodeNone;
      return;
    }
    pasted_ = *code;
    code_choice_ = 1;  // "No" first, as with a new run
    code_panel_ = CodePanel::kAsk;
  }

  // A run's code fills in the rules of a new run; a Challenge counts at once.
  void PlayCode() {
    const portal::run::Mode mode = portal::run::ModeOf(pasted_.values);
    REXLOG_INFO("Portal menu: game mode from a code: {}", ModeName(mode));
    mode_group_.reset();
    option_ = 0;
    if (mode == portal::run::Mode::kSoulGems || mode == portal::run::Mode::kNuzlocke) {
      setup_seed_ = pasted_.seed;
      EditMode([&](auto& page) { page.Setup(pasted_.values); });
      return;
    }
    EditMode([&](auto& page) { page.Take(pasted_.values); });
    StoreModePage(true);
    run::OpenModePage();
  }

  // A switch on the right of a row: green and to the right when on.
  void DrawSwitch(ImDrawList* dl, ImVec2 r0, ImVec2 r1, bool on) {
    const float row_h = r1.y - r0.y, sw = S(74), sh = S(34);
    const ImVec2 s0{r1.x - sw - S(18), r0.y + (row_h - sh) / 2}, s1{s0.x + sw, s0.y + sh};
    dl->AddRectFilled(s0, s1, on ? Rgba(60, 170, 80) : Rgba(70, 76, 110), sh / 2);
    const float knob = sh / 2 - S(4);
    dl->AddCircleFilled({on ? s1.x - sh / 2 : s0.x + sh / 2, (s0.y + s1.y) / 2}, knob, kWhite);
    const char* state = on ? T(Text::kOn) : T(Text::kOff);
    const ImVec2 ts = TextSize(BoldFont(), S(18), state);
    Label(dl, BoldFont(), S(18), {s0.x - ts.x - S(12), r0.y + (row_h - S(22)) / 2}, kDim, state);
  }

  // The rows, and once, larger, what the chosen one does (on a TV the small line in every row couldn't be read).
  void DrawModePage(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    const bool german = German();
    const run_way_text::PageState state = run::CurrentPageState();
    const std::vector<PageRow> rows = ModeRows(state);
    if (rows.empty()) return;
    option_ = std::min(option_, rows.size() - 1);
    const float w = std::min(S(880), area1.x - area0.x - S(20)), text_w = w - S(88);
    const float row_h = S(46), step = row_h + S(7), head = S(76), info_size = S(22), foot_size = S(18);
    // Room for the longest text of these rows, so the panel stays as it is from row to row.
    float info_h = 0;
    for (const PageRow row : rows) {
      info_h = std::max(info_h, TextSize(BoldFont(), info_size, run_way_text::RowInfo(row, state, german), text_w).y);
    }
    const bool setup = state.stage == run_way_text::Stage::kSetup;
    const char* counts = (setup                            ? run_way_text::kCountsOnStart
                          : mode_group_ == PageRow::kRules ? run_way_text::kFixed
                                                           : run_way_text::kCountsOnClose).In(german);
    const float below = S(12) + info_h + S(16) + TextSize(BoldFont(), foot_size, counts, text_w).y + S(24);
    const size_t fit = std::max<size_t>(size_t(std::max((area1.y - area0.y - head - below) / step, 1.0f)), 4);
    const size_t visible = std::min(rows.size(), fit);
    const bool takes = state_ == State::kOptions && !new_run_ask_ && code_panel_ == CodePanel::kNone;
    ScrollList(option_scroll_, followed_option_, wheel_, option_, visible, rows.size(), takes);
    ImVec2 a, b;
    DrawOverlayPanel(dl, area0, area1, {w, head + float(visible) * step + below}, a, b);
    std::string heading = T(Text::kGameMode);
    if (mode_group_) heading += texts::Colon() + run_way_text::RowLabel(*mode_group_, state.values, german);
    else if (setup) heading = std::string(run_way_text::kNewRun.In(german)) + texts::Colon() + run_way_text::ModeName(portal::run::ModeOf(state.values)).In(german);
    Label(dl, BoldFont(), S(28), {a.x + S(28), a.y + S(22)}, kGold, heading);
    if (visible < rows.size()) {  // more rows than places: which one this is
      const std::string at = std::to_string(option_ + 1) + " / " + std::to_string(rows.size());
      Label(dl, BoldFont(), S(20), {b.x - S(28) - TextSize(BoldFont(), S(20), at).x, a.y + S(28)}, kDim, at);
    }
    for (size_t i = option_scroll_; i < rows.size() && i < option_scroll_ + visible; ++i) {
      const PageRow row = rows[i];
      const ImVec2 r0{a.x + S(24), a.y + head + float(i - option_scroll_) * step}, r1{b.x - S(24), r0.y + row_h};
      if (takes) {
        if (MouseSelects(r0, r1)) option_ = i;
        if (ImGui::IsMouseHoveringRect(r0, r1) && ImGui::IsMouseClicked(0)) {
          option_ = i;
          Actions click;
          click.accept = true;
          HandleModePage(click);
          return;
        }
      }
      DrawListRow(dl, r0, r1, i == option_);
      const RowKind kind = run_way_text::KindOf(row);
      const bool gold = kind == RowKind::kOpen || kind == RowKind::kMode;
      const std::string label = run_way_text::RowLabel(row, state.values, german);
      const float cy = (r0.y + r1.y) / 2, x = r0.x + S(20);
      Label(dl, BoldFont(), S(23), {x, CapCentredY(cy, S(23))},
            run_way_text::RowIdle(row, state) ? kDim : gold ? kGold : kWhite, label);
      const bool fixed = run_way_text::RowFixed(row, state);
      if (kind == RowKind::kSwitch && !fixed) {  // one that can't be turned is only its word
        DrawSwitch(dl, r0, r1, run::Page() && run::Page()->On(run_way_text::SettingOf(row)));
        continue;
      }
      float right = r1.x - S(24);
      if (kind == RowKind::kGroup) {  // it opens
        const float q = S(8);
        dl->AddTriangleFilled({right - q, cy - q}, {right + q * 0.3f, cy}, {right - q, cy + q}, i == option_ ? kGold : kDim);
        right -= S(24);
      }
      // While the run goes, how far it is stands beside the mode.
      const bool numbers = row == PageRow::kMode && state.stage == run_way_text::Stage::kFixed;
      const std::string value = row == PageRow::kOpenShop ? std::to_string(state.run.shards)
                                : numbers                 ? run_way_text::NumbersText(state, german)
                                                          : run_way_text::RowValue(row, state.values, german);
      if (value.empty()) continue;
      const float room = right - x - TextSize(BoldFont(), S(23), label).x - S(24), full = TextSize(BoldFont(), S(21), value).x;
      const float size = full > room ? S(21) * room / full : S(21), vw = TextSize(BoldFont(), size, value).x;
      Label(dl, BoldFont(), size, {right - vw, CapCentredY(cy, size)}, row == PageRow::kOpenShop || numbers || fixed ? kWhite : kGold, value);
      if (row == PageRow::kOpenShop) menu_draw::DrawShards(dl, {right - vw - S(20), cy}, S(14));
    }
    float y = a.y + head + float(visible) * step + S(12);
    Label(dl, BoldFont(), info_size, {a.x + S(44), y}, kWhite, run_way_text::RowInfo(rows[option_], state, german), text_w);
    y += info_h + S(16);
    Label(dl, BoldFont(), foot_size, {a.x + S(44), y}, kDim, counts, text_w);
    if (new_run_ask_) DrawNewRunAsk(dl, area0, area1);
    else if (code_panel_ != CodePanel::kNone) DrawCode(dl, area0, area1);
  }

  void DrawCode(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    const bool german = German(), ask = code_panel_ == CodePanel::kAsk;
    const portal::run::Mode mode = portal::run::ModeOf(pasted_.values);
    std::string info = run_way_text::kCodeInfo.In(german);
    if (!ask && code_luck_) info += std::string(" ") + run_way_text::kCodeHasLuck.In(german);
    if (ask) {
      info = run_way_text::RulesText(pasted_.values, german);
      if (pasted_.seed) info += std::string("\n") + run_way_text::kCodeSameLuck.In(german);
      const bool begun = run::Begun(mode);
      info += std::string(info.empty() ? "" : "\n\n") + run_way_text::CodeQuestion(mode, begun).In(german);
    }
    const float w = std::min(S(800), area1.x - area0.x - S(40)), tw = w - S(72);
    const char* note = !ask && code_note_ ? code_note_->In(german) : "";
    const float code_h = ask ? 0 : S(64), note_h = *note ? TextSize(BoldFont(), S(20), note, tw).y + S(14) : 0;
    const float rest = S(236) + code_h + note_h;
    float size = S(20);
    while (size > S(13) && rest + TextSize(BoldFont(), size, info, tw).y > area1.y - area0.y) size -= S(0.5f);
    const float info_h = TextSize(BoldFont(), size, info, tw).y;
    ImVec2 a, b;
    DrawOverlayPanel(dl, area0, area1, {w, rest + info_h}, a, b);
    OutlinedLabel(dl, TitleFont(), S(32), {a.x + S(36), a.y + S(26)}, kGold,
                  (ask ? run_way_text::ModeName(mode) : run_way_text::kCodeTitle).In(german), S(2));
    float y = a.y + S(80);
    Label(dl, BoldFont(), size, {a.x + S(36), y}, ask ? kWhite : kDim, info, tw);
    y += info_h + S(16);
    if (!ask) {
      const float full = TextSize(BoldFont(), S(30), code_).x, cs = full > tw ? S(30) * tw / full : S(30);
      Label(dl, BoldFont(), cs, {(a.x + b.x - TextSize(BoldFont(), cs, code_).x) / 2, y + S(6)}, kGold, code_);
      y += code_h;
    }
    if (*note) Label(dl, BoldFont(), S(20), {a.x + S(36), y}, kWhite, note, tw);
    y += note_h;
    const char* const copy[] = {run_way_text::kCodeCopy.In(german), run_way_text::kCodePaste.In(german)};
    const char* const play[] = {run_way_text::kCodeYes.In(german), T(Text::kNo)};
    if (const int picked = DrawAnswers(dl, a.x + S(36), b.x - S(36), y, ask ? play : copy, code_choice_); picked >= 0) {
      ChooseCode(picked);
    }
  }

  // What A does in the options, for the bar at the bottom; null: nothing.
  const char* OptionHint() const {
    if (new_run_ask_ || code_panel_ != CodePanel::kNone) return T(Text::kChoose);
    if (!game_mode_page_) {
      const std::vector<OptionRow> rows = OptionRows();
      const OptionRow::Kind kind = rows[std::min(option_, rows.size() - 1)].kind;
      return T(kind == OptionRow::Kind::kGameMode ? Text::kOpenPack : kind == OptionRow::Kind::kLeave ? Text::kChoose : Text::kToggle);
    }
    const run_way_text::PageState state = run::CurrentPageState();
    const std::vector<PageRow> rows = ModeRows(state);
    if (rows.empty()) return T(Text::kChoose);
    const PageRow row = rows[std::min(option_, rows.size() - 1)];
    if (run_way_text::RowFixed(row, state)) return nullptr;
    if (row == PageRow::kStartRun) return T(Text::kChoose);
    switch (run_way_text::KindOf(row)) {
      case RowKind::kMode: return run_way_text::kNextMode.In(German());
      case RowKind::kSteps: return run_way_text::kChange.In(German());
      case RowKind::kSwitch: return T(Text::kToggle);
      default: return T(Text::kOpenPack);
    }
  }

  void HandleOptions(const Actions& a) {
    if (new_run_ask_) {
      if (a.up || a.down) new_run_ask_choice_ = 1 - new_run_ask_choice_;
      if (a.back) {
        new_run_ask_ = false;
      } else if (a.accept) {
        ChooseNewRun(new_run_ask_choice_);
      }
      return;
    }
    if (code_panel_ != CodePanel::kNone) {
      HandleCode(a);
      return;
    }
    if (game_mode_page_) {
      HandleModePage(a);
      return;
    }
    const std::vector<OptionRow> rows = OptionRows();
    if (a.back || a.options) {
      state_ = State::kBrowsing;
      return;
    }
    if (rows.empty()) return;
    if (a.up) option_ = (option_ + rows.size() - 1) % rows.size();
    if (a.down) option_ = (option_ + 1) % rows.size();
    if (!a.accept) return;
    const OptionRow& row = rows[std::min(option_, rows.size() - 1)];
    switch (row.kind) {
      case OptionRow::Kind::kLeave:
        Leave();
        return;
      case OptionRow::Kind::kGame: {
        const std::vector<std::string> games = AllowedGames();
        std::vector<std::string> hidden = SplitList(REXCVAR_GET(portal_menu_hidden_games));
        if (GameShown(row.game)) {
          // The last shown game stays.
          if (ShownGames(games).size() <= 1) return;
          hidden.push_back(row.game);
        } else {
          hidden.erase(std::remove(hidden.begin(), hidden.end(), row.game), hidden.end());
        }
        std::string value;
        for (const std::string& game : hidden) value += (value.empty() ? "" : ";") + game;
        SetOption("portal_menu_hidden_games", value);
        REXLOG_INFO("Portal menu: option: {} {}", row.game, GameShown(row.game) ? "shown" : "hidden");
        break;
      }
      case OptionRow::Kind::kOwnedOnly:
        SetOption("portal_menu_owned_only", REXCVAR_GET(portal_menu_owned_only) ? "false" : "true");
        REXLOG_INFO("Portal menu: option: only the owned figures {}", REXCVAR_GET(portal_menu_owned_only) ? "on" : "off");
        break;
      case OptionRow::Kind::kOwnedFirst:
        SetOption("portal_menu_owned_first", REXCVAR_GET(portal_menu_owned_first) ? "false" : "true");
        REXLOG_INFO("Portal menu: option: the owned figures first {}", REXCVAR_GET(portal_menu_owned_first) ? "on" : "off");
        break;
      case OptionRow::Kind::kAskVersion:
        SetOption("portal_menu_ask_version", REXCVAR_GET(portal_menu_ask_version) ? "false" : "true");
        REXLOG_INFO("Portal menu: option: ask for the version {}", REXCVAR_GET(portal_menu_ask_version) ? "on" : "off");
        break;
      case OptionRow::Kind::kWishes:
        SetOption("portal_figure_wishes", REXCVAR_GET(portal_figure_wishes) ? "false" : "true");
        REXLOG_INFO("Portal menu: option: asking for real figures {}", REXCVAR_GET(portal_figure_wishes) ? "on" : "off");
        asks_ = !companion_request_ && AsksForToys(user_);
        HostLibrary().SetRealToysOnly(asks_);
        break;
      case OptionRow::Kind::kClassic:
        SetOption("portal_menu_classic", REXCVAR_GET(portal_menu_classic) ? "false" : "true");
        REXLOG_INFO("Portal menu: option: classic look {}", REXCVAR_GET(portal_menu_classic) ? "on" : "off");
        break;  // each look has its own tabs: made anew below
      case OptionRow::Kind::kGameMode:
        OpenModePage();
        return;
    }
    RebuildLibrary();
  }

  // --- a Soul Gem run's choice after a level, and its shop (Core of Light #284) ---

  // One page for both: up to three Skylanders in a row; the choice has "Nobody" for coins as its last place. False, and
  // nothing opened, for a choice when none waits.
  bool OpenRunPage(bool shop) {
    run_choices_ = run::CurrentChoices();
    if (!shop && run_choices_.offer.empty()) return false;
    run_shop_page_ = shop;
    run_focus_ = 0;
    state_ = State::kRun;
    REXLOG_INFO("Portal menu: run: {} ({} coins)", shop ? "the shop" : "a choice after a level", run_choices_.coins);
    return true;
  }

  // A Nuzlocke run's start: three packs, one Skylander in each, told apart by their element only. False when this player
  // has a first Skylander already. State::kRun with run_packs_ filled; then the one who came out (run_opened_).
  bool OpenPackPage() {
    run_packs_ = run::Packs(user_);
    run_opened_.clear();
    if (run_packs_.empty()) return false;
    run_focus_ = 0;
    state_ = State::kRun;
    REXLOG_INFO("Portal menu: run: three packs for player {}", player_ + 1);
    return true;
  }
  bool OnPackPage() const { return !run_packs_.empty() || !run_opened_.empty(); }

  void HandlePacks(const Actions& a) {
    if (!run_opened_.empty()) {
      if (a.accept || a.back) {
        // On the card of the one who came out: one more A puts them on the portal.
        if (const SkylanderInfo* sky = RunFigureOf(run_opened_); sky && GoTo(sky)) {
          kind_ = CurrentTab().kind;
        }
        run_opened_.clear();
        state_ = State::kBrowsing;
      }
      return;
    }
    if (a.back) {  // they stay for the next time the menu opens; the library behind them has no Skylander to pick yet
      StartCancel();
      return;
    }
    if (a.options) {  // the mode is changed or left there; closed again, the page comes back
      run_packs_.clear();
      run_offer_shown_ = false;
      OpenOptions();
      return;
    }
    const size_t places = run_packs_.size();
    if (a.left) run_focus_ = (run_focus_ + places - 1) % places;
    if (a.right) run_focus_ = (run_focus_ + 1) % places;
    if (a.details && run::RedrawsLeft() > 0 && run::RedrawPacks(user_)) {
      run_packs_ = run::Packs(user_);
      run_focus_ = 0;
      if (run_packs_.empty()) state_ = State::kBrowsing;
      return;
    }
    if (a.accept) TakePack(std::min(run_focus_, places - 1));
  }

  void TakePack(size_t index) {
    run_opened_ = run::OpenPack(user_, index);
    run_opened_at_ = Clock::now();
    run_packs_.clear();
    if (run_opened_.empty()) {  // the run file can't be written right now: the packs stay for the next time
      state_ = State::kBrowsing;
      return;
    }
    RebuildLibrary();
  }

  // As the launcher's page (Core of Light first_skylander_ui.cpp): a portal for each element, its symbol over it. The
  // chosen one's Skylander comes up out of the light.
  void DrawPacks(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    const bool opened = !run_opened_.empty();
    const float right = ImGui::GetIO().DisplaySize.x - area0.x, middle = (area0.x + right) / 2;
    const float base = area0.y + (area1.y - area0.y) * 0.66f;
    const auto light_of = [](Element element) {
      const ImVec4 col = ImGui::ColorConvertU32ToFloat4(ElementColor(element));
      const auto pale = [](float v) { return 0.35f + 0.65f * v; };
      return ImGui::ColorConvertFloat4ToU32({pale(col.x), pale(col.y), pale(col.z), 1});
    };
    const auto centred = [&](ImFont* font, float size, float x, float y, ImU32 col, const char* line) {
      OutlinedLabel(dl, font, size, {x - TextSize(font, size, line).x / 2, y}, col, line, S(2));
    };
    centred(TitleFont(), S(44), middle, area0.y, kGold, T(Text::kPacksTitle));
    const bool still = !menu_draw::Animated();
    if (opened) {
      const SkylanderInfo* sky = RunFigureOf(run_opened_);
      const Element element = sky ? ElementOf(*sky) : Element::kNone;
      const float r = S(280), age = std::chrono::duration<float>(Clock::now() - run_opened_at_).count();
      const float up = still ? 1.0f : 1.0f - std::pow(1.0f - std::clamp(age / 0.55f, 0.0f, 1.0f), 3.0f);
      const ImVec2 c{middle, base};
      DrawStonePortal(dl, c, r, light_of(element), false, element, still);
      const float big = r * 0.62f * (0.3f + 0.7f * up);
      if (sky) DrawFace(dl, {c.x, c.y + r * 0.05f - big * up}, big, sky, element, true);
      DrawStonePortal(dl, c, r, light_of(element), true, element, still);
      centred(TitleFont(), S(40), middle, c.y + r * menu_draw::kStonePortalBelow + S(10), kWhite, run_opened_.c_str());
      return;
    }
    centred(BoldFont(), S(22), middle, area0.y + S(62), kDim, run_way_text::kPacksInfo.In(German()));
    const float step = std::min(S(520), (right - area0.x) / float(run_packs_.size()));
    for (size_t i = 0; i < run_packs_.size(); ++i) {
      const float x = middle + (float(i) - float(run_packs_.size() - 1) / 2) * step;
      const ImVec2 p0{x - step / 2, area0.y + S(110)}, p1{x + step / 2, area1.y};
      if (MouseSelects(p0, p1)) run_focus_ = i;
      const bool chosen = i == run_focus_;
      const float r = step * (chosen ? 0.41f : 0.38f);
      const SkylanderInfo* sky = RunFigureOf(run_packs_[i]);
      const Element element = sky ? ElementOf(*sky) : Element::kNone, lit = chosen ? element : Element::kNone;
      const ImVec2 c{x, base};
      DrawStonePortal(dl, c, r, light_of(element), false, element, still);  // its own symbol in front; only the chosen one glows
      const float sway = still ? 0.0f : std::sin(float(ImGui::GetTime()) * 1.4f + float(i) * 2) * S(6);
      DrawElementBadge(dl, {c.x, c.y - r * 0.92f + sway}, r * 0.42f, element);
      DrawStonePortal(dl, c, r, light_of(element), true, lit, still);
      centred(BoldFont(), S(30), x, c.y + r * menu_draw::kStonePortalBelow + S(10), chosen ? kGold : kWhite,
              std::string(ElementLabel(element)).c_str());
      if (ImGui::IsMouseHoveringRect(p0, p1) && ImGui::IsMouseClicked(0)) {
        TakePack(i);
        return;
      }
    }
  }

  const std::vector<std::string>& RunNames() const { return run_shop_page_ ? run_choices_.shop : run_choices_.offer; }
  size_t RunPlaces() const { return RunNames().size() + (run_shop_page_ ? 0 : 1); }

  void HandleRun(const Actions& a) {
    if (OnPackPage()) {
      HandlePacks(a);
      return;
    }
    const size_t places = RunPlaces();
    if (a.back) {
      // The choice stays for the next time the menu opens.
      state_ = run_shop_page_ ? State::kOptions : State::kBrowsing;
      return;
    }
    if (places == 0) return;
    if (a.left) run_focus_ = (run_focus_ + places - 1) % places;
    if (a.right) run_focus_ = (run_focus_ + 1) % places;
    if (a.accept) ChooseRunPlace(std::min(run_focus_, places - 1));
  }

  void ChooseRunPlace(size_t place) {
    const std::string name = place < RunNames().size() ? RunNames()[place] : std::string();
    if (run_shop_page_) {
      if (!run::Buy(name)) {
        ShowToast(run_way_text::kTooFewShards.In(German()), 3.0f);
        return;
      }
    } else if (name.empty() ? !run::DeclineOffer() : !run::TakeOffer(name)) {
      state_ = State::kBrowsing;  // the run file can't be written right now: the choice stays for the next time
      return;
    }
    run_choices_ = run::CurrentChoices();
    if (!name.empty()) {
      char line[256];
      std::snprintf(line, sizeof(line), T(Text::kRunJoined), name.c_str());
      ShowToast(portal::run::IsPack(name) ? run_way_text::With(run_way_text::kPackOpen, German(), {name}) : std::string(line), 3.5f);
    } else {
      ShowToast(REXCVAR_GET(run_shop) ? run_way_text::ShardsText(run_choices_.coins, German())
                                      : std::string(run_way_text::kNobodyChosen.In(German())), 3.5f);
    }
    if (!name.empty() && run::Nuzlocke()) RebuildLibrary();  // the menu lists only who is in the run
    run_focus_ = 0;
    // The next choice when the level brought more than one.
    if (!run_shop_page_ && run_choices_.offer.empty()) state_ = State::kBrowsing;
  }

  // The plainest figure of a run's character, for its picture (the names are CharacterName's).
  static const SkylanderInfo* RunFigureOf(const std::string& name) { return menu_draw::FigureOfCharacter(name); }

  void DrawRun(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    if (OnPackPage()) {
      DrawPacks(dl, area0, area1);
      return;
    }
    const std::vector<std::string>& names = RunNames();
    const size_t places = RunPlaces();
    const float step = S(230), r = S(84);
    ImVec2 a, b;
    DrawOverlayPanel(dl, area0, area1, {std::max<size_t>(places, 3) * step + S(72), S(420)}, a, b);
    OutlinedLabel(dl, TitleFont(), S(34), {a.x + S(36), a.y + S(28)}, kGold,
                  T(run_shop_page_ ? Text::kRunShopOpen : Text::kRunOffer), S(2));
    const bool shop = REXCVAR_GET(run_shop);  // without it nothing takes Light Shards, so nothing speaks of them
    if (shop) {
      const std::string purse = run_way_text::ShardsWord(run_choices_.coins, German());
      const ImVec2 cs = TextSize(BoldFont(), S(24), purse);
      Label(dl, BoldFont(), S(24), {b.x - S(36) - cs.x, a.y + S(36)}, kWhite, purse);
      menu_draw::DrawShards(dl, {b.x - S(56) - cs.x, a.y + S(36) + cs.y / 2}, S(14));
    }
    if (places == 0) {
      Label(dl, BoldFont(), S(24), {a.x + S(36), a.y + S(130)}, kDim,
            run_choices_.shop_in > 0  ? run_way_text::ShopClosedText(run_choices_.shop_in, German())
            : run::AnyLevelFinished() ? T(Text::kRunShopEmpty) : run_way_text::kShopBeforeFirst.In(German()));
      return;
    }
    const float x0 = (a.x + b.x) / 2 - float(places - 1) * step / 2;
    for (size_t i = 0; i < places; ++i) {
      const ImVec2 c{x0 + float(i) * step, a.y + S(206)};
      const ImVec2 hit0{c.x - step / 2, c.y - r}, hit1{c.x + step / 2, c.y + r + S(90)};
      if (MouseSelects(hit0, hit1)) run_focus_ = i;
      const bool chosen = i == run_focus_;
      const bool nobody = i >= names.size();
      if (nobody) {
        if (chosen) dl->AddCircleFilled(c, r + S(6), kGold, 64);
        dl->AddCircleFilled(c, r, Rgba(20, 34, 84), 64);
        if (shop) {
          menu_draw::DrawShards(dl, c, r * 0.5f);
        } else {  // nobody: an empty place
          const float q = r * 0.34f;
          dl->AddCircle(c, q, kDim, 48, S(6));
          dl->AddLine({c.x - q * 0.7f, c.y + q * 0.7f}, {c.x + q * 0.7f, c.y - q * 0.7f}, kDim, S(6));
        }
      } else if (const SkylanderInfo* sky = RunFigureOf(names[i])) {
        DrawFace(dl, c, r, sky, ElementOf(*sky), chosen);
      }
      const std::string name = nobody ? T(Text::kRunNobody) : names[i];
      float size = S(24);
      if (const float w = TextSize(BoldFont(), size, name).x; w > step - S(16)) size *= (step - S(16)) / w;
      const ImVec2 ns = TextSize(BoldFont(), size, name);
      Label(dl, BoldFont(), size, {c.x - ns.x / 2, c.y + r + S(22)}, chosen ? kGold : kWhite, name);
      // The price, or what "Nobody" gives.
      if (run_shop_page_ || (nobody && shop)) {
        const uint32_t worth = nobody ? portal::run::kCoinsDeclined : portal::run::kShopPrice;
        const std::string text = (nobody ? "+" : "") + std::to_string(worth);
        const ImVec2 ts = TextSize(BoldFont(), S(21), text);
        const bool enough = nobody || run_choices_.coins >= worth;
        const float y = c.y + r + S(56);
        menu_draw::DrawShards(dl, {c.x - ts.x / 2 - S(6), y + ts.y / 2}, S(12));
        Label(dl, BoldFont(), S(21), {c.x - ts.x / 2 + S(10), y}, enough ? kWhite : kDim, text);
      }
      if (ImGui::IsMouseHoveringRect(hit0, hit1) && ImGui::IsMouseClicked(0)) {
        ChooseRunPlace(i);
        return;  // the names may be others now
      }
    }
  }

  // The answer to "Start a new run?": 0 yes, 1 no. Yes only opens the new run's rules, as they are now; Start there begins it.
  void ChooseNewRun(int choice) {
    new_run_ask_ = false;
    if (choice != 0) return;
    setup_seed_ = 0;
    EditMode([](auto& page) { page.Setup(); });
    REXLOG_INFO("Portal menu: the rules of a new run");
    mode_group_.reset();
    option_ = 0;
  }

  // The new run with the rules on the page. The options close: what comes now is the game, or a Nuzlocke run's packs.
  void StartNewRun() {
    if (!run::Page()) return;
    // The run on the page, which may be another than the one until now.
    const portal::run::Mode asked = EditMode([](auto& page) { page.Start(); }).mode();
    StoreModePage(false);
    game_mode_page_ = false;
    mode_group_.reset();
    option_ = 0;
    state_ = State::kBrowsing;
    if (run::CurrentMode() != asked) {
      // Core of Light wrote another mode while the page was open, and storing took it over: the answer was for this run,
      // not for that one.
      REXLOG_WARN("Portal menu: no new run, the game mode is {} by now, not {}", ModeName(run::CurrentMode()), ModeName(asked));
      ShowToast(T(Text::kModeChanged), 3.5f);
      run::FollowMode();  // that mode's run has its own rules
      RebuildLibrary();
      return;
    }
    ForgetLateNews();
    run::NewRun(setup_seed_);
    g_saved_here.clear();  // the old run's second chance
    ShowToast(T(run::Nuzlocke() ? Text::kNewNuzlockeDone : Text::kNewRunDone), 3.5f);
    run_offer_shown_ = false;  // a Nuzlocke run: its packs come up when the options close
    RebuildLibrary();
  }

  // Recent starts with what is on the portal besides the Skylanders, so A takes it off. By place in the character
  // list, so again after every Build: with games hidden the list is shorter, and the old place was past its end
  // (a crash while drawing, Core of Light #255).
  void FindExtras() {
    extras_.clear();
    if (library_.FromGuest()) return;  // what is on beside the Skylander is the host's, in the friend's tabs
    for (const SkylanderInfo* extra : {current_item_, current_sidekick_}) {
      if (auto index = library_.CharacterIndex(extra)) extras_.push_back(*index);
    }
  }

  // After an option changed: the lists again, on the same tab if it is still there.
  void RebuildLibrary() {
    const std::string title = CurrentTab().title;
    const Kind kind = CurrentTab().kind;
    library_.Build(user_);
    if (two_libraries_) other_library_.Build(user_);
    FindExtras();
    build_[0].columns.clear();
    build_[1].columns.clear();
    tab_ = element_ = selected_ = scroll_row_ = 0;
    followed_row_ = SIZE_MAX;  // follow the choice again
    for (size_t t = 0; t < library_.tabs().size(); ++t) {
      if (library_.tabs()[t].title != title) continue;
      if (CurrentTab().title != title || library_.tabs()[t].kind == kind) tab_ = t;
    }
  }

  // A second player takes their Skylander off and leaves the game: with the figure gone the game
  // shows its portal screen for that player, and the menu presses that screen's B ("leave the
  // game") as it closes.
  void Leave() {
    pending_paths_.clear();
    restore_ = false;
    item_change_ = false;
    // A player who leaves takes the sidekick or trap along if they brought it, and their vehicle.
    sidekick_change_ = current_sidekick_ != nullptr &&
                       (OwnVehicles() || g_sidekick_user == user_);
    sidekick_path_.reset();
    leave_ = true;
    ResumeGame();  // before the leave: the game has to see the figure go and show its screen
    // In a game that keeps the Skylander on while the menu is open it is still there: off now. Until 2026-12-22 it stayed
    // on and nobody left (Spyro's Adventure, reported on Discord).
    if (stays_on_ && lifted_.empty()) TakeOff();
    state_ = State::kWaiting;
    REXLOG_INFO("Portal menu: player {} leaves the game", player_ + 1);
  }

  void DrawOptions(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    if (game_mode_page_) {
      DrawModePage(dl, area0, area1);
      return;
    }
    const std::vector<OptionRow> rows = OptionRows();
    // Rows of 62 while they fit (Imaginators lists six games), lower ones without their second
    // line when not.
    const size_t visible = rows.size();
    const float row_h = std::max(S(40), std::min(S(62), (area1.y - area0.y - S(110)) / visible - S(8)));
    ScrollList(option_scroll_, followed_option_, wheel_, option_, visible, rows.size(),
               state_ == State::kOptions);
    const bool roomy = row_h >= S(58);
    ImVec2 a, b;
    DrawOverlayPanel(dl, area0, area1, {S(660), S(96) + visible * (row_h + S(8))}, a, b);
    Label(dl, BoldFont(), S(28), {a.x + S(28), a.y + S(22)}, kGold,
          T(Text::kOptions));
    for (size_t i = option_scroll_; i < rows.size() && i < option_scroll_ + visible; ++i) {
      const OptionRow& row = rows[i];
      const ImVec2 r0{a.x + S(24), a.y + S(78) + (i - option_scroll_) * (row_h + S(8))};
      const ImVec2 r1{b.x - S(24), r0.y + row_h};
      const bool active = i == option_;
      if (state_ == State::kOptions) {
        if (MouseSelects(r0, r1)) option_ = i;
        if (ImGui::IsMouseHoveringRect(r0, r1) && ImGui::IsMouseClicked(0)) {
          option_ = i;
          Actions click;
          click.accept = true;
          HandleOptions(click);
          return;
        }
      }
      DrawListRow(dl, r0, r1, active);
      std::string label;
      std::optional<bool> on;
      // A one-line row's text, a two-line row's title (its second line only in a roomy row).
      const float mid = r0.y + (row_h - S(30)) / 2;
      const float title = roomy ? r0.y + S(6) : mid;
      switch (row.kind) {
        case OptionRow::Kind::kLeave: {
          char text[96];
          std::snprintf(text, sizeof(text), T(Text::kLeaveInfo), player_ + 1);
          Label(dl, BoldFont(), S(23), {r0.x + S(20), title}, PlayerColor(player_), T(Text::kLeave));
          if (roomy) Label(dl, BoldFont(), S(16), {r0.x + S(20), r0.y + S(36)}, kDim, text);
          continue;
        }
        case OptionRow::Kind::kGame:
          label = std::string(T(Text::kShowGames)) + texts::Colon() + row.game;
          on = GameShown(row.game);
          break;
        case OptionRow::Kind::kOwnedOnly:
          label = T(Text::kOwnedOnly);
          on = REXCVAR_GET(portal_menu_owned_only);
          break;
        case OptionRow::Kind::kOwnedFirst:
          label = T(Text::kOwnedFirst);
          on = REXCVAR_GET(portal_menu_owned_first);
          break;
        case OptionRow::Kind::kAskVersion:
          Label(dl, BoldFont(), S(23), {r0.x + S(20), title}, kWhite, T(Text::kAskVersion));
          if (roomy) Label(dl, BoldFont(), S(15), {r0.x + S(20), r0.y + S(36)}, kDim, T(Text::kAskVersionInfo));
          on = REXCVAR_GET(portal_menu_ask_version);
          break;
        case OptionRow::Kind::kWishes:
          label = T(Text::kFigureWishes);
          on = REXCVAR_GET(portal_figure_wishes);
          break;
        case OptionRow::Kind::kClassic:
          label = T(Text::kClassicLook);
          on = REXCVAR_GET(portal_menu_classic);
          break;
        case OptionRow::Kind::kGameMode:
          Label(dl, BoldFont(), S(23), {r0.x + S(20), title}, kGold, T(Text::kGameMode));
          if (roomy) {
            Label(dl, BoldFont(), S(15), {r0.x + S(20), r0.y + S(36)}, kDim,
                  run_way_text::With(run_way_text::kNowOn, German(), {run_way_text::ModeName(run::CurrentMode()).In(German())}));
          }
          continue;
      }
      if (!label.empty()) Label(dl, BoldFont(), S(23), {r0.x + S(20), mid}, kWhite, label);
      DrawSwitch(dl, r0, r1, *on);
    }
  }

  // The question before a new run: what happens, "Yes" / "No".
  void DrawNewRunAsk(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    const float w = std::min(S(760), area1.x - area0.x - S(40));
    const float tw = w - S(72);
    const std::string info = run_way_text::NewRunText(run::CurrentPageState(), German());
    const float info_h = TextSize(BoldFont(), S(20), info, tw).y;
    ImVec2 a, b;
    DrawOverlayPanel(dl, area0, area1, {w, S(250) + info_h}, a, b);
    OutlinedLabel(dl, TitleFont(), S(32), {a.x + S(36), a.y + S(26)}, kGold, T(Text::kNewRunAsk), S(2));
    Label(dl, BoldFont(), S(20), {a.x + S(36), a.y + S(80)}, kDim, info, tw);
    if (const int picked = DrawYesNo(dl, a.x + S(36), b.x - S(36), a.y + S(100) + info_h, new_run_ask_choice_); picked >= 0) {
      ChooseNewRun(picked);
    }
  }

  // --- placing ---

  // The menu the game opened because this player has no Skylander on the portal: closing it with only a magic item or a
  // sidekick chosen leaves the game asking, the menu comes up again, and the item goes on without a Skylander, which the
  // game doesn't take in a Heroic Challenge (Core of Light #278). There the choice is kept for the Skylander chosen next.
  bool GameWaitsForSkylander() const {
    return auto_opened_ && !companion_request_ && lifted_.empty() && PlayerSkylanderSlots(user_).empty();
  }

  // Kept (`chosen`) or let go again; back to the Skylanders either way only when there is something to go on with one.
  void HoldExtra(bool chosen) {
    held_extra_ = true;
    if (!chosen) return;
    state_ = State::kBrowsing;  // chosen in the version list: that closes, else A there would put it on as a Skylander
    ShowToast(T(Text::kExtraWaits), 4.0f);
    OpenFirstTab();
  }

  void ToggleItem(const SkylanderInfo& item) {
    if (current_item_ == &item) {
      item_path_.reset();
      REXLOG_INFO("Portal menu: player {} takes off {}", player_ + 1, item.name);
    } else {
      if (ExtraRefused(item)) return;
      if (RealPortalHas(IsItem)) {
        ShowToast(T(Text::kRealItem));
        return;
      }
      std::optional<std::filesystem::path> path;
      if (const OwnedFigure* owned = library_.Owned(&item)) {
        path = owned->path;
      } else {
        path = CreateFigureFile(item);
      }
      if (!path) {
        REXLOG_WARN("Portal menu: could not create a figure file for {}", item.name);
        return;
      }
      if (OnRealPortal(*path)) {
        ShowToast(T(Text::kOnRealPortal));
        return;
      }
      item_path_ = path;
      REXLOG_INFO("Portal menu: player {} puts on {}", player_ + 1, item.name);
      if (ChestNeedsUpdate(item)) {  // it goes on all the same
        ShowToast(T(Text::kChestNeedsUpdate), 5.0f, true);
        REXLOG_INFO("Portal menu: {} opens only with the title update", item.name);
      }
    }
    item_change_ = true;
    if (GameWaitsForSkylander() && (item_path_ || held_extra_)) {
      current_item_ = item_path_ ? &item : nullptr;
      HoldExtra(current_item_ != nullptr);
      return;
    }
    StartCancel();
  }

  // A sidekick goes on next to the Skylanders in place of the one there, or off again if it is
  // that one; the player's Skylander stays.
  void ToggleSidekick(const SkylanderInfo& sidekick) {
    if (current_sidekick_ && current_sidekick_->id == sidekick.id) {
      sidekick_path_.reset();
      REXLOG_INFO("Portal menu: player {} takes off companion {}", player_ + 1, sidekick.name);
    } else {
      if (ExtraRefused(sidekick)) return;
      if (RealPortalHas(IsCompanion)) {
        ShowToast(T(Text::kRealSidekick));
        return;
      }
      std::optional<std::filesystem::path> path;
      const OwnedFigure* owned = library_.Owned(&sidekick);
      if (!owned) owned = library_.Owned(ToyBase(&sidekick));  // its file went away, the own one is left
      if (owned) {
        path = owned->path;
      } else {
        path = CreateFigureFile(sidekick);
      }
      if (!path) {
        REXLOG_WARN("Portal menu: could not create a figure file for {}", sidekick.name);
        return;
      }
      if (OnRealPortal(*path)) {
        ShowToast(T(Text::kOnRealPortal));
        return;
      }
      if (const auto other = OtherPlayersVehicle(user_, *path)) {
        char line[160];
        std::snprintf(line, sizeof(line), T(Text::kTaken), PlayerIndexOfUser(*other) + 1);
        ShowToast(line);
        return;
      }
      sidekick_path_ = path;
      if (sidekick.category == "Traps") MarkTrapPlayedLast(*path);
      REXLOG_INFO("Portal menu: player {} brings companion {}{}", player_ + 1, sidekick.name, ToyLogNote(&sidekick));
    }
    sidekick_change_ = true;
    if (GameWaitsForSkylander() && (sidekick_path_ || held_extra_)) {
      current_sidekick_ = sidekick_path_ ? &sidekick : nullptr;
      HoldExtra(current_sidekick_ != nullptr);
      return;
    }
    StartCancel();
  }

  // A villain's line in a trap's list (Core of Light discussion #79): the player's trap holding it goes on next to
  // the Skylander, else a new trap of `shape` with the villain inside (CreateVillainTrapFile).
  void BringVillainTrap(const SkylanderInfo& shape, const portal::TrapVillain& villain,
                        const std::filesystem::path& holding) {
    if (ExtraRefused(shape)) return;
    if (RealPortalHas(IsCompanion)) {
      ShowToast(T(Text::kRealSidekick));
      return;
    }
    std::optional<std::filesystem::path> path;
    std::error_code ec;
    if (!holding.empty() && std::filesystem::exists(holding, ec)) {
      path = holding;
    } else {
      path = CreateVillainTrapFile(shape.id, shape.variant, villain);
    }
    if (!path) {
      REXLOG_WARN("Portal menu: could not create a trap file for {} in {}", villain.name, shape.name);
      return;
    }
    if (OnRealPortal(*path)) {
      ShowToast(T(Text::kOnRealPortal));
      return;
    }
    sidekick_path_ = path;
    MarkTrapPlayedLast(*path);
    REXLOG_INFO("Portal menu: player {} brings a trap holding {} ({})", player_ + 1, villain.name,
                path == holding ? "theirs" : "new");
    sidekick_change_ = true;
    if (GameWaitsForSkylander()) {
      current_sidekick_ = &shape;
      HoldExtra(true);
      return;
    }
    StartCancel();
  }

  // A version picked in the version list: a companion's goes on next to the Skylander, else the
  // figures are placed.
  void ConfirmChoice(const Choice& choice) {
    if (choosing_companion_) {
      choosing_companion_ = false;
      if (choice.villain && choice.trap_shape) {
        BringVillainTrap(*choice.trap_shape, *choice.villain, choice.holding);
        return;
      }
      if (!choice.figures.empty() && choice.figures.front()) ToggleSidekick(*choice.figures.front());
      return;
    }
    if (choice.figures.size() == 1 && choice.figures.front() && choice.figures.front()->category == "Items") {
      ToggleItem(*choice.figures.front());  // a chest picked among its kind
      return;
    }
    Confirm(choice.figures);
  }

  // Each figure's file: the one `keep` (a recent entry) has for it, else the one played last, else
  // a new one.
  void Confirm(const std::vector<const SkylanderInfo*>& figures,
               const RecentEntry* keep = nullptr) {
    if (library_.FromGuest()) {
      if (const OwnedFigure* owned = figures.empty() ? nullptr : library_.Owned(figures.front()); owned && owned->guest) {
        ConfirmGuest(*figures.front(), *owned->guest);
      }
      return;
    }
    std::vector<std::filesystem::path> paths;
    std::vector<const SkylanderInfo*> placed;
    for (const SkylanderInfo* sky : figures) {
      if (!sky) continue;
      std::optional<std::filesystem::path> path;
      for (size_t i = 0; keep && i < keep->figures.size() && i < keep->paths.size(); ++i) {
        if (keep->figures[i] == sky) path = keep->paths[i];
      }
      if (!path && asks_ && !library_.Owned(sky)) return;  // its file went away meanwhile; nothing is made for a wish
      if (!path) {
        // The real toy's copy or the own file went away since the list was built: what is left of the two, no new one.
        if (const SkylanderInfo* base = ToyBase(sky); base && !library_.Owned(sky)) sky = base;
        // A toy known only by a file's name is never made: when its file went away after the list was built
        // (renamed or deleted outside the game), the base figure goes on instead (review).
        const auto name_twins = portal::FileNameTwins();
        if (!library_.Owned(sky) && std::any_of(name_twins.begin(), name_twins.end(),
                                                [&](const SkylanderInfo& t) { return &t == sky; })) {
          if (const SkylanderInfo* base = portal::ChaseTwinBase(*sky)) {
            REXLOG_WARN("Portal menu: {}'s file is gone, placing {} instead", sky->name, base->name);
            sky = base;
          }
        }
        if (const OwnedFigure* owned = library_.Owned(sky)) {
          path = owned->path;
        } else {
          path = CreateFigureFile(*sky);
          // A chase figure's new file is that figure for SkyOfFile at once (the lift, the toasts), not only after the
          // next IndexOwned: its data is the base's (review).
          if (path && portal::IsChaseTwin(sky)) {
            std::lock_guard lock(g_file_skies_mutex);
            g_file_skies[PathUtf8(path->lexically_normal())] = sky;
          }
        }
      }
      if (!path) {
        REXLOG_WARN("Portal menu: could not create a figure file for {}", sky->name);
        continue;
      }
      paths.push_back(*path);
      placed.push_back(sky);
    }
    ConfirmFiles(paths, placed);
  }

  void ConfirmFiles(const std::vector<std::filesystem::path>& chosen_paths,
                    const std::vector<const SkylanderInfo*>& chosen) {
    if (chosen_paths.empty()) return;
    std::vector<std::filesystem::path> paths = chosen_paths;
    std::vector<const SkylanderInfo*> figures = chosen;
    // hybrid, one swapper half of this player alone on the real portal (Core of Light #160): of the
    // chosen swapper only the other half goes on, next to it, and the game puts the two together as
    // two real halves. Not kept in Recent: without the real half there it would be a half alone.
    const SkylanderInfo* real_half = RealLoneSwapperHalfOf(user_);
    std::optional<size_t> other;
    if (real_half && chosen_paths.size() == chosen.size()) other = portal::OtherHalfFor(*real_half, chosen);
    if (other) {
      paths = {chosen_paths[*other]};
      figures = {chosen[*other]};
    } else {
      real_half = nullptr;
    }
    for (const auto& path : paths) {
      if (OnRealPortal(path)) {
        ShowToast(T(Text::kOnRealPortal));
        return;
      }
    }
    // Looked up again, not from taken_: the other player may have taken it since this menu opened.
    if (const auto holder = OtherPlayerWith(user_, paths, figures)) {
      char line[160];
      std::snprintf(line, sizeof(line), T(Text::kTaken), PlayerIndexOfUser(*holder) + 1);
      ShowToast(line);
      REXLOG_INFO("Portal menu: player {}: nothing placed, player {} has that figure on", player_ + 1, PlayerIndexOfUser(*holder) + 1);
      return;
    }
    // The run's rules (run_rules.h): a Soul Gem run's lock; with a team size, a Skylander out of
    // health stays out until the level ends (Core of Light #52; not in a hub, as the team), and a
    // full team takes no one new (the placement is one member, led by its first figure).
    // A creation crystal by the class of the Imaginator in the file going on (Core of Light #71).
    for (size_t i = 0; run::Active() && i < figures.size() && i < paths.size(); ++i) {
      if (!figures[i] || figures[i]->category != "Creation Crystals") continue;
      std::optional<portal::FigureStats> stats;
      if (const auto data = portal::LoadFigureFile(paths[i])) stats = portal::ParseFigureStats(*data);
      if (std::string why; run::CrystalLockedMessage(*figures[i], stats ? &*stats : nullptr, German(), why)) {
        ShowToast(why, 3.5f);
        REXLOG_INFO("Portal menu: player {}: {} not placed (its Imaginator's class is locked in this run)", player_ + 1,
                    figures[i]->name);
        return;
      }
    }
    for (const SkylanderInfo* sky : figures) {
      if (!sky) continue;
      if (std::string why; run::LockedMessage(*sky, German(), why)) {
        ShowToast(why, 3.5f);
        REXLOG_INFO("Portal menu: player {}: {} not placed (locked in this run)", player_ + 1, sky->name);
        return;
      }
      if (run::KeepsTiredOut() && run::InPlay() && IsTired(sky)) {
        char line[256];
        std::snprintf(line, sizeof(line), T(Text::kTiredStays), ShownName(*sky).c_str());
        ShowToast(WithWayOut(user_, line), 3.5f);
        REXLOG_INFO("Portal menu: player {}: {} not placed (out of health in this level)", player_ + 1, sky->name);
        return;
      }
    }
    // A swapper counts by its top, which may be the real one that stands there.
    const SkylanderInfo* lead = figures.empty() ? nullptr : figures.front();
    if (lead && real_half && portal::GetSwapperHalf(*real_half) == SwapperHalf::kTop) lead = real_half;
    if (std::string why; lead && run::TeamRefuses(user_, *lead, German(), why)) {
      ShowToast(WithWayOut(user_, why), 3.5f);
      REXLOG_INFO("Portal menu: player {}: {} not placed (the level's team is full)", player_ + 1,
                  lead->name);
      return;
    }
    if (asks_) {
      AskFor(paths, figures);
      return;
    }
    // This player's Skylander stands on the real portal: it stays (LiftPlayer left it on), so
    // another one goes on only once the toy is lifted off (TrapTeamRecomp #22); a lone swapper half
    // there takes the other half (above).
    if (real_half) {
      char line[256];
      std::snprintf(line, sizeof(line), T(Text::kRealOtherHalf), FigureName(*real_half).c_str(),
                    FigureName(*figures.front()).c_str());
      ShowToast(line, 3.5f);
      REXLOG_INFO("Portal menu: player {}: only {} goes on, next to {} on the real portal", player_ + 1,
                  figures.front()->name, real_half->name);
    } else if (const std::optional<std::string> real = RealSkylanderOf(user_)) {
      if (real->empty()) {
        ShowToast(T(Text::kRealStays), 3.5f);
      } else {
        char line[256];
        std::snprintf(line, sizeof(line), T(Text::kRealSkylander), real->c_str());
        ShowToast(line, 3.5f);
      }
      REXLOG_INFO("Portal menu: player {}'s Skylander stands on the real portal; nothing placed",
                  player_ + 1);
      return;
    }
    // Last, when nothing else keeps the Skylander off. Not for a quick swap or the swap wheel: they show no menu and go on
    // in the middle of the game; the next pick in the menu still has the hint.
    if (!quick_ && OlderHintDueFor(figures)) {
      OpenOlderHint(chosen_paths, chosen);
      return;
    }
    if (!real_half) guest_slot_ >= 0 ? NoteGuestPlay(guest_slot_, PlayOfFiles(paths)) : AddRecent(user_, paths);
    pending_paths_ = paths;
    restore_ = false;
    ResumeGame();  // before the swap: the game takes it as usual
    // Opened while the game asked for a companion (or in a game that keeps it on), the Skylander is
    // still on: off now, and the new one follows after the usual wait.
    if (stays_on_ && lifted_.empty()) TakeOff();
    state_ = State::kWaiting;
    REXLOG_INFO("Portal menu: player {} places {}{}", player_ + 1, figures.empty() ? std::string("?") : ComboName(figures),
                figures.empty() ? "" : ToyLogNote(figures.front()));
  }

  // --- older Skylanders are weaker in this game (SetOlderSkylanderHint) ---

  static bool OlderHintDueFor(const std::vector<const SkylanderInfo*>& figures) {
    if (g_older_hint.game.empty() || g_older_hint_shown) return false;
    portal::OlderHint hint;
    hint.game = g_older_hint.game;
    hint.full_strength = SettingOn(g_older_hint.full_strength);
    hint.wanted = SettingOn(g_older_hint.wanted);
    hint.run = run::Active();
    hint.guest = std::ranges::any_of(menu_input::ConnectedDevices(),
                                     [](const menu_input::ConnectedDevice& device) { return device.guest; });
    return portal::OlderHintDue(hint, figures);
  }

  void OpenOlderHint(const std::vector<std::filesystem::path>& paths, const std::vector<const SkylanderInfo*>& figures) {
    g_older_hint_shown = true;
    older_paths_ = paths;
    older_figures_ = figures;
    older_version_ = {};
    older_choice_ = 1;  // "Leave it as it is" first: A twice by mistake changes nothing
    older_frame_ = ImGui::GetFrameCount();
    older_from_ = state_;
    state_ = State::kOlderHint;
    REXLOG_INFO("Portal menu: player {} picks {}: the hint about older Skylanders", player_ + 1, ComboName(figures));
  }

  void HandleOlderHint(const Actions& a) {
    if (a.up) older_choice_ = (older_choice_ + 2) % 3;
    if (a.down) older_choice_ = (older_choice_ + 1) % 3;
    if (a.back) {
      // Back to the Skylanders, nothing goes on.
      state_ = older_from_;
    } else if (a.accept) {
      ChooseOlderHint(older_choice_);
    }
  }

  // 0 the switch on, 1 leave it, 2 leave it and never show this again; then the Skylander goes on.
  void ChooseOlderHint(int choice) {
    REXLOG_INFO("Portal menu: older Skylanders: {}", choice == 0 ? "at full strength from now on"
                                                     : choice == 1 ? "left as it is"
                                                                   : "left as it is, no hint any more");
    if (choice == 0) SetOption(g_older_hint.full_strength, "true");
    if (choice != 1) SetOption(g_older_hint.wanted, "false");
    state_ = older_from_;
    // Copied: placing looks at everything again, and the menu may be gone after it.
    const std::vector<std::filesystem::path> paths = older_paths_;
    const std::vector<const SkylanderInfo*> figures = older_figures_;
    ConfirmFiles(paths, figures);
    if (state_ == State::kWaiting && !older_version_.first.empty()) {
      library_.PickVersion(user_, older_version_.first, older_version_.second);
    }
  }

  // The window of the question before a new run, with three answers.
  void DrawOlderHint(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    const float w = std::min(S(760), area1.x - area0.x - S(40));
    const float tw = w - S(72);
    const char* info = T(Text::kOlderInfo);
    const float info_h = TextSize(BoldFont(), S(20), info, tw).y;
    const char* title = T(Text::kOlderTitle);
    float size = S(32);
    if (const float wide = TextSize(TitleFont(), size, title).x; wide > tw) size *= tw / wide;
    ImVec2 a, b;
    DrawOverlayPanel(dl, area0, area1, {w, S(316) + info_h}, a, b);
    OutlinedLabel(dl, TitleFont(), size, {a.x + S(36), a.y + S(26)}, kGold, title, S(2));
    Label(dl, BoldFont(), S(20), {a.x + S(36), a.y + S(80)}, kDim, info, tw);
    const char* answers[] = {T(Text::kOlderTurnOn), T(Text::kOlderLeave), T(Text::kOlderNever)};
    const int picked = DrawAnswers(dl, a.x + S(36), b.x - S(36), a.y + S(100) + info_h, answers, older_choice_);
    // Not the click on the card that opened this, nor the second one of a double click (as in the list of versions).
    if (picked >= 0 && ImGui::GetFrameCount() != older_frame_ && ImGui::GetIO().MouseClickedCount[0] == 1) {
      ChooseOlderHint(picked);
    }
  }

  // The toys behind these figures, for a wish; empty when one isn't there.
  std::vector<portal::WishedToy> ToysOf(const std::vector<const SkylanderInfo*>& figures) const {
    std::vector<portal::WishedToy> toys;
    for (const SkylanderInfo* sky : figures) {
      const OwnedFigure* owned = library_.Owned(sky);
      if (!owned) return {};
      toys.push_back(portal::WishedToyOf(*sky, owned->uid));
    }
    return toys;
  }

  // Instead of putting a copy on: everybody reads what this player would like, and the toy is theirs when it comes
  // (RealFigureArrived). The run's rules were asked above, as for any pick. The menu closes as with B, so the player goes on
  // with the Skylander they have.
  void AskFor(const std::vector<std::filesystem::path>& paths, const std::vector<const SkylanderInfo*>& figures) {
    if (paths.size() != figures.size()) return;
    portal::FigureWish wish;
    wish.player = user_;
    wish.name = ShownComboName(figures);
    for (size_t i = 0; i < paths.size(); ++i) {
      const OwnedFigure* owned = library_.OwnedAt(paths[i]);
      if (!owned || !figures[i]) {
        // The swap wheel can hold a file no toy stands behind.
        char line[256];
        std::snprintf(line, sizeof(line), T(Text::kNeverReal), wish.name.c_str());
        ShowToast(line, 3.5f);
        return;
      }
      wish.toys.push_back(portal::WishedToyOf(*figures[i], owned->uid));
    }
    const std::string name = wish.name;
    switch (g_wishes.Ask(std::move(wish), Clock::now())) {
      case portal::FigureWishes::Answer::kOtherAsked: {
        char line[256];
        std::snprintf(line, sizeof(line), T(Text::kOtherAsks), name.c_str());
        ShowToast(line, 3.5f);
        return;
      }
      case portal::FigureWishes::Answer::kWithdrawn:
        REXLOG_INFO("Portal menu: player {} no longer asks for {}", player_ + 1, ComboName(figures));
        break;
      case portal::FigureWishes::Answer::kAsked:
        REXLOG_INFO("Portal menu: player {} asks for {}", player_ + 1, ComboName(figures));
        ShowWishes();
        break;
    }
    StartCancel();
  }

  // A: one of the co-op guest's own figures. The run's rules as for any figure, then the usual wait (the game
  // sees the Skylander gone), and the add-on asks the guest for it (network_figures.h); it goes on when it
  // comes, for this player. `figure`: its entry in the guest's list.
  void ConfirmGuest(const SkylanderInfo& sky, const portal::NetworkGuestFigure& figure) {
    // A crystal by its Imaginator's class, which the card's padlock goes by; open while its data isn't there.
    const bool crystal = run::Active() && sky.category == "Creation Crystals";
    if (std::string why; (crystal && run::CrystalLockedMessage(sky, OwnedStats(&sky), German(), why)) ||
                         run::LockedMessage(sky, German(), why) || run::TeamRefuses(user_, sky, German(), why)) {
      ShowToast(why, 3.5f);
      REXLOG_INFO("Portal menu: player {}: the guest's {} not placed (the run's rules)", player_ + 1, sky.name);
      return;
    }
    if (run::KeepsTiredOut() && run::InPlay() && IsTired(&sky)) {
      char line[256];
      std::snprintf(line, sizeof(line), T(Text::kTiredStays), FigureName(sky).c_str());
      ShowToast(WithWayOut(user_, line), 3.5f);
      return;
    }
    if (RealSkylanderOf(user_)) {
      ShowToast(T(Text::kRealStays), 3.5f);
      return;
    }
    // As for the players here (OtherPlayerWith): a Skylander somebody else has on is theirs.
    if (const auto holder = OtherPlayerWith(user_, {}, {&sky})) {
      char line[160];
      std::snprintf(line, sizeof(line), T(Text::kTaken), PlayerIndexOfUser(*holder) + 1);
      ShowToast(line);
      REXLOG_INFO("Portal menu: player {}: the guest's {} not placed, player {} has that figure on", player_ + 1, sky.name,
                  PlayerIndexOfUser(*holder) + 1);
      return;
    }
    NoteGuestPlay(guest_slot_, {{}, figure.index});
    guest_pick_ = figure;
    pending_paths_.clear();
    restore_ = false;
    ResumeGame();
    if (stays_on_ && lifted_.empty()) TakeOff();
    state_ = State::kWaiting;
    REXLOG_INFO("Portal menu: player {} picks the guest's own {}", player_ + 1, sky.name);
  }

  // This player's Skylander off the portal: at once when the game has nothing to write for it, else as soon as that is
  // written, in OnDraw. The usual wait before the next one begins when it is off.
  void TakeOff() {
    save_wait_.emplace(PlayerSkylanderSlots(user_), "player " + std::to_string(player_ + 1) + "'s Skylander");
    if (save_wait_->Over()) FinishTakeOff();
  }
  // Whether the figures picked can't go on any more: it was asked at the pick, and the wait may have been seconds.
  bool PickIsTaken() const {
    std::vector<const SkylanderInfo*> figures;
    for (const auto& path : pending_paths_) {
      if (OnRealPortal(path)) return true;
      const std::optional<portal::FigureData> data = portal::LoadFigureFile(path);
      figures.push_back(data ? SkyOfFile(*data, path) : nullptr);
    }
    return !pending_paths_.empty() && OtherPlayerWith(user_, pending_paths_, figures).has_value();
  }
  void FinishTakeOff() {
    save_wait_.reset();
    lifted_ = LiftPlayer(user_, beside_);
    lift_time_ = Clock::now();
    if (leave_) leave_lifted_ = !lifted_.empty();  // nothing on: the game asks for this player already
  }

  // The end of the stop the menu made (PauseGameWhileMenuOpen), once: the next frame may come, or B, the pause menu's back.
  void ResumeGame() {
    if (!paused_game_) return;
    paused_game_ = false;
    if (still_picture_) {
      LetGameGo();
      REXLOG_INFO("Portal menu: the game goes on");
      return;
    }
    if (g_menu_pauses.fetch_sub(1) == 1) menu_input::TapButtonThroughMenu(user_, kBackButton);
    REXLOG_INFO("Portal menu: the game goes on (B)");
  }

  void StartCancel() {
    LeaveModePage(false);
    // B with a magic item or sidekick kept for a Skylander nobody chose: none of it goes on.
    if (held_extra_) item_change_ = sidekick_change_ = false;
    ResumeGame();
    save_wait_.reset();  // the Skylander was about to go off for this menu: it stays
    restore_ = true;
    state_ = State::kWaiting;
  }

  void ReleaseInput() {
    if (own_input_only_) {
      menu_input::SetUserHidden(user_, false);
    } else {
      menu_input::SetMenuOpen(false);
    }
  }

  void Finish() {
    LeaveModePage(false);
    ResumeGame();
    state_ = State::kDone;
    ReleaseInput();
    if (on_done_) on_done_();
  }

  // --- drawing ---

  void DrawHeader(ImDrawList* dl, ImVec2 p0, ImVec2 p1) {
    OutlinedLabel(dl, TitleFont(), S(46), {p0.x + S(38), p0.y + S(20)}, kGold, T(Text::kTitle),
                  S(2.5f));
    char player[32];
    std::snprintf(player, sizeof(player), T(Text::kPlayer), player_ + 1);
    const ImVec2 ts = TextSize(BoldFont(), S(24), player);
    const ImVec2 c1{p1.x - S(38), p0.y + S(26)};
    const ImVec2 c0{c1.x - ts.x - S(40), c1.y};
    dl->AddRectFilled(c0, {c1.x, c1.y + S(42)}, PlayerColor(player_), S(21));
    dl->AddRect(c0, {c1.x, c1.y + S(42)}, Rgba(255, 255, 255, 120), S(21), 0, S(2));
    Label(dl, BoldFont(), S(24), {c0.x + S(20), CapCentredY(c0.y + S(21), S(24))}, kWhite, player);
  }

  void DrawMessage(ImDrawList* dl, ImVec2 p0, ImVec2 p1, const Actions& a) {
    // Only a portal really there is "active"; Real USB portal only without one says it isn't found.
    std::string text = RealPortalConnected()                ? T(Text::kUsbActive)
                       : REXCVAR_GET(portal_mode) == "usb" ? T(Text::kUsbNotFound)
                                                           : T(Text::kNoPortal);
    if (wants_back_ && wanted_name_.empty()) {
      text = T(Text::kWantedBackAny);
    } else if (wants_back_) {
      char line[512];
      std::snprintf(line, sizeof(line), T(Text::kWantedBack), wanted_name_.c_str());
      text = line;
    }
    Label(dl, BoldFont(), S(30), {p0.x + S(60), (p0.y + p1.y) / 2 - S(30)}, kWhite, text,
          p1.x - p0.x - S(120));
    // Closes through kWaiting like B elsewhere, so this frame still draws as the message.
    if (a.back || a.accept) StartCancel();
  }

  // The details view of a swapper: LB / RB switches between its top and bottom half (HandleInput). Said in the
  // footer since CoL #201: a player looked for the bottom half's upgrade paths, and only the small Top / Bottom
  // chips over the panel hinted that there was another page. Nothing for a figure with one half.
  struct Button {
    std::string glyph;
    ImU32 colour;
    std::string label;
    bool round;
    std::string key;
  };

  // While another player may close the menu (MenuGuard) that comes first; what has no room beside it goes.
  std::vector<Button> FooterLine(float width, float gap = 0) const {
    std::vector<Button> buttons = FooterButtons();
    if (!guard_.Offers()) return buttons;
    buttons.insert(buttons.begin(), Button{"B", Rgba(232, 73, 43), T(Text::kHoldToClose), true, "B"});
    const auto total = [&] {
      float sum = 0;
      for (const Button& h : buttons) sum += HintWidth(h.glyph, h.label, h.round, h.key) + gap;
      return sum;
    };
    while (buttons.size() > 1 && total() > width) buttons.pop_back();
    return buttons;
  }

  // What the buttons do right now, for the bar at the bottom; Options, if there, is the last one.
  std::vector<Button> FooterButtons() const {
    std::vector<Button> out;
    const ImU32 grey = Rgba(78, 86, 120);
    auto add = [&](std::string_view glyph, ImU32 colour, std::string_view label, bool round, std::string_view key) {
      out.push_back({std::string(glyph), colour, std::string(label), round, std::string(key)});
    };
    auto add_half = [&] {
      if (PreviewFigures().size() >= 2) add("LB / RB", grey, T(Text::kHalf), false, "1 / 3");
    };
    // Without the emulated portal the menu only shows a message and has no library to look at
    // (it crashed here when B closed that message with the real USB portal active).
    if (state_ == State::kMessage && wants_back_) {
      add("A", Rgba(76, 175, 80), T(Text::kPutBack), true, "Enter");
      add("B", Rgba(232, 73, 43), T(Text::kBack), true, "Esc");
      return out;
    }
    // The details view: Y opens the figure file's backups; in their list A restores one (asks
    // first).
    if (state_ == State::kDetails && software_) {
      if (backups_open_ && backup_ask_) {
        add("A", Rgba(76, 175, 80), T(Text::kChoose), true, "Enter");
      } else if (backups_open_ && !backups_.empty()) {
        const bool copy = backup_ < backups_.size() && backups_[backup_].kind == BackupEntry::Kind::kCopy;
        add("A", Rgba(76, 175, 80), T(copy ? Text::kRestore : Text::kChoose), true, "Enter");
      }
      add("B", Rgba(232, 73, 43), T(Text::kBack), true, "Esc");
      if (!backups_open_) add_half();
      if (!backups_open_ && DetailFile()) {
        add("Y", Rgba(230, 180, 40), T(Text::kBackups), true, "P");
      }
      return out;
    }
    if (state_ == State::kMessage || state_ == State::kDetails || !software_) {
      add("B", Rgba(232, 73, 43), T(Text::kBack), true, "Esc");
      if (state_ == State::kDetails) add_half();
      return out;
    }
    if (state_ == State::kOptions) {
      if (const char* hint = OptionHint()) add("A", Rgba(76, 175, 80), hint, true, "Enter");
      add("B", Rgba(232, 73, 43), T(game_mode_page_ ? Text::kBack : Text::kClose), true, "Esc");
      return out;
    }
    if (state_ == State::kRun && OnPackPage()) {
      const bool opened = !run_opened_.empty();
      add("A", Rgba(76, 175, 80), T(opened ? Text::kPlayOn : Text::kOpenPack), true, "Enter");
      if (const uint32_t left = opened ? 0 : run::RedrawsLeft(); left > 0) {
        add("X", Rgba(46, 134, 222), run_way_text::With(run_way_text::kDrawAgain, German(), {std::to_string(left)}), true, "L");
      }
      if (!opened) {
        add("B", Rgba(232, 73, 43), T(Text::kBack), true, "Esc");
        add("Start", grey, T(Text::kOptions), false, "O");
      }
      return out;
    }
    if (state_ == State::kOlderHint) {
      add("A", Rgba(76, 175, 80), T(Text::kChoose), true, "Enter");
      add("B", Rgba(232, 73, 43), T(Text::kBack), true, "Esc");
      return out;
    }
    if (state_ == State::kRun) {
      if (RunPlaces() > 0) add("A", Rgba(76, 175, 80), T(Text::kChoose), true, "Enter");
      // The choice stays for the next time the menu opens.
      add("B", Rgba(232, 73, 43), run_shop_page_ ? T(Text::kBack) : run_way_text::kLater.In(German()), true, "Esc");
      return out;
    }
    const Character* character = SelectedCharacter();
    const bool item = state_ == State::kBrowsing && character && character->item;
    const bool sidekick = state_ == State::kBrowsing && character && character->sidekick;
    const char* accept = item && ItemOnPortal(*character)
                             ? T(Text::kTakeOff)
                         : sidekick ? (current_sidekick_ &&
                                               current_sidekick_->id == ShownVersion(*character).sky->id
                                           ? T(Text::kTakeOff)
                                           : T(Text::kBringAlong))
                         : asks_ && !item && !library_.FromGuest()
                             ? T(g_wishes.Asks(user_, ToysOf(PreviewFigures())) ? Text::kAskNoMore : Text::kAskFor)
                                    : T(Text::kPlace);
    add("A", Rgba(76, 175, 80), accept, true, "Enter");
    add("B", Rgba(232, 73, 43), T(Text::kBack), true, "Esc");
    add("X", Rgba(46, 134, 222), T(Text::kDetails), true, "L");
    if (state_ == State::kBuilding) {
      add("LB / RB", grey, T(Text::kHalf), false, "1 / 3");
      if (const BuildTile* tile = BuildTileAt(build_focus_); tile && tile->versions.size() > 1) {
        add("Y", Rgba(230, 180, 40), T(Text::kVariant), true, "P");
      }
    } else if (state_ == State::kBrowsing) {
      add("LT / RT", grey, T(Text::kCategory), false, "Q / E");
      if (!CurrentTab().recent) {
        add("LB / RB", grey, CurrentTab().items ? T(Text::kGame) : CurrentTab().titled ? T(Text::kTerrain) : T(Text::kElement), false,
                  "1 / 3");
      } else if (SelectedRecentSwapper()) {
        add("LB / RB", grey, T(Text::kChangeHalves), false, "1 / 3");
      }
      if (const RecentEntry* entry = SelectedRecent()) {
        add("R3", grey, T(entry->pinned ? Text::kUnpinRecent : Text::kPinRecent), false, "F");
        add("L3", grey, T(Text::kRemoveRecent), false, "Del");
      }
      if (const Character* character = SelectedCharacter(); character && OnGameCardTab()) {
        add("R3", grey,
                  T(library_.IsFavourite(character->FavouriteKey()) ? Text::kUnfavourite : Text::kFavourite),
                  false, "F");
      }
      if (const Character* card = SelectedCharacter(); card && StepsVersions(*card)) {
        add("Y", Rgba(230, 180, 40), T(Text::kNextVersion), true, T(Text::kNextVersionKey));
      } else if (current_item_) {
        add("Y", Rgba(230, 180, 40), T(Text::kTakeOffItem), true, "P");
      }
      // Options last, at the right edge when there is room.
      const std::string options = user_ > 0
                                      ? std::string(T(Text::kOptions)) + " / " + T(Text::kLeave)
                                      : std::string(T(Text::kOptions));
      add("Start", grey, options, false, "O");
    }
    return out;
  }

  void DrawFooter(ImDrawList* dl, ImVec2 p0, ImVec2 p1) {
    float x = p0.x + S(38);
    const float y = p1.y - S(54);
    for (const Button& h : FooterLine(p1.x - p0.x - S(76))) {
      // Options at the right edge when there is room.
      if (h.glyph == "Start") x = std::max(x, p1.x - S(38) - HintWidth(h.glyph, h.label, h.round, h.key) + S(28));
      x += Hint(dl, {x, y}, h.glyph, h.colour, h.label, h.round, h.key);
    }
  }

  // --- the new look (the owner's choice, 2026-12-22) ---

  // One column per element over the game's picture, the chosen Skylander large in a stone portal at the right, words
  // instead of boxes. portal_menu_classic keeps the look with the framed cards. The message without a portal and what
  // opens over the cards (versions, halves, details, options) are the same in both.
  // The tabs grouped by element: a column each. Recent and the rows with names (magic items by game,
  // vehicles by terrain) are a plain field of pictures.
  bool InColumns() const {
    const Tab& tab = CurrentTab();
    return NewLook() && !tab.recent && !tab.titled && !tab.items && tab.rows.size() > 1;
  }

  void ColumnMove(int across, int down) {
    const Tab& tab = CurrentTab();
    if (tab.rows.empty()) return;
    if (across) {
      element_ = (element_ + tab.rows.size() + size_t(across + int(tab.rows.size()))) % tab.rows.size();
    }
    const size_t count = tab.rows[element_].size();
    if (selected_ >= count) selected_ = count ? count - 1 : 0;  // a shorter column: its last one
    if (down < 0 && selected_ > 0) --selected_;
    if (down > 0 && selected_ + 1 < count) ++selected_;
  }

  // A figure's round picture. What the framed cards say with words is a mark here: a ring and a tick for the one on the
  // portal (blue from a real portal), a star for a favourite, the holder's colour, the cross and the padlock.
  void DrawFace(ImDrawList* dl, ImVec2 c, float r, const SkylanderInfo* sky, Element element, bool chosen) {
    if (chosen) {
      dl->AddCircleFilled(c, r + S(13), Rgba(255, 203, 61, 46), 64);
      dl->AddCircleFilled(c, r + S(6), kGold, 64);
    }
    dl->AddCircleFilled(c, r, ElementColor(element, 0.42f), 64);
    DrawFigurePicture(dl, {c.x - r, c.y - r}, {c.x + r, c.y + r}, sky, r);
  }

  void DrawTickMark(ImDrawList* dl, ImVec2 face, float r, ImU32 col) {
    dl->AddCircle(face, r + S(3), col, 64, S(4));
    const ImVec2 c{face.x + r * 0.72f, face.y + r * 0.72f};
    const float q = std::max(S(12), r * 0.26f);
    dl->AddCircleFilled(c, q + S(2), Rgba(12, 18, 44));
    dl->AddCircleFilled(c, q, col);
    const ImVec2 tick[] = {{c.x - q * 0.45f, c.y}, {c.x - q * 0.1f, c.y + q * 0.38f}, {c.x + q * 0.5f, c.y - q * 0.36f}};
    dl->AddPolyline(tick, 3, kWhite, 0, std::max(1.5f, q * 0.24f));
  }

  void DrawPadlock(ImDrawList* dl, ImVec2 c, float w) {
    const float h = w * 0.78f, r = w * 0.33f;
    dl->PathArcTo({c.x, c.y - h / 2}, r, 3.14159f, 2 * 3.14159f, 16);
    dl->PathStroke(kGold, 0, w * 0.15f);
    dl->AddRectFilled({c.x - w / 2, c.y - h / 2}, {c.x + w / 2, c.y + h / 2}, kGold, w * 0.13f);
    dl->AddCircleFilled({c.x, c.y - h * 0.08f}, w * 0.11f, kInk);
    dl->AddRectFilled({c.x - w * 0.045f, c.y - h * 0.08f}, {c.x + w * 0.045f, c.y + h * 0.25f}, kInk);
  }

  // Whether this player has it on the portal, and whether from a real one: the sidekick there or their own Skylander, a
  // co-op guest's by the very figure (ShownVersion has it first).
  std::pair<bool, bool> OnPortal(const Character& character, const SkylanderInfo& shown) const {
    if (library_.FromGuest()) return {GuestOn(&shown), false};
    if (character.sidekick) return {current_sidekick_ && current_sidekick_->id == shown.id, false};
    const bool real = mine_real_.count(character.name) != 0;
    return {real || mine_on_.count(character.name) != 0, real};
  }

  // Fallen or locked in a run, over a round picture. True: nothing else goes on it.
  bool DrawFaceState(ImDrawList* dl, ImVec2 c, float r, bool fallen, bool locked) {
    if (fallen) {
      dl->AddCircleFilled(c, r + S(1), Rgba(20, 14, 26, 105), 64);
      DrawFallenCross(dl, c, r * 0.8f);
    } else if (locked) {
      dl->AddCircleFilled(c, r + S(1), Rgba(8, 10, 24, 185), 64);
      DrawPadlock(dl, {c.x, c.y + r * 0.12f}, r * 0.62f);
    }
    return fallen || locked;
  }

  // Out of health for this level.
  void DrawFaceTired(ImDrawList* dl, ImVec2 c, float r) {
    dl->AddCircleFilled(c, r + S(1), Rgba(30, 6, 10, 140), 64);
    const float q = r * 0.48f;
    dl->AddLine({c.x - q, c.y - q}, {c.x + q, c.y + q}, Rgba(230, 50, 50, 235), S(6));
    dl->AddLine({c.x + q, c.y - q}, {c.x - q, c.y + q}, Rgba(230, 50, 50, 235), S(6));
  }

  void DrawFaceMarks(ImDrawList* dl, ImVec2 c, float r, const Character& character, bool favourite) {
    const SkylanderInfo* shown = ShownVersion(character).sky;
    bool on = false, real = false;
    if (character.item) {
      on = ItemOnPortal(character) != nullptr;
      if (character.versions.size() > 1) {
        // How many chests of this kind there are, on the picture's edge.
        const std::string count = "x" + std::to_string(character.versions.size());
        const float size = std::max(S(17), r * 0.3f);
        const ImVec2 ts = TextSize(BoldFont(), size, count.c_str());
        const ImVec2 at{c.x + r * 0.72f, c.y - r * 0.72f};
        const float w = std::max(ts.x + S(14), ts.y + S(4)), h = ts.y + S(4);
        dl->AddRectFilled({at.x - w / 2, at.y - h / 2}, {at.x + w / 2, at.y + h / 2}, kGold, h / 2);
        dl->AddText(BoldFont(), size, {at.x - ts.x / 2, at.y - ts.y / 2}, kInk, count.c_str());
      }
    } else {
      std::tie(on, real) = OnPortal(character, *shown);
    }
    // What is special about the toy, at the bottom left (the tick is at the right, the star at the top).
    const auto toy_mark = [&] {
      if (character.item || character.sidekick) return;
      const portal::ToyKind kind = portal::ToyKindOf(*shown);
      DrawToyKindMark(dl, {c.x - r * 0.72f, c.y + r * 0.72f}, std::max(S(13), r * 0.31f), kind, 255, ToyKindTexture(kind));
    };
    toy_mark();
    const bool fallen = !character.item && !character.sidekick && run::Fallen(*shown);
    if (DrawFaceState(dl, c, r, fallen, CardLocked(character, *shown))) return;
    if (!character.item && IsTired(shown)) DrawFaceTired(dl, c, r);
    // How many versions there are to choose from, as on the Swappers' pictures (the cards before 2026-12-22 said "3 versions").
    // None when the menu doesn't ask: the card stands for one version, and the figure information says which.
    if (!character.item && REXCVAR_GET(portal_menu_ask_version)) {
      const VersionPlace place = PlaceOf(character, shown);
      DrawVersionDots(dl, c, r, place.count, place.at);
    }
    // How a Swapper gets around (climbing, digging ...), opposite the star: the game has a picture of each skill (cakemc, 2026-12-23).
    if (auto trait = TraitOf(shown); trait && trait->image.starts_with("swap:")) {
      DrawTraitSymbol(dl, {c.x + r * 0.74f, c.y - r * 0.68f}, std::max(S(13), r * 0.31f), *trait);
    }
    // The villain a trap holds.
    if (const OwnedFigure* owned = character.sidekick || library_.FromGuest() ? library_.Owned(shown) : nullptr;
        owned && owned->trap && owned->trap->villain_id != 0) {
      if (ImTextureID art = GameArtTexture("villain:" + std::to_string(owned->trap->villain_id))) {
        const float q = r * 0.5f;
        const ImVec2 v{c.x + r * 0.6f, c.y - r * 0.5f};
        dl->AddCircleFilled(v, q + S(3), Rgba(120, 40, 160), 48);
        dl->AddImageRounded(art, {v.x - q, v.y - q}, {v.x + q, v.y + q}, {0, 0}, {1, 1}, IM_COL32_WHITE, q);
      }
    }
    if (on) {
      DrawTickMark(dl, c, r, real ? Rgba(50, 110, 210) : Rgba(60, 170, 80));
      toy_mark();  // again: the ring went across it
    }
    if (favourite) DrawFavouriteStar(dl, {c.x - r * 0.74f, c.y - r * 0.68f}, std::max(S(12), r * 0.27f));
    if (auto owner = TakenBy(character)) DrawHolder(dl, c, r, *owner);
  }

  // Another player's: dimmed, that player's colour and number.
  void DrawHolder(ImDrawList* dl, ImVec2 c, float r, uint32_t owner) {
    dl->AddCircleFilled(c, r + S(1), Rgba(8, 10, 26, 150), 64);
    dl->AddCircle(c, r + S(3), PlayerColor(owner), 64, S(4));
    char text[48];
    std::snprintf(text, sizeof(text), T(Text::kTaken), owner + 1);
    const float size = std::min(S(19), S(19) * 1.7f * r / std::max(1.0f, TextSize(BoldFont(), S(19), text).x));
    const ImVec2 ts = TextSize(BoldFont(), size, text);
    OutlinedLabel(dl, BoldFont(), size, {c.x - ts.x / 2, c.y - ts.y / 2}, kWhite, text, S(1.5f));
  }

  // A picture the mouse can point at and click; the chosen one afterwards.
  bool FaceMouse(ImVec2 c, float r, bool chosen) {
    if (state_ != State::kBrowsing) return chosen;
    const ImVec2 a{c.x - r, c.y - r}, b{c.x + r, c.y + r};
    return MouseSelects(a, b) ||
           (ImGui::IsMouseHoveringRect(a, b) && (ImGui::IsMouseClicked(0) || ImGui::IsMouseClicked(1))) || chosen;
  }

  void DrawScrollThumb(ImDrawList* dl, float x, float top, float bottom, size_t rows, size_t visible) {
    if (rows <= visible) return;
    const float h = bottom - top, y = top + h * float(scroll_row_) / float(rows);
    dl->AddRectFilled({x, y}, {x + S(6), y + h * float(visible) / float(rows)}, Rgba(255, 255, 255, 90), S(3));
  }

  // The symbol of a row without an element: its first one's (Trap Team's traps have a row of their own).
  Symbol RowSymbol(const Tab& tab, size_t row) const {
    if (row >= tab.rows.size() || tab.rows[row].empty()) return Symbol::kMagicItem;
    const SkylanderInfo* sky = library_.characters()[tab.rows[row].front()].versions.front().sky;
    if (sky->category == "Traps") return Symbol::kTrap;
    if (sky->category == "Vehicles" || sky->category == "Vehicle Variants") return Symbol::kVehicle;
    return IsCompanion(sky) ? Symbol::kSidekick : Symbol::kMagicItem;
  }

  void DrawColumns(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    const Tab& tab = CurrentTab();
    const size_t cols = tab.rows.size();
    const float step = std::min(S(136), (b.x - a.x) / float(cols));
    const float r = step * 0.40f, head = S(102), row_h = 2 * r + S(48);
    const float top = a.y + head;
    size_t longest = 1;
    for (const auto& row : tab.rows) longest = std::max(longest, row.size());
    const size_t visible = std::max<size_t>(1, size_t((b.y - top + S(24)) / row_h));
    columns_ = 1;
    if (selected_ != followed_card_) {
      followed_card_ = selected_;
      followed_row_ = SIZE_MAX;
    }
    ScrollList(scroll_row_, followed_row_, wheel_, selected_, visible, longest, state_ == State::kBrowsing);
    const float column_end = std::min(b.y, top + float(std::min(visible, longest)) * row_h - S(12));
    for (size_t e = 0; e < cols; ++e) {
      const float x = a.x + (float(e) + 0.5f) * step;
      const Element element = tab.elements[e];
      const bool mine = e == element_;
      if (mine) {
        dl->AddRectFilled({x - step * 0.47f, a.y}, {x + step * 0.47f, column_end}, ElementColor(element, 1.0f, 92), step * 0.47f);
      }
      const ImVec2 sign{x, a.y + S(48)};
      DrawElementBadge(dl, sign, std::min(S(30), step * 0.27f), element, mine ? 255 : 205, RowSymbol(tab, e));
      if (state_ == State::kBrowsing && ImGui::IsMouseClicked(0) &&
          ImGui::IsMouseHoveringRect({x - step / 2, a.y}, {x + step / 2, top})) {
        element_ = e;
        ColumnMove(0, 0);
      }
      const auto& row = tab.rows[e];
      const bool shown_guest = library_.FromGuest();
      for (size_t i = scroll_row_; i < row.size() && i < scroll_row_ + visible; ++i) {
        const ImVec2 c{x, top + (float(i - scroll_row_) + 0.5f) * row_h - S(12)};
        if (FaceMouse(c, r, false)) {
          element_ = e;
          selected_ = i;
          if (ImGui::IsMouseClicked(0)) {
            Activate();
            if (state_ != State::kBrowsing || library_.FromGuest() != shown_guest) return;
          }
          if (ImGui::IsMouseClicked(1)) StepVersion();
        }
        const bool chosen = e == element_ && i == std::min(selected_, row.size() - 1);
        const Character& character = library_.characters()[row[i]];
        const SkylanderInfo* sky = ShownVersion(character).sky;
        const float rr = chosen ? r * 1.14f : r;
        DrawFace(dl, c, rr, sky, character.element != Element::kNone ? character.element : ElementOf(*sky), chosen);
        DrawFaceMarks(dl, c, rr, character, library_.IsFavourite(character.FavouriteKey()));
      }
    }
    DrawScrollThumb(dl, a.x + float(cols) * step + S(8), top, column_end, longest, visible);
  }

  // Pictures in rows of `cols`, in up to four sections that each begin a row of their own (the items tab in the new look:
  // sidekicks, magic items, adventure packs, battle packs, with a line of text over them; everything else is one section).
  // Section `s` is the pictures from starts[s] to starts[s + 1]; an empty one takes no row. Moving down into a shorter row takes its
  // last one.
  struct FieldGrid {
    size_t count, cols;
    static constexpr size_t kSections = 4;
    std::array<size_t, kSections + 1> starts;
    size_t RowsOf(size_t s) const { return (starts[s + 1] - starts[s] + cols - 1) / cols; }
    size_t FirstRow(size_t s) const {
      size_t row = 0;
      for (size_t t = 0; t < s; ++t) row += RowsOf(t);
      return row;
    }
    size_t Rows() const { return FirstRow(kSections); }
    size_t Section(size_t i) const {
      size_t s = 0;
      while (s + 1 < kSections && i >= starts[s + 1]) ++s;
      return s;
    }
    std::pair<size_t, size_t> Cell(size_t i) const {
      const size_t s = Section(i);
      return {FirstRow(s) + (i - starts[s]) / cols, (i - starts[s]) % cols};
    }
    size_t At(size_t row, size_t col) const {
      for (size_t s = 0; s < kSections; ++s) {
        if (row < FirstRow(s) + RowsOf(s)) return std::min(starts[s] + (row - FirstRow(s)) * cols + col, starts[s + 1] - 1);
      }
      return count - 1;
    }
  };
  FieldGrid Grid() const {
    const size_t count = ItemCount();
    const Tab& tab = CurrentTab();
    size_t battle = count, packs = count, sidekicks = 0;
    if (NewLook() && tab.items && element_ < tab.packs_from.size() && element_ < tab.battle_from.size()) {
      battle = std::min(count, tab.battle_from[element_]);
      packs = std::min(battle, tab.packs_from[element_]);
      sidekicks = std::min(packs, tab.sidekicks);
    }
    return {count, std::max<size_t>(1, columns_), {0, sidekicks, packs, battle, count}};
  }

  // Recent, the rows with names: pictures with their names under them.
  void DrawField(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    const Tab& tab = CurrentTab();
    if (tab.titled || !tab.recent) {
      std::vector<std::string> titles;
      for (size_t e = 0; e < tab.rows.size(); ++e) {
        titles.push_back(tab.titled ? tab.row_titles[e] : std::string(ElementLabel(tab.elements[e])));
      }
      if (titles.size() > 1) {
        const int t = DrawPlainTabs(dl, a, b.x, S(25), titles, element_, row_first_, state_ == State::kBrowsing);
        if (t >= 0) {
          element_ = size_t(t);
          selected_ = scroll_row_ = 0;
          followed_row_ = SIZE_MAX;
        }
        a.y += S(62);
      }
    }
    const size_t count = ItemCount();
    const float step = std::min(S(158), (b.x - a.x) / 4), r = step * 0.35f, row_h = 2 * r + S(78);
    columns_ = std::max<size_t>(1, size_t((b.x - a.x) / step));
    const FieldGrid grid = Grid();
    const size_t rows = grid.Rows();
    // The lines over the sections take room of their own. The magic items have one only under sidekicks: the page is
    // called after them.
    const float heading = S(50);
    const auto headed = [&](size_t s) { return grid.RowsOf(s) > 0 && (s >= 2 || (s == 1 && grid.RowsOf(0) > 0) || grid.starts[1] > 0); };
    const auto headings = [&](size_t from, size_t to) {
      size_t n = 0;
      for (size_t s = 0; s < FieldGrid::kSections; ++s) n += headed(s) && grid.FirstRow(s) >= from && grid.FirstRow(s) < to;
      return float(n) * heading;
    };
    // As many rows as fit wherever the list is scrolled to.
    size_t visible = std::max<size_t>(1, size_t((b.y - a.y + S(16)) / row_h));
    const auto fits = [&](size_t n) {
      for (size_t from = 0; from + n <= std::max(rows, n); ++from) {
        if (float(n) * row_h + headings(from, from + n) > b.y - a.y + S(16)) return false;
      }
      return true;
    };
    while (visible > 1 && !fits(visible)) --visible;
    if (selected_ != followed_card_) {
      followed_card_ = selected_;
      followed_row_ = SIZE_MAX;
    }
    ScrollList(scroll_row_, followed_row_, wheel_, grid.Cell(std::min(selected_, count - 1)).first, visible, rows,
               state_ == State::kBrowsing);
    for (size_t s = 0; s < FieldGrid::kSections; ++s) {
      const size_t row = grid.FirstRow(s);
      if (!headed(s) || row < scroll_row_ || row >= scroll_row_ + visible) continue;
      OutlinedLabel(dl, BoldFont(), S(24),
                    {a.x + step * 0.5f - r, a.y + float(row - scroll_row_) * row_h + headings(scroll_row_, row) + S(12)}, kDim,
                    T(s == 0   ? Text::kSidekicksTab
                      : s == 1 ? Text::kItems
                      : s == 2 ? Text::kAdventurePacks
                               : Text::kBattlePacks),
                    S(1.5f));
    }
    const size_t shown_tab = tab_, shown_row = element_;
    const bool shown_guest = library_.FromGuest();
    for (size_t i = grid.At(scroll_row_, 0); i < count && grid.Cell(i).first < scroll_row_ + visible; ++i) {
      const auto [row, col] = grid.Cell(i);
      const ImVec2 c{a.x + (float(col) + 0.5f) * step,
                     a.y + float(row - scroll_row_) * row_h + headings(scroll_row_, row + 1) + r + S(14)};
      if (FaceMouse(c, r, false)) {
        selected_ = i;
        if (ImGui::IsMouseClicked(0)) {
          Activate();
          // An item kept for the next Skylander goes back to the first tab: `count` is this one's.
          if (state_ != State::kBrowsing || tab_ != shown_tab || element_ != shown_row || library_.FromGuest() != shown_guest) {
            return;
          }
        }
        if (ImGui::IsMouseClicked(1)) StepVersion();
      }
      const bool chosen = i == selected_;
      std::string name;
      if (tab.recent && i >= extras_.size()) {
        const RecentEntry& entry = library_.recent()[i - extras_.size()];
        DrawFace(dl, c, r, entry.figures[0], ElementOf(*entry.figures[0]), chosen);
        if (entry.figures.size() == 2 && !IsOwnBottom(*entry.figures[0], entry.figures[1])) {
          const ImVec2 half{c.x + r * 0.62f, c.y + r * 0.62f};
          dl->AddCircleFilled(half, r * 0.46f + S(3), Rgba(12, 18, 44), 48);
          DrawFace(dl, half, r * 0.46f, entry.figures[1], ElementOf(*entry.figures[1]), false);
        }
        if (entry.pinned) {
          const ImVec2 p{c.x - r * 0.72f, c.y - r * 0.72f};
          const float q = S(11);
          dl->AddQuadFilled({p.x, p.y - q}, {p.x + q, p.y}, {p.x, p.y + q}, {p.x - q, p.y}, kGold);
          dl->AddQuad({p.x, p.y - q}, {p.x + q, p.y}, {p.x, p.y + q}, {p.x - q, p.y}, kInk, S(2));
        }
        const auto any = [&](auto&& is) { return std::any_of(entry.figures.begin(), entry.figures.end(), is); };
        if (!DrawFaceState(dl, c, r, any([](const SkylanderInfo* s) { return run::Fallen(*s); }),
                           any([](const SkylanderInfo* s) { return run::Locked(*s); })) &&
            any([](const SkylanderInfo* s) { return IsTired(s); })) {
          DrawFaceTired(dl, c, r);
        }
        if (auto owner = TakenBy(entry)) DrawHolder(dl, c, r, *owner);
        name = ShownComboName(entry.figures);
      } else {
        const Character& character =
            library_.characters()[tab.recent ? extras_[i] : tab.rows[element_][i]];
        const SkylanderInfo* sky = ShownVersion(character).sky;
        DrawFace(dl, c, r, sky, character.element != Element::kNone ? character.element : ElementOf(*sky), chosen);
        DrawFaceMarks(dl, c, r, character, !tab.recent && !character.item && library_.IsFavourite(character.FavouriteKey()));
        name = CardName(character, *sky);
      }
      // Two lines at most, each in the middle.
      const float size = S(18), wrap = step - S(8);
      float y = c.y + r + S(11);
      size_t from = 0;
      for (int line = 0; line < 2 && from < name.size(); ++line) {
        size_t to = name.size();
        while (TextSize(BoldFont(), size, std::string_view(name).substr(from, to - from)).x > wrap) {
          const size_t space = name.rfind(' ', to - 1);
          if (space == std::string::npos || space <= from) break;
          to = space;
        }
        const std::string_view part = std::string_view(name).substr(from, to - from);
        const ImVec2 ts = TextSize(BoldFont(), size, part);
        const float fit = std::min(size, size * wrap / std::max(1.0f, ts.x));
        OutlinedLabel(dl, BoldFont(), fit, {c.x - ts.x * fit / size / 2, y}, chosen ? kGold : kWhite, part, S(1));
        y += S(22);
        from = to < name.size() ? to + 1 : name.size();
      }
    }
    DrawScrollThumb(dl, a.x + float(columns_) * step + S(6), a.y, b.y, rows, visible);
  }

  // The name under the portal. A card of several chests has its kind's; one picked in the list or standing on the portal
  // its own, from its file (#290).
  std::string HeroName(const std::vector<const SkylanderInfo*>& figures) const {
    if (!IsItem(figures[0])) return ShownComboName(figures);
    const Character* character = state_ == State::kBrowsing ? SelectedCharacter() : nullptr;
    if (character && character->item && character->versions.size() > 1 && !ItemOnPortal(*character)) {
      return portal::ChestCardName(FigureName(*figures[0]));
    }
    return WithFileNote(FigureName(*figures[0]), library_.SplitNote(figures[0]));
  }

  // The game's kinds between the two buttons that go through them, a step smaller than the games above.
  void DrawKinds(ImDrawList* dl, ImVec2 a, float right) {
    const auto [from, to] = library_.KindsOf(tab_);
    std::vector<std::string> titles;
    for (size_t t = from; t < to; ++t) {
      const Kind kind = library_.tabs()[t].kind;
      titles.emplace_back(T(kind == Kind::kItems      ? Text::kItems
                            : kind == Kind::kVehicles ? Text::kVehiclesTab
                            : kind == Kind::kTraps    ? Text::kTrapsTab
                            : kind == Kind::kCrystals ? Text::kCrystalsTab
                            : kind == Kind::kSidekicks ? Text::kSidekicksTab
                                                      : Text::kSkylandersTab));
    }
    const ImU32 grey = Rgba(50, 74, 124);
    const float size = S(25), glyph = HintWidth("LB", "", false, "1") - S(36) + S(26);
    Hint(dl, {a.x, a.y + size * 0.85f - S(15)}, "LB", grey, "", false, "1");
    float end = 0;
    const int t = DrawPlainTabs(dl, {a.x + glyph, a.y}, right - glyph, size, titles, tab_ - from, kind_first_,
                                state_ == State::kBrowsing, &end);
    Hint(dl, {end + S(26), a.y + size * 0.85f - S(15)}, "RB", grey, "", false, "3");
    if (t >= 0) SwitchKind(from + size_t(t));
  }

  // The chosen one at the right: standing in the portal, its name, level, gold and hat under it.
  void DrawHero(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    const std::vector<const SkylanderInfo*> figures = PreviewFigures();
    const float cx = (a.x + b.x) / 2, r = std::min(S(280), (b.x - a.x) * 0.48f);
    const ImVec2 c{cx, a.y + r * 1.32f};
    const Element element = figures.empty() ? Element::kNone : ElementOf(*figures[0]);
    const bool item = !figures.empty() && IsItem(figures[0]);
    ImVec4 col = ImGui::ColorConvertU32ToFloat4(item ? IM_COL32(120, 210, 255, 255) : ElementColor(element));
    const auto pale = [](float v) { return 0.35f + 0.65f * v; };
    const ImU32 light = ImGui::ColorConvertFloat4ToU32({pale(col.x), pale(col.y), pale(col.z), 1});
    DrawStonePortal(dl, c, r, light, false, item ? Element::kNone : element, !menu_draw::Animated());
    if (!figures.empty()) {
      // A new one grows in, a tenth of a second.
      if (figures[0] != hero_) {
        hero_ = figures[0];
        hero_time_ = Clock::now();
      }
      const float t =
          menu_draw::Animated()
              ? std::min(1.0f, std::chrono::duration<float>(Clock::now() - hero_time_).count() / 0.12f)
              : 1.0f;
      const float big = r * 0.615f * (0.9f + 0.1f * t);
      const ImVec2 face{cx, c.y + r * 0.05f - big};
      for (int i = 5; i >= 1; --i) {
        const ImVec4 l = ImGui::ColorConvertU32ToFloat4(light);
        dl->AddCircleFilled(face, big + S(6) * float(i), ImGui::ColorConvertFloat4ToU32({l.x, l.y, l.z, 0.05f}), 64);
      }
      DrawFace(dl, face, big, figures[0], element, false);
      if (figures.size() == 2 && !IsOwnBottom(*figures[0], figures[1])) {
        const ImVec2 half{face.x + big * 0.86f, face.y + big * 0.5f};
        dl->AddCircleFilled(half, big * 0.5f + S(4), Rgba(12, 18, 44), 64);
        DrawFace(dl, half, big * 0.5f, figures[1], ElementOf(*figures[1]), false);
      }
      if (run::Fallen(*figures[0])) DrawFallenCross(dl, face, big * 0.72f);
    }
    DrawStonePortal(dl, c, r, light, true, item ? Element::kNone : element, !menu_draw::Animated());
    if (figures.empty()) return;

    const float x = a.x + S(36), width = b.x - a.x - S(72);
    float y = c.y + r * kStonePortalBelow + S(26);
    const std::string name = HeroName(figures);
    const float sign = S(32), nx = x + 2 * sign + S(18), room = x + width - nx;
    float size = S(56);
    size = std::max(S(30), std::min(size, size * room / std::max(1.0f, TextSize(TitleFont(), size, name).x)));
    DrawFigureBadge(dl, {x + sign, y + S(30)}, sign, *figures[0], element);
    OutlinedLabel(dl, TitleFont(), size, {nx, y + S(30) - size * 0.6f}, kWhite, name, S(2));
    y += S(68);
    std::string line = item ? T(Text::kItems) : BadgeLabel(portal::VersionBadge(*figures[0]));
    if (line != figures[0]->game) line += (line.empty() ? "" : ", ") + std::string(figures[0]->game);
    float lx = nx;
    Label(dl, BoldFont(), S(22), {lx, y}, kDim, line);
    if (auto trait = TraitOf(figures.back(), OwnedStats(figures.back()))) {
      lx += TextSize(BoldFont(), S(22), line).x + S(30);
      DrawTraitSymbol(dl, {lx, y + S(14)}, S(14), *trait);
      Label(dl, BoldFont(), S(22), {lx + S(22), y}, kDim, trait->name);
    }
    y += S(44);
    // Which version it is, in the row of the level and the gold: under the name, or right of `first` when that is longer.
    const auto version_line = [&](std::string_view first, float first_size) {
      const float after = first.empty() ? 0 : x + TextSize(BoldFont(), first_size, first).x + S(24);
      Label(dl, BoldFont(), S(22), {std::max(nx, after), y + (first.empty() ? 0 : (first_size - S(22)) * 0.8f)}, kDim,
            VersionLine(figures));
    };
    if (run::Fallen(*figures[0])) {
      Label(dl, BoldFont(), S(30), {x, y}, Rgba(244, 96, 88), T(Text::kFallen));
      version_line(T(Text::kFallen), S(30));
      const auto grave = run::GraveOf(*figures[0]);
      char where[256];
      std::snprintf(where, sizeof(where), "%s", T(Text::kFallenInfo));
      if (run::FallenHere(*figures[0])) {
        std::snprintf(where, sizeof(where), "%s", run_way_text::kOutHere.In(German()));
      } else if (!grave.place.empty()) {
        std::snprintf(where, sizeof(where), T(grave.level ? Text::kFallenInAt : Text::kFallenIn), grave.place.c_str(), grave.level);
      }
      Label(dl, BoldFont(), S(22), {x, y + S(42)}, kDim, where, width);
      return;
    }
    // A swapper's details show one half at a time, each with its own level, gold and hat.
    const auto* shown = figures[state_ == State::kDetails ? std::min(detail_half_, figures.size() - 1) : 0];
    const OwnedFigure* owned = FileOf(shown);
    if (item || !owned || !owned->stats || IsCompanion(shown)) {  // no level on a trap or vehicle
      version_line({}, 0);
      // An item has no version line, so this stands in its row.
      if (ChestNeedsUpdate(*shown)) Label(dl, BoldFont(), S(22), {x, y}, kGold, T(Text::kChestNeedsUpdate), width);
      return;
    }
    const portal::FigureStats& stats = *owned->stats;
    char text[64];
    std::snprintf(text, sizeof(text), German() ? "Stufe %u" : texts::T("Level %u"), unsigned(stats.level));
    Label(dl, BoldFont(), S(27), {x, y}, kGold, text);
    version_line(text, S(27));
    const std::string gold = std::to_string(stats.gold);
    const float gw = TextSize(BoldFont(), S(27), gold).x;
    Label(dl, BoldFont(), S(27), {x + width - gw, y}, kWhite, gold);
    DrawGoldCoin(dl, {x + width - gw - S(20), y + S(17)}, S(12));
    y += S(42);
    const float bar = S(13);
    const float part = stats.next_xp > stats.level_xp
                           ? std::clamp(float(stats.xp - stats.level_xp) / float(stats.next_xp - stats.level_xp), 0.0f, 1.0f)
                           : 1.0f;
    dl->AddRectFilled({x, y}, {x + width, y + bar}, Rgba(8, 14, 36, 235), bar / 2);
    if (part > 0) dl->AddRectFilled({x, y}, {x + std::max(bar, width * part), y + bar}, kGold, bar / 2);
    y += bar + S(16);
    if (stats.hat && HatKnown(stats.hat) && y + S(56) < b.y) {
      DrawHat(dl, {x, y}, width, stats.hat, true);
      y += S(64);
    }
    if (state_ != State::kDetails || backups_open_ || !UpgradesFor(*shown)) return;  // else they stand on the page
    for (const std::string& fact : StatsLines(stats)) {
      const float h = TextSize(BoldFont(), S(18), fact, width).y;
      if (y + h > b.y) break;
      Label(dl, BoldFont(), S(18), {x, y}, kDim, fact, width);
      y += h + S(4);
    }
  }

  void DrawNewLook(ImDrawList* dl, float W, float H, const Actions& actions) {
    dl->AddRectFilled({0, 0}, {W, H}, kBackdrop);
    const float margin = std::max(W * 0.04f, (W - S(1900)) / 2);
    const float x0 = margin, x1 = W - margin;
    const float hero_w = std::min(S(580), (x1 - x0) * 0.33f);
    const float grid1 = x1 - hero_w - S(46), foot = S(934);
    HandleInput(actions);
    if (state_ == State::kDone || state_ == State::kWaiting) return;

    // The tabs between the two buttons that turn them.
    const std::vector<Place> places = Places();
    const std::vector<std::string> titles = Titles(places);
    const size_t active = PlaceShown(places);
    const ImU32 grey = Rgba(50, 74, 124);
    const float ty = S(68), size = S(29);
    const float glyph = HintWidth("LT", "", false, "Q") - S(36) + S(26);
    Hint(dl, {x0, ty + size * 0.85f - S(15)}, "LT", grey, "", false, "Q");
    char player[32];
    std::snprintf(player, sizeof(player), T(Text::kPlayer), player_ + 1);
    const ImVec2 ps = TextSize(BoldFont(), S(25), player);
    const float tabs_end = x1 - ps.x - S(60) - glyph;
    float end = 0;
    if (const int t = DrawPlainTabs(dl, {x0 + glyph, ty}, tabs_end, size, titles, active, tab_first_, state_ == State::kBrowsing, &end);
        t >= 0) {
      SwitchTab(t - int(active));
    }
    Hint(dl, {end + S(26), ty + size * 0.85f - S(15)}, "RT", grey, "", false, "E");
    dl->AddCircleFilled({x1 - ps.x - S(18), ty + size * 0.85f}, S(8), PlayerColor(player_));
    OutlinedLabel(dl, BoldFont(), S(25), {x1 - ps.x, CapCentredY(ty + size * 0.85f, S(25))}, kWhite, player, S(1.5f));

    ImVec2 area0{x0, S(158)};
    const ImVec2 area1{grid1, foot};
    if (state_ != State::kRun || !OnPackPage()) DrawHero(dl, {x1 - hero_w, S(130)}, {x1, foot});
    // The list stays under "Which version?", darker: the window asks about the picture chosen in it.
    const bool behind_window = state_ == State::kChoosing;
    const bool listed = state_ == State::kBrowsing || behind_window;
    if (listed && HasKinds()) {
      DrawKinds(dl, {x0, S(146)}, grid1);
      area0.y += S(66);
    }
    const Tab& tab = CurrentTab();
    if (listed && ShowsFriendNote()) {
      OutlinedLabel(dl, BoldFont(), S(23), {area0.x, area0.y - S(4)}, kDim, T(Text::kFriendNote), S(1.5f));
      area0.y += S(40);
    }
    if (listed) {
      if (!ItemCount()) {
        const char* text = run::NobodyPlaysHere() ? run_way_text::kNobodyHere.In(German())
                           : tab.empty_text                                            ? T(*tab.empty_text)
                           : NoToysYet()                                               ? T(Text::kNoRealToys)
                           : REXCVAR_GET(portal_menu_owned_only) && !tab.recent ? T(Text::kNothingOwned)
                                                                                : T(Text::kNothingRecent);
        // As wide as the list: the hint about the toys of Imaginators ran out of the picture (Core of Light #366).
        OutlinedLabel(dl, BoldFont(), S(28), {area0.x, area0.y + S(20)}, kWhite, text, S(1.5f), area1.x - area0.x);
        columns_ = 1;
      } else if (InColumns()) {
        DrawColumns(dl, area0, area1);
      } else {
        DrawField(dl, area0, area1);
      }
      if (behind_window) {
        dl->AddRectFilled({area0.x - S(20), S(140)}, {area1.x + S(30), area1.y + S(12)}, Rgba(8, 12, 38, 175), S(18));
      }
    }
    const State overlay = state_ == State::kDetails ? previous_state_ : state_;
    if (state_ == State::kDetails) {
      // The page of the figure alone.
    } else if (overlay == State::kChoosing) {
      DrawChoices(dl, area0, area1);
    } else if (overlay == State::kBuilding) {
      DrawBuilderPage(dl, area0, area1);
    }
    // One window at a time: the backups in place of the details they belong to.
    if (state_ == State::kDetails && !backups_open_) DrawDetailsPage(dl, area0, area1);
    if (state_ == State::kDetails && backups_open_) DrawBackups(dl, area0, area1);
    if (state_ == State::kOptions) DrawOptions(dl, area0, area1);
    if (state_ == State::kRun) DrawRun(dl, area0, area1);
    if (state_ == State::kOlderHint) DrawOlderHint(dl, area0, area1);

    const ImVec2 bar0{x0 - S(16), S(956)}, bar1{x1 + S(16), S(1044)};
    DrawMenuBar(dl, bar0, bar1);
    std::vector<Button> buttons = FooterLine(bar1.x - bar0.x - S(120), S(14));
    // The two buttons for the tabs stand beside them, the element is left and right.
    buttons.erase(std::remove_if(buttons.begin(), buttons.end(), [&](const Button& h) {
                    return h.glyph == "LT / RT" || (h.glyph == "LB / RB" && (InColumns() || HasKinds()) && state_ == State::kBrowsing);
                  }), buttons.end());
    float total = 0;
    for (const Button& h : buttons) total += HintWidth(h.glyph, h.label, h.round, h.key) + S(14);
    float x = std::max(bar0.x + S(60), (bar0.x + bar1.x - total + S(42)) / 2);
    for (const Button& h : buttons) {
      x += Hint(dl, {x, (bar0.y + bar1.y) / 2 - S(17)}, h.glyph, h.colour, h.label, h.round, h.key) + S(14);
    }
  }

  void DrawBody(ImDrawList* dl, ImVec2 p0, ImVec2 p1) {
    const float preview_w = (p1.x - p0.x) * 0.27f;
    const ImVec2 prev0{p0.x + S(38), p0.y + S(100)};
    const ImVec2 prev1{prev0.x + preview_w, p1.y - S(86)};
    const ImVec2 grid0{prev1.x + S(36), p0.y + S(100)};
    const ImVec2 grid1{p1.x - S(38), p1.y - S(86)};

    // Category tabs: Recent, the games, Items; inside the grid's width (SkylandersCoreOfLight #201: with every tab
    // the row ran past the menu's edge).
    const float tab_h = S(46);
    const std::vector<Place> places = Places();
    if (const int t = DrawTabRow(dl, grid0, grid1.x, Titles(places), PlaceShown(places), tab_first_, state_ == State::kBrowsing);
        t >= 0) {
      if (places[size_t(t)].other) SwapLibraries();
      tab_ = places[size_t(t)].tab;
      element_ = 0;
      selected_ = 0;
      scroll_row_ = 0;
      followed_row_ = SIZE_MAX;  // follow the choice again
    }

    ImVec2 area0{grid0.x, grid0.y + tab_h + S(20)};
    const Tab& tab = CurrentTab();
    if (!tab.recent) {
      DrawRowSelector(dl, area0, grid1.x, tab);
      area0.y += S(78);
    }
    if (ShowsFriendNote()) {
      Label(dl, BoldFont(), S(20), {area0.x, area0.y - S(8)}, kDim, T(Text::kFriendNote), grid1.x - area0.x);
      area0.y += S(28);
    }
    DrawPreview(dl, prev0, prev1, PreviewFigures());

    const size_t count = ItemCount();
    if (!count) {
      const bool filtered = REXCVAR_GET(portal_menu_owned_only) && !tab.recent;
      const char* text = run::NobodyPlaysHere() ? run_way_text::kNobodyHere.In(German())
                         : tab.empty_text ? T(*tab.empty_text)
                         : NoToysYet()   ? T(Text::kNoRealToys)
                         : filtered      ? T(Text::kNothingOwned)
                                         : T(Text::kNothingRecent);
      Label(dl, BoldFont(), S(26), {area0.x, area0.y + S(10)}, kDim, text, grid1.x - area0.x);
      columns_ = 1;
      if (state_ == State::kOptions) DrawOptions(dl, area0, grid1);
      if (state_ == State::kRun) DrawRun(dl, area0, grid1);
      return;
    }
    const float gap = S(16);
    const float card_w = S(172), card_h = S(236);
    columns_ = std::max<size_t>(1, size_t((grid1.x - area0.x + gap) / (card_w + gap)));
    const size_t rows_visible =
        std::max<size_t>(1, size_t((grid1.y - area0.y + gap) / (card_h + gap)));
    // Another card in the same row brings that row back into view too.
    if (selected_ != followed_card_) {
      followed_card_ = selected_;
      followed_row_ = SIZE_MAX;
    }
    ScrollList(scroll_row_, followed_row_, wheel_, selected_ / columns_, rows_visible,
               (count + columns_ - 1) / columns_, state_ == State::kBrowsing);

    dl->PushClipRect({area0.x - S(8), area0.y - S(8)}, {grid1.x + S(8), grid1.y}, true);
    const size_t shown_tab = tab_, shown_row = element_, first_row = scroll_row_;
    const bool shown_guest = library_.FromGuest();
    for (size_t i = first_row * columns_; i < count && i < (first_row + rows_visible) * columns_; ++i) {
      const size_t row = i / columns_ - first_row, col = i % columns_;
      const ImVec2 a{area0.x + col * (card_w + gap), area0.y + row * (card_h + gap)};
      const ImVec2 b{a.x + card_w, a.y + card_h};
      if (state_ == State::kBrowsing) {
        if (MouseSelects(a, b)) selected_ = i;
        if (ImGui::IsMouseHoveringRect(a, b) && ImGui::IsMouseClicked(0)) {
          selected_ = i;
          Activate();
          // An item kept for the next Skylander goes back to the first tab: `count` is this one's.
          if (tab_ != shown_tab || element_ != shown_row || library_.FromGuest() != shown_guest) break;
        }
        if (ImGui::IsMouseHoveringRect(a, b) && ImGui::IsMouseClicked(1)) {
          selected_ = i;
          StepVersion();
        }
      }
      if (tab.recent && i < extras_.size()) {
        DrawCharacterCard(dl, a, b, library_.characters()[extras_[i]], i == selected_, false);
      } else if (tab.recent) {
        DrawRecentCard(dl, a, b, library_.recent()[i - extras_.size()], i == selected_);
      } else {
        const Character& character = library_.characters()[tab.rows[element_][i]];
        DrawCharacterCard(dl, a, b, character, i == selected_,
                          !tab.items && library_.IsFavourite(character.FavouriteKey()));
      }
    }
    dl->PopClipRect();

    const size_t total_rows = (count + columns_ - 1) / columns_;
    if (total_rows > rows_visible) {
      const float track_h = grid1.y - area0.y;
      const float thumb_h = track_h * float(rows_visible) / float(total_rows);
      const float thumb_y = area0.y + track_h * float(scroll_row_) / float(total_rows);
      dl->AddRectFilled({grid1.x + S(12), thumb_y}, {grid1.x + S(18), thumb_y + thumb_h},
                        Rgba(255, 255, 255, 90), S(3));
    }

    const State overlay = state_ == State::kDetails ? previous_state_ : state_;
    if (overlay == State::kChoosing) DrawChoices(dl, area0, grid1);
    if (overlay == State::kBuilding) DrawBuilder(dl, area0, grid1);
    if (state_ == State::kDetails) DrawDetails(dl, area0, grid1);
    if (state_ == State::kDetails && backups_open_) DrawBackups(dl, area0, grid1);
    if (state_ == State::kOptions) DrawOptions(dl, area0, grid1);
    if (state_ == State::kRun) DrawRun(dl, area0, grid1);
    if (state_ == State::kOlderHint) DrawOlderHint(dl, area0, grid1);
  }

  // The rows of a tab: elements (medallion + name) or, for items, games. When the names don't
  // all fit, only the active row shows its name.
  void DrawRowSelector(ImDrawList* dl, ImVec2 a, float right, const Tab& tab) {
    const float h = S(58);
    auto label_of = [&](size_t e) -> std::string {
      if (tab.titled) return tab.row_titles[e];
      // A game tab's row without an element is its traps' (Trap Team on): named so, not "-".
      if (tab.elements[e] == Element::kNone && !tab.rows[e].empty() &&
          library_.characters()[tab.rows[e].front()].versions.front().sky->category == "Traps") {
        return T(Text::kTrapsTab);
      }
      return std::string(ElementLabel(tab.elements[e]));
    };
    auto width_of = [&](size_t e, bool with_label) {
      const float icon = tab.titled ? S(20) : S(62);
      return with_label ? icon + TextSize(BoldFont(), S(21), label_of(e)).x + S(22) : S(62);
    };
    float total = 0;
    for (size_t e = 0; e < tab.rows.size(); ++e) total += width_of(e, true) + S(10);
    const bool all_labels = tab.titled || total <= right - a.x;
    float x = a.x;
    for (size_t e = 0; e < tab.rows.size(); ++e) {
      const Element element = tab.titled ? Element::kNone : tab.elements[e];
      const bool active = e == element_;
      const bool with_label = all_labels || active;
      const float w = width_of(e, with_label);
      if (x + w > right) break;
      const ImVec2 b{x + w, a.y + h};
      dl->AddRectFilled({x, a.y}, b, active ? ElementColor(element, 1.0f, 255)
                                            : ElementColor(element, 0.40f, 210),
                        h / 2);
      if (active) dl->AddRect({x, a.y}, b, kGold, h / 2, 0, S(3));
      if (!tab.titled) {
        DrawElementBadge(dl, {x + h / 2, a.y + h / 2}, S(23), element, active ? 255 : 215, RowSymbol(tab, e));
      }
      if (with_label) {
        Label(dl, BoldFont(), S(21),
              {x + (tab.titled ? S(20) : S(60)), CapCentredY(a.y + h / 2, S(21))},
              active ? kInk : kWhite, label_of(e));
      }
      if (ImGui::IsMouseHoveringRect({x, a.y}, b) && ImGui::IsMouseClicked(0) &&
          state_ == State::kBrowsing) {
        element_ = e;
        selected_ = 0;
        scroll_row_ = 0;
        followed_row_ = SIZE_MAX;  // follow the choice again
      }
      x = b.x + S(10);
    }
  }

  void DrawCardFrame(ImDrawList* dl, ImVec2 a, ImVec2 b, Element element, bool selected) {
    if (selected) {
      dl->AddRectFilled({a.x - S(6), a.y - S(6)}, {b.x + S(6), b.y + S(6)}, Rgba(244, 196, 84, 80),
                        S(18));
    }
    GradientRect(dl, a, b, ElementColor(element, 0.62f, 255), ElementColor(element, 0.30f, 255),
                 S(14));
    dl->AddRect(a, b, selected ? kGold : Rgba(255, 255, 255, 46), S(14), 0,
                selected ? S(4) : S(1.5f));
  }

  // A collection tile: the picture on top, the name below and, if given, the version badge (S2,
  // LightCore) under the name. Returns the picture's rectangle.
  std::pair<ImVec2, ImVec2> DrawTile(ImDrawList* dl, ImVec2 a, ImVec2 b, Element element,
                                     bool selected, const SkylanderInfo* picture,
                                     const std::string& name, const std::string& badge = {}) {
    DrawCardFrame(dl, a, b, element, selected);
    const float pad = S(9);
    const ImVec2 p0{a.x + pad, a.y + pad};
    const ImVec2 p1{b.x - pad, a.y + pad + (b.x - a.x - 2 * pad)};
    DrawFigurePicture(dl, p0, p1, picture, S(12));
    const float size = S(19), wrap = b.x - a.x - S(14);
    const ImVec2 ts = TextSize(BoldFont(), size, name, wrap);
    const float x = ts.x < wrap ? (a.x + b.x - ts.x) / 2 : a.x + S(7);
    dl->PushClipRect(a, b, true);
    Label(dl, BoldFont(), size, {x, p1.y + S(5)}, kWhite, name, wrap);
    if (!badge.empty()) {
      const ImVec2 bs = TextSize(BoldFont(), S(15), badge);
      Label(dl, BoldFont(), S(15), {(a.x + b.x - bs.x) / 2, p1.y + S(8) + ts.y}, kGold, badge);
    }
    dl->PopClipRect();
    return {p0, p1};
  }

  // Darkens a card another player's figure is using and says whose it is.
  void DrawTaken(ImDrawList* dl, ImVec2 a, ImVec2 b, uint32_t owner) {
    dl->AddRectFilled(a, b, Rgba(8, 10, 26, 165), S(12));
    char text[48];
    std::snprintf(text, sizeof(text), T(Text::kTaken), owner + 1);
    const ImVec2 ts = TextSize(BoldFont(), S(19), text);
    const ImVec2 c{(a.x + b.x) / 2, (a.y + b.y) / 2};
    const ImVec2 q0{c.x - ts.x / 2 - S(14), c.y - S(15)}, q1{c.x + ts.x / 2 + S(14), c.y + S(15)};
    dl->AddRectFilled(q0, q1, PlayerColor(owner), S(15));
    dl->AddRect(q0, q1, Rgba(255, 255, 255, 140), S(15), 0, S(1.5f));
    Label(dl, BoldFont(), S(19), {c.x - ts.x / 2, c.y - ts.y / 2}, kWhite, text);
  }

  // A favourite's small gold star, in its picture's top-right corner.
  void DrawFavouriteStar(ImDrawList* dl, ImVec2 c, float r) {
    constexpr float kPi = 3.14159265f;
    ImVec2 pts[10];
    for (int i = 0; i < 10; ++i) {
      const float a = -kPi / 2 + i * kPi / 5.0f;
      const float rr = (i % 2) ? r * 0.42f : r;
      pts[i] = {c.x + std::cos(a) * rr, c.y + std::sin(a) * rr};
    }
    dl->AddConcavePolyFilled(pts, 10, kGold);
    dl->AddPolyline(pts, 10, kInk, ImDrawFlags_Closed, S(1.5f));
  }

  void DrawCharacterCard(ImDrawList* dl, ImVec2 a, ImVec2 b, const Character& character,
                         bool selected, bool favourite) {
    const Version& version = ShownVersion(character);
    const SkylanderInfo* shown = version.sky;
    const std::string name = CardName(character, *shown);
    const Element element = character.element != Element::kNone ? character.element : ElementOf(*shown);
    const auto [p0, p1] =
        DrawTile(dl, a, b, element, selected, shown, name, ShortBadge(*shown));
    if (character.item) {
      if (character.versions.size() > 1) {
        Pill(dl, {p0.x + S(6), p0.y + S(6)}, "x" + std::to_string(character.versions.size()), kGold, kInk);
      }
      if (ItemOnPortal(character)) {
        const float w = PillWidth(T(Text::kOnPortal), 15);
        Pill(dl, {(p0.x + p1.x - w) / 2, p1.y - S(30)}, T(Text::kOnPortal), Rgba(60, 170, 80),
             kWhite, 15);
      }
      if (CardLocked(character, *shown)) DrawLocked(dl, a, b);
      return;
    }
    // A favourite: a gold star on a dark disc in the picture's top-left corner, the same place on every card
    // (the owner, 2026-11-16: easy to see at a glance); the pills that start there move right of it.
    const float star_r = S(13);
    const float star_w = favourite ? 2 * (star_r + S(4)) + S(6) : 0;
    if (favourite) {
      const ImVec2 c{p0.x + S(6) + star_r + S(4), p0.y + S(6) + star_r + S(4)};
      dl->AddCircleFilled(c, star_r + S(4), Rgba(10, 12, 30, 225), 32);
      DrawFavouriteStar(dl, c, star_r);
    }
    if (character.swapper) Pill(dl, {p0.x + S(6) + star_w, p0.y + S(6)}, "SWAP", kGold, kInk);
    // On the portal: the sidekick there, or this player's own Skylander; blue for a real toy's copy
    // (TrapTeamRecomp #22: the menu didn't show what was on the portal, nor which was real).
    const auto [on_portal, real] = OnPortal(character, *shown);
    if (on_portal) {
      const char* pill = real ? T(Text::kPillRealPortal) : T(Text::kOnPortal);
      const float w = PillWidth(pill, 15);
      Pill(dl, {(p0.x + p1.x - w) / 2, p1.y - S(30)}, pill, real ? Rgba(50, 110, 210) : Rgba(60, 170, 80),
           kWhite, 15);
    }
    DrawElementBadge(dl, {p0.x + S(19), p1.y - S(19)}, S(15), character.element);
    const SkylanderInfo* trait_sky = version.bottom ? version.bottom : version.sky;
    if (auto trait = TraitOf(trait_sky, OwnedStats(trait_sky))) {
      DrawTraitSymbol(dl, {p1.x - S(21), p1.y - S(21)}, S(16), *trait);
    }
    // Not under "on the portal" (a vehicle with variants: the two pills sat on each other), nor when the menu doesn't ask.
    const size_t versions = REXCVAR_GET(portal_menu_ask_version) ? PlaceOf(character, shown).count : 1;
    if (versions > 1 && !on_portal) {
      Pill(dl, {p0.x + S(38), p1.y - S(27)},
           std::to_string(versions) + " " + T(Text::kVersions),
           Rgba(10, 12, 30, 200), kWhite);
    }
    const OwnedFigure* owned = library_.Owned(version.sky);
    if (!owned && version.bottom) owned = library_.Owned(version.bottom);
    float level_w = 0;
    if (owned && owned->stats) {
      const std::string lv = "Lv " + std::to_string(owned->stats->level);
      level_w = PillWidth(lv) + S(6);
      Pill(dl, {p1.x - S(6) - PillWidth(lv), p0.y + S(6)}, lv, kGold, kInk);
    }
    // A trap: the villain it holds, along its top, left of a level pill (TrapTeamRecomp #17), right of a
    // favourite's star.
    if (owned && owned->trap && (character.sidekick || library_.FromGuest())) {
      DrawVillainPill(dl, {p0.x + S(6) + star_w, p0.y + S(6)}, p1.x - p0.x - S(12) - level_w - star_w,
                      *owned->trap);
      // The villain's picture from the game, round as a badge in the picture's bottom-right corner
      // (SkylandersCoreOfLight #98); above the "on the portal" pill while the trap is on the portal.
      // Over half the card wide since 2026-12-18 (TrapTeamRecomp #35: a player wanted the villain as the main
      // picture; the owner: bigger, but the trap stays visible as the symbol behind it), so it also sits above
      // the "N versions" pill, which it would cover.
      if (owned->trap->villain_id != 0) {
        if (ImTextureID art = GameArtTexture("villain:" + std::to_string(owned->trap->villain_id))) {
          const float r = (p1.x - p0.x) * 0.56f / 2;
          const bool versions_pill = versions > 1 && !on_portal;
          const float bottom = on_portal ? p1.y - S(36) : versions_pill ? p1.y - S(33) : p1.y - S(6);
          const ImVec2 c{p1.x - S(6) - r, bottom - r};
          dl->AddCircleFilled(c, r + S(3), Rgba(120, 40, 160, 235), 64);
          dl->AddImageRounded(art, {c.x - r, c.y - r}, {c.x + r, c.y + r}, {0, 0}, {1, 1},
                              IM_COL32_WHITE, r);
        }
      }
    }
    if (auto owner = TakenBy(character)) DrawTaken(dl, a, b, *owner);
    if (IsTired(shown)) DrawTired(dl, a, b);
    // Companions (sidekicks, vehicles) go on another way and aren't locked (run_rules.h), traps with run_items_locked; a
    // creation crystal card by its Imaginators' classes too.
    if (!character.sidekick && run::Fallen(*shown)) {
      const float w = b.x - a.x;
      dl->AddRectFilled(a, b, Rgba(20, 14, 26, 105), S(12));
      DrawFallenCross(dl, {(a.x + b.x) / 2, a.y + w * 0.5f}, w * 0.38f);
    } else if (CardLocked(character, *shown)) {
      DrawLocked(dl, a, b);
    }
  }

  // Fallen in a Nuzlocke run: an X of two brush strokes, see-through, so the face under it stays clear.
  void DrawFallenCross(ImDrawList* dl, ImVec2 c, float r) {
    for (const float side : {1.0f, -1.0f}) {
      const ImVec2 p{c.x - r * side, c.y - r}, q{c.x + r * side, c.y + r};
      // Across the stroke, one long: thin at the ends, wide in the middle.
      const ImVec2 n{0.7071f, -0.7071f * side};
      const auto stroke = [&](float middle, float ends, ImU32 col) {
        const ImVec2 shape[] = {{p.x + n.x * ends, p.y + n.y * ends},     {c.x + n.x * middle, c.y + n.y * middle},
                                {q.x + n.x * ends, q.y + n.y * ends},     {q.x - n.x * ends, q.y - n.y * ends},
                                {c.x - n.x * middle, c.y - n.y * middle}, {p.x - n.x * ends, p.y - n.y * ends}};
        dl->AddConvexPolyFilled(shape, 6, col);
      };
      stroke(r * 0.23f, r * 0.13f, Rgba(40, 6, 10, 90));
      stroke(r * 0.18f, r * 0.08f, Rgba(235, 48, 44, 150));
    }
  }

  // Locked in a Soul Gem run: the card dimmed, a padlock and "Soul Gem" over its picture.
  void DrawLocked(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    dl->AddRectFilled(a, b, Rgba(8, 10, 24, 170), S(12));
    const float w = b.x - a.x;
    const ImVec2 c{(a.x + b.x) / 2, a.y + w * 0.42f};
    // The shackle, then the body with its keyhole.
    const float bw = S(46), bh = S(36), r = S(15);
    dl->PathArcTo({c.x, c.y - bh / 2}, r, 3.14159f, 2 * 3.14159f, 16);
    dl->PathStroke(kGold, 0, S(7));
    dl->AddLine({c.x - r, c.y - bh / 2}, {c.x - r, c.y - bh / 2 + S(4)}, kGold, S(7));
    dl->AddLine({c.x + r, c.y - bh / 2}, {c.x + r, c.y - bh / 2 + S(4)}, kGold, S(7));
    dl->AddRectFilled({c.x - bw / 2, c.y - bh / 2}, {c.x + bw / 2, c.y + bh / 2}, kGold, S(6));
    dl->AddCircleFilled({c.x, c.y - S(3)}, S(5), kInk);
    dl->AddRectFilled({c.x - S(2), c.y - S(3)}, {c.x + S(2), c.y + S(9)}, kInk);
    const char* text = T(Text::kLocked);
    const ImVec2 ts = TextSize(BoldFont(), S(16), text);
    const ImVec2 t{c.x - ts.x / 2, c.y + bh / 2 + S(10)};
    dl->AddRectFilled({t.x - S(10), t.y - S(4)}, {t.x + ts.x + S(10), t.y + ts.y + S(4)}, Rgba(60, 40, 120, 235),
                      S(12));
    Label(dl, BoldFont(), S(16), t, kWhite, text);
  }

  // A trap's villain as a pill at most `width` wide (a smaller font, then shortened, for the long
  // names): purple for a villain, dark for an empty trap.
  void DrawVillainPill(ImDrawList* dl, ImVec2 pos, float width, const portal::TrapContents& trap) {
    std::string text = TrapVillainText(trap);
    float size = 14;
    if (PillWidth(text, size) > width) size = 12;
    while (text.size() > 3 && PillWidth(text, size) > width) text = text.substr(0, text.size() - 4) + "...";
    Pill(dl, pos, text, trap.villain_id ? Rgba(120, 40, 160, 235) : Rgba(10, 12, 30, 200), kWhite, size);
  }

  // A Skylander out of health in this level: a red cross over its picture and the game's words.
  void DrawTired(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    dl->AddRectFilled(a, b, Rgba(30, 6, 10, 120), S(12));
    const float pad = S(26), w = b.x - a.x;
    const ImVec2 c0{a.x + pad, a.y + pad}, c1{b.x - pad, a.y + w - pad};
    dl->AddLine(c0, c1, Rgba(230, 50, 50, 230), S(7));
    dl->AddLine({c1.x, c0.y}, {c0.x, c1.y}, Rgba(230, 50, 50, 230), S(7));
    const char* text = T(Text::kTired);
    const ImVec2 ts = TextSize(BoldFont(), S(16), text);
    const ImVec2 c{(a.x + b.x) / 2, a.y + w * 0.5f};
    const ImVec2 q0{c.x - ts.x / 2 - S(10), c.y - S(13)}, q1{c.x + ts.x / 2 + S(10), c.y + S(13)};
    dl->AddRectFilled(q0, q1, Rgba(150, 25, 30, 235), S(13));
    Label(dl, BoldFont(), S(16), {c.x - ts.x / 2, c.y - ts.y / 2}, kWhite, text);
  }

  void DrawRecentCard(ImDrawList* dl, ImVec2 a, ImVec2 b, const RecentEntry& entry,
                      bool selected) {
    const Element element = ElementOf(*entry.figures[0]);
    const auto [p0, p1] =
        DrawTile(dl, a, b, element, selected, entry.figures[0], ShownComboName(entry.figures));
    // A swapper combination: the bottom's character small in the corner.
    if (entry.figures.size() == 2 && !IsOwnBottom(*entry.figures[0], entry.figures[1])) {
      const float s = (p1.x - p0.x) * 0.42f;
      dl->AddRectFilled({p1.x - s - S(7), p1.y - s - S(7)}, {p1.x - S(3), p1.y - S(3)},
                        Rgba(10, 12, 30, 220), S(10));
      DrawFigurePicture(dl, {p1.x - s - S(5), p1.y - s - S(5)}, {p1.x - S(5), p1.y - S(5)},
                        entry.figures[1], S(8));
    }
    Pill(dl, {p0.x + S(6), p0.y + S(6)}, GameShortName(entry.figures[0]->game),
         Rgba(10, 12, 30, 200), kWhite);
    DrawElementBadge(dl, {p0.x + S(19), p1.y - S(19)}, S(15), element);
    if (entry.figures.size() == 1 || IsOwnBottom(*entry.figures[0], entry.figures[1])) {
      // (a mixed swapper combination shows its bottom's picture in that corner instead)
      if (auto trait = TraitOf(entry.figures.back(), OwnedStats(entry.figures.back()))) {
        DrawTraitSymbol(dl, {p1.x - S(21), p1.y - S(21)}, S(16), *trait);
      }
    }
    if (const OwnedFigure* owned = entry.guest ? library_.Owned(entry.figures[0]) : library_.OwnedAt(entry.paths[0]);
        owned && owned->stats) {
      const std::string lv = "Lv " + std::to_string(owned->stats->level);
      Pill(dl, {p1.x - S(6) - PillWidth(lv), p0.y + S(6)}, lv, kGold, kInk);
    }
    if (entry.pinned) {
      // A gold diamond at the top: pinned, nothing pushes it out.
      const ImVec2 c{(p0.x + p1.x) / 2, p0.y + S(13)};
      const float r = S(10);
      dl->AddQuadFilled({c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}, kGold);
      dl->AddQuad({c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}, kInk, S(2));
    }
    if (auto owner = TakenBy(entry)) DrawTaken(dl, a, b, *owner);
  }

  // Level and gold, and the bar to the next level like the game's own one. Returns the y below it.
  float DrawLevelBar(ImDrawList* dl, ImVec2 a, float width, const portal::FigureStats& s,
                     float scale = 1.0f) {
    char text[96];
    std::snprintf(text, sizeof(text), German() ? "Stufe %u" : texts::T("Level %u"), unsigned(s.level));
    OutlinedLabel(dl, TitleFont(), S(30) * scale, a, kGold, text, S(1.5f));
    // Gold: the game's coin and the amount at the right.
    const std::string gold = std::to_string(s.gold);
    const ImVec2 gs = TextSize(BoldFont(), S(22) * scale, gold);
    const float coin = S(11) * scale;
    const ImVec2 cc{a.x + width - gs.x - coin - S(10), a.y + S(18) * scale};
    DrawGoldCoin(dl, cc, coin);
    Label(dl, BoldFont(), S(22) * scale, {cc.x + coin + S(6), a.y + S(6) * scale}, kWhite, gold);
    float y = a.y + S(42) * scale;
    const float h = S(24) * scale;
    const ImVec2 b0{a.x, y}, b1{a.x + width, y + h};
    dl->AddRectFilled(b0, b1, Rgba(8, 10, 28, 210), h / 2);
    const float fraction =
        s.next_xp > s.level_xp ? std::clamp(float(s.xp - s.level_xp) / float(s.next_xp - s.level_xp),
                                            0.0f, 1.0f)
                               : 1.0f;
    if (fraction > 0.0f) {
      const float inset = S(3);
      const float fill = std::max(h - 2 * inset, (width - 2 * inset) * fraction);
      GradientRect(dl, {b0.x + inset, b0.y + inset}, {b0.x + inset + fill, b1.y - inset},
                   Rgba(150, 228, 255), Rgba(40, 132, 228), (h - 2 * inset) / 2);
    }
    dl->AddRect(b0, b1, Rgba(255, 255, 255, 90), h / 2, 0, S(1.5f));
    if (s.next_xp) {
      std::snprintf(text, sizeof(text), "%u / %u %s", unsigned(s.xp), unsigned(s.next_xp),
                    T(Text::kXp));
    } else {
      std::snprintf(text, sizeof(text), "%u %s \xC2\xB7 %s", unsigned(s.xp), T(Text::kXp),
                    T(Text::kTopLevelShort));
    }
    const ImVec2 ts = TextSize(BoldFont(), S(15) * scale, text);
    OutlinedLabel(dl, BoldFont(), S(15) * scale, {(b0.x + b1.x - ts.x) / 2, y + (h - ts.y) / 2},
                  kWhite, text, S(1));
    return y + h + S(12) * scale;
  }

  // An upgrade as the game's icon: bright with a check when bought, dimmed otherwise.
  void DrawUpgradeIcon(ImDrawList* dl, ImVec2 a, float size, const FigureUpgrade& u, bool owned,
                       bool focused) {
    const ImVec2 b{a.x + size, a.y + size};
    if (focused) {
      dl->AddRectFilled({a.x - S(5), a.y - S(5)}, {b.x + S(5), b.y + S(5)},
                        Rgba(244, 196, 84, 90), S(14));
    }
    dl->AddRectFilled(a, b, owned ? Rgba(36, 56, 128, 235) : Rgba(16, 18, 36, 230), S(10));
    const float pad = size * 0.06f;
    if (ImTextureID t = ArtTexture(u.image)) {
      dl->AddImageRounded(t, {a.x + pad, a.y + pad}, {b.x - pad, b.y - pad}, {0, 0}, {1, 1},
                          owned ? IM_COL32_WHITE : Rgba(150, 150, 170, 120), S(8));
    } else if (u.image.empty()) {
      // A game without upgrade pictures (Spyro's Adventure lists them as text): an upgrade arrow,
      // gold once bought.
      const ImVec2 c{(a.x + b.x) / 2, (a.y + b.y) / 2};
      const float s = size * 0.22f;
      const ImU32 col = owned ? kGold : Rgba(150, 156, 190, 150);
      dl->AddTriangleFilled({c.x, c.y - s * 1.3f}, {c.x - s * 1.1f, c.y}, {c.x + s * 1.1f, c.y}, col);
      dl->AddRectFilled({c.x - s * 0.45f, c.y - S(1)}, {c.x + s * 0.45f, c.y + s * 1.2f}, col);
    } else {
      const ImVec2 qs = TextSize(TitleFont(), size * 0.45f, "?");
      Label(dl, TitleFont(), size * 0.45f, {(a.x + b.x - qs.x) / 2, (a.y + b.y - qs.y) / 2},
            Rgba(255, 255, 255, 90), "?");
    }
    dl->AddRect(a, b, focused ? kGold : owned ? Rgba(130, 205, 255, 200) : Rgba(255, 255, 255, 40),
                S(10), 0, focused ? S(3) : S(1.5f));
    if (owned && u.bit >= 0) {
      const float r = size * 0.15f;
      const ImVec2 c{b.x - r * 0.6f, b.y - r * 0.6f};
      dl->AddCircleFilled(c, r, Rgba(60, 170, 80));
      dl->AddCircle(c, r, IM_COL32_WHITE, 0, S(1.5f));
      const ImVec2 tick[] = {{c.x - r * 0.5f, c.y}, {c.x - r * 0.1f, c.y + r * 0.42f},
                             {c.x + r * 0.55f, c.y - r * 0.4f}};
      dl->AddPolyline(tick, 3, IM_COL32_WHITE, 0, std::max(1.5f, r * 0.28f));
    }
  }

  // The hat: its picture, the game's name for it and what it adds.
  float DrawHat(ImDrawList* dl, ImVec2 a, float width, uint16_t hat, bool compact) {
    const float pic = compact ? S(52) : S(70);
    auto info = HatInfoFor(hat);
    dl->AddRectFilled(a, {a.x + pic, a.y + pic}, Rgba(255, 255, 255, 26), S(10));
    ImTextureID t = info ? ArtTexture(info->image) : ImTextureID{};
    // None on this disc (Imaginators shows its hats as 3D models): another game's of the same hat.
    if (!t) t = OtherGameTexture("hat-" + std::to_string(hat) + ".png");
    if (t) {
      dl->AddImageRounded(t, {a.x + S(3), a.y + S(3)}, {a.x + pic - S(3), a.y + pic - S(3)}, {0, 0},
                          {1, 1}, IM_COL32_WHITE, S(8));
    } else {
      // No picture anywhere: a plain top hat.
      const ImU32 c = Rgba(255, 255, 255, 110);
      const float cx = a.x + pic * 0.5f;
      dl->AddRectFilled({cx - pic * 0.18f, a.y + pic * 0.24f}, {cx + pic * 0.18f, a.y + pic * 0.64f}, c,
                        pic * 0.04f);
      dl->AddRectFilled({cx - pic * 0.32f, a.y + pic * 0.64f}, {cx + pic * 0.32f, a.y + pic * 0.74f}, c,
                        pic * 0.05f);
    }
    const float x = a.x + pic + S(12);
    Label(dl, BoldFont(), compact ? S(19) : S(22), {x, a.y + S(2)}, kWhite, HatName(hat),
          width - pic - S(12));
    float y = a.y + (compact ? S(26) : S(32));
    if (info) {
      for (const HatStat& stat : info->stats) {
        float sx = x;
        if (ImTextureID t = ArtTexture(stat.image)) {
          dl->AddImage(t, {sx, y}, {sx + S(20), y + S(20)});
          sx += S(24);
        }
        Label(dl, BoldFont(), compact ? S(15) : S(17), {sx, y + S(1)}, Rgba(150, 230, 150),
              StatText(stat), width - (sx - a.x));
        y += compact ? S(20) : S(24);
      }
    }
    return std::max(y, a.y + pic) + S(10);
  }

  void DrawPreview(ImDrawList* dl, ImVec2 a, ImVec2 b,
                   const std::vector<const SkylanderInfo*>& figures) {
    if (figures.empty()) {
      dl->AddRectFilled(a, b, Rgba(255, 255, 255, 12), S(20));
      return;
    }
    const SkylanderInfo* main = figures[0];
    const bool item = IsItem(main);
    const Element element = ElementOf(*main);
    GradientRect(dl, a, b, ElementColor(element, 0.50f, 245), ElementColor(element, 0.18f, 245),
                 S(20));
    dl->AddRect(a, b, Rgba(255, 255, 255, 40), S(20), 0, S(1.5f));
    // Element band with the medallion.
    const float band = S(62);
    dl->AddRectFilled(a, {b.x, a.y + band}, ElementColor(element), S(20),
                      ImDrawFlags_RoundCornersTop);
    DrawElementBadge(dl, {a.x + S(40), a.y + band / 2}, S(25), element);
    Label(dl, BoldFont(), S(28), {a.x + S(76), a.y + S(14)}, kInk,
          item ? T(Text::kItems) : ElementLabel(element));

    // The picture, standing on a portal; a swapper combination shows both characters.
    float y = a.y + band + S(16);
    const float pic = std::min(b.x - a.x - S(80), S(170));
    const float cx = (a.x + b.x) / 2;
    const float portal_y = y + pic - pic * 0.07f;
    const float portal_bottom =
        DrawPortalOfPower(dl, {cx, portal_y}, pic * 1.5f,
                          item ? IM_COL32(120, 210, 255, 255) : ElementColor(element));
    const bool combo = figures.size() == 2 && !IsOwnBottom(*figures[0], figures[1]);
    if (combo) {
      const float s = pic * 0.58f;
      DrawFigurePicture(dl, {cx - s - S(5), y + pic - s - S(8)}, {cx - S(5), y + pic - S(8)},
                        figures[0], S(14));
      DrawFigurePicture(dl, {cx + S(5), y + pic - s - S(8)}, {cx + s + S(5), y + pic - S(8)},
                        figures[1], S(14));
    } else {
      DrawFigurePicture(dl, {cx - pic / 2, y}, {cx + pic / 2, y + pic}, main, S(18));
    }
    y = portal_bottom + S(14);

    const float wrap = b.x - a.x - S(44);
    const std::string name = ShownComboName(figures);
    OutlinedLabel(dl, TitleFont(), S(38), {a.x + S(22), y}, kWhite, name, S(2));
    y += TextSize(TitleFont(), S(38), name, wrap).y + S(8);
    // Badges.
    float bx = a.x + S(22);
    std::vector<std::string> badges;
    if (!item) badges.push_back(BadgeLabel(portal::VersionBadge(*main)));
    badges.emplace_back(GameShortName(main->game));
    for (const std::string& text : badges) {
      const ImVec2 ts = TextSize(BoldFont(), S(18), text);
      dl->AddRectFilled({bx, y}, {bx + ts.x + S(20), y + S(30)}, Rgba(255, 255, 255, 40), S(15));
      Label(dl, BoldFont(), S(18), {bx + S(10), y + S(4)}, kWhite, text);
      bx += ts.x + S(30);
    }
    if (auto trait = TraitOf(figures.back(), OwnedStats(figures.back()))) {
      const ImVec2 ts = TextSize(BoldFont(), S(18), trait->name);
      dl->AddRectFilled({bx, y}, {bx + ts.x + S(48), y + S(30)}, Rgba(244, 196, 84, 60), S(15));
      DrawTraitSymbol(dl, {bx + S(16), y + S(15)}, S(13), *trait);
      Label(dl, BoldFont(), S(18), {bx + S(36), y + S(4)}, kWhite, trait->name);
    }
    y += S(44);

    if (figures.size() == 2) {
      for (int i = 0; i < 2; ++i) {
        const SkylanderInfo* half = figures[i];
        const float bh = S(56);
        dl->AddRectFilled({a.x + S(22), y}, {b.x - S(22), y + bh},
                          ElementColor(ElementOf(*half), 0.62f, 240), S(12));
        Label(dl, BoldFont(), S(15), {a.x + S(36), y + S(5)}, Rgba(232, 232, 245),
              T(i == 0 ? Text::kTop : Text::kBottom));
        Label(dl, BoldFont(), S(21), {a.x + S(36), y + S(25)}, kWhite,
              portal::DisplayName(half->name), wrap - S(28));
        y += bh + S(8);
      }
      y += S(4);
    }

    if (const std::string version = VersionLine(figures); !version.empty()) {
      Label(dl, BoldFont(), S(18), {a.x + S(22), y - S(4)}, kWhite, version);
      y += S(28);
    }
    if (ChestNeedsUpdate(*main)) {
      Label(dl, BoldFont(), S(18), {a.x + S(22), y - S(4)}, kGold, T(Text::kChestNeedsUpdate), wrap);
    }
    const OwnedFigure* owned = FileOf(main);
    if (owned && !item && owned->stats) {
      const portal::FigureStats& stats = *owned->stats;
      const float width = b.x - a.x - S(44);
      y = DrawLevelBar(dl, {a.x + S(22), y}, width, stats);
      if (stats.hat && HatKnown(stats.hat)) y = DrawHat(dl, {a.x + S(22), y}, width, stats.hat, true);
      // The upgrades bought, as the game's icons in a row.
      if (auto upgrades = UpgradesFor(*main)) {
        const float size = S(46), gap = S(7);
        float x = a.x + S(22);
        int shown = 0, path_index = 0;
        for (const FigureUpgradePath& path : upgrades->paths) {
          for (const FigureUpgrade& u : path.upgrades) {
            if (path.kind == FigureUpgradePath::Kind::kStart) continue;
            if (!UpgradeOwned(stats, path, path_index, u)) continue;
            if (x + size > b.x - S(22)) {
              x = a.x + S(22);
              y += size + gap;
            }
            if (y + size > b.y - S(16)) break;
            DrawUpgradeIcon(dl, {x, y}, size, u, true, false);
            x += size + gap;
            ++shown;
          }
          if (path.kind == FigureUpgradePath::Kind::kPath) ++path_index;
        }
        if (shown) {
          y += size + gap;
        } else {
          Label(dl, BoldFont(), S(18), {a.x + S(22), y}, kDim, T(Text::kNoUpgrades), wrap);
          y += S(28);
        }
      }
      if (!stats.nickname.empty() && y + S(30) < b.y) {
        Label(dl, BoldFont(), S(21), {a.x + S(22), y + S(4)}, kDim, "\"" + stats.nickname + "\"",
              wrap);
      }
    }
  }

  void DrawOverlayPanel(ImDrawList* dl, ImVec2 area0, ImVec2 area1, ImVec2 size, ImVec2& a,
                        ImVec2& b) {
    const ImVec2 c{(area0.x + area1.x) / 2, (area0.y + area1.y) / 2};
    a = {c.x - size.x / 2, c.y - size.y / 2};
    b = {c.x + size.x / 2, c.y + size.y / 2};
    // Over the framed cards; the new look doesn't draw its pictures while something is open.
    if (!NewLook()) {
      dl->AddRectFilled({area0.x - S(12), area0.y - S(12)}, {area1.x + S(12), area1.y + S(12)},
                        Rgba(6, 10, 30, 160), S(18));
    }
    DrawWindow(dl, a, b);
  }

  void DrawChoices(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    const float row_h = S(70);
    const size_t visible = std::min<size_t>(choices_.size(), 6);
    ImVec2 a, b;
    DrawOverlayPanel(dl, area0, area1, {S(640), S(90) + visible * (row_h + S(8))}, a, b);
    // A trap's list with its villains (Core of Light discussion #79) asks for a trap, not a version.
    const bool trap_list = std::any_of(choices_.begin(), choices_.end(), [](const Choice& c) { return c.villain; });
    Label(dl, BoldFont(), S(28), {a.x + S(28), a.y + S(22)}, kGold,
          T(trap_list ? Text::kChooseTrap : Text::kChooseVersion));
    ScrollList(choice_scroll_, followed_choice_, wheel_, choice_, visible, choices_.size(),
               state_ == State::kChoosing);
    for (size_t i = choice_scroll_; i < choices_.size() && i < choice_scroll_ + visible; ++i) {
      const Choice& choice = choices_[i];
      const ImVec2 r0{a.x + S(24), a.y + S(78) + (i - choice_scroll_) * (row_h + S(8))};
      const ImVec2 r1{b.x - S(24), r0.y + row_h};
      const bool active = i == choice_;
      if (state_ == State::kChoosing) {
        if (MouseSelects(r0, r1)) choice_ = i;
        // Not the second click of a double click: the first one, on the card, opened this list, and the line that came
        // up under the mouse was picked unseen (Core of Light #252: a new trap with a villain nobody asked for).
        if (ImGui::IsMouseHoveringRect(r0, r1) && ImGui::IsMouseClicked(0) &&
            ImGui::GetIO().MouseClickedCount[0] == 1 &&
            ImGui::GetFrameCount() != choices_frame_) {  // nor that first click itself: the list is drawn in its frame
          ConfirmChoice(choice);
          return;
        }
      }
      DrawListRow(dl, r0, r1, active);
      const float ph = row_h - S(12);
      DrawFigurePicture(dl, {r0.x + S(8), r0.y + S(6)}, {r0.x + S(8) + ph, r0.y + S(6) + ph},
                        choice.figures[0], S(8));
      const float tx = r0.x + S(20) + ph;
      Label(dl, BoldFont(), S(23), {tx, r0.y + S(8)}, kWhite, choice.label);
      std::string sub = BadgeLabel(choice.badge);
      if (choice.villain) {
        // A villain's line: whether it goes on in the player's own trap or in a new one.
        sub = T(choice.holding.empty() ? Text::kVillainNewTrap : Text::kVillainYourTrap);
      } else {
        if (choice.figures[0]->game != CurrentTab().title) {
          sub += "   " + std::string(GameShortName(choice.figures[0]->game));
        }
        if (const OwnedFigure* owned = library_.Owned(choice.figures[0]); owned && owned->stats) {
          sub += "   Lv " + std::to_string(owned->stats->level);
        }
        if (HasWowPow(*choice.figures[0])) sub += "   Wow Pow";
        // A trap's own line says what its file holds, beside the villains' lines below it.
        if (const OwnedFigure* owned = library_.Owned(choice.figures[0]); owned && owned->trap) {
          sub += "   " + TrapVillainText(*owned->trap);
        }
      }
      Label(dl, BoldFont(), S(17), {tx, r0.y + S(39)}, kDim, sub);
      if (const auto owner = ChoiceTakenBy(choice)) DrawTaken(dl, r0, r1, *owner);
    }
  }

  // The two grids, the top one above, each with the chosen version's name; the preview shows
  // the combination.
  // The new look's builder: the elements once over both halves, each half two rows of round pictures. The one built so far
  // stands in the portal beside it.
  void DrawBuilderPage(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    size_t cols = 1, rows[2] = {1, 1};
    for (int half = 0; half < 2; ++half) {
      cols = std::max(cols, build_[half].columns.size());
      for (const auto& column : build_[half].columns) rows[half] = std::max(rows[half], column.size());
    }
    const float step = std::min(S(136), (b.x - a.x) / float(cols));
    const float title_h = S(52), head = S(92), half_gap = S(18);
    const float row_h = std::min(step * 0.80f + S(36), (b.y - a.y - head - 2 * title_h - half_gap) / float(rows[0] + rows[1]));
    const float r = std::min(step * 0.40f, row_h / 2 - S(12));

    // The elements, lit where the choice of the half in hand is.
    const BuildHalf& hand = build_[build_focus_ == 1 ? 1 : 0];
    for (size_t c = 0; c < hand.columns.size(); ++c) {
      const float x = a.x + (float(c) + 0.5f) * step;
      DrawElementBadge(dl, {x, a.y + S(40)}, std::min(S(30), step * 0.27f), hand.columns[c].front().element,
                       c == hand.col ? 255 : 205);
    }

    float y = a.y + head;
    for (int half = 0; half < 2; ++half) {
      BuildHalf& grid = build_[half];
      const bool focused = build_focus_ == half;
      const char* title = T(half == 0 ? Text::kTop : Text::kBottom);
      Label(dl, BoldFont(), S(25), {a.x + S(6), y + S(6)}, focused ? kGold : kDim, title);
      if (const BuildTile* tile = BuildTileAt(half)) {
        const float tx = a.x + S(6) + TextSize(BoldFont(), S(25), title).x + S(18);
        Label(dl, BoldFont(), S(25), {tx, y + S(6)}, focused ? kWhite : kDim,
              WithToyNote(portal::DisplayName(portal::SwapperBaseName(*tile->sky())), *tile->sky()));
      }
      y += title_h;
      if (focused && grid.col < grid.columns.size()) {
        const float x = a.x + (float(grid.col) + 0.5f) * step;
        dl->AddRectFilled({x - step * 0.47f, y}, {x + step * 0.47f, y + float(rows[half]) * row_h},
                          ElementColor(grid.columns[grid.col].front().element, 1.0f, 92), step * 0.47f);
      }
      for (size_t c = 0; c < grid.columns.size(); ++c) {
        for (size_t i = 0; i < grid.columns[c].size(); ++i) {
          const ImVec2 at{a.x + (float(c) + 0.5f) * step, y + (float(i) + 0.5f) * row_h};
          const ImVec2 t0{at.x - r, at.y - r}, t1{at.x + r, at.y + r};
          if (state_ == State::kBuilding &&
              (MouseSelects(t0, t1) || (ImGui::IsMouseHoveringRect(t0, t1) && ImGui::IsMouseClicked(0)))) {
            build_focus_ = half;
            grid.col = c;
            grid.row = i;
          }
          DrawBuildFace(dl, at, r, grid.columns[c][i], c == grid.col && i == grid.row, build_focus_ == half);
        }
      }
      y += float(rows[half]) * row_h + half_gap;
    }
  }

  // A dot per version on a round picture's lower edge, the shown one gold; nothing with one version only.
  void DrawVersionDots(ImDrawList* dl, ImVec2 c, float r, size_t count, size_t shown) {
    if (count < 2) return;
    // Between the marks at the bottom left and right, closer together when there are many.
    const float dot = std::min(S(13), r * 1.1f / float(count)), size = std::min(S(6), dot * 0.46f);
    float x = c.x - dot * float(count - 1) / 2;
    for (size_t i = 0; i < count; ++i, x += dot) {
      dl->AddCircleFilled({x, c.y + r - S(6)}, size, Rgba(10, 12, 30, 220));
      dl->AddCircleFilled({x, c.y + r - S(6)}, size * 0.7f, i == shown ? kGold : Rgba(255, 255, 255, 140));
    }
  }

  // One of its pictures: a dot per version under it, the other half dimmed but for its choice.
  void DrawBuildFace(ImDrawList* dl, ImVec2 c, float r, const BuildTile& tile, bool chosen, bool focused) {
    const SkylanderInfo* sky = tile.sky();
    const float rr = chosen && focused ? r * 1.1f : r;
    DrawFace(dl, c, rr, sky, tile.element, chosen && focused);
    if (chosen && !focused) dl->AddCircle(c, r + S(3), Rgba(255, 255, 255, 210), 64, S(4));
    DrawVersionDots(dl, c, rr, tile.versions.size(), tile.version);
    if (!focused && !chosen) dl->AddCircleFilled(c, r + S(1), Rgba(8, 10, 26, 110), 64);
    if (auto owner = TakenBy(sky)) DrawHolder(dl, c, rr, *owner);
  }

  void DrawBuilder(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    ImVec2 a, b;
    const float w = std::min(area1.x - area0.x, S(1240));
    DrawOverlayPanel(dl, area0, area1, {w, area1.y - area0.y}, a, b);
    Label(dl, BoldFont(), S(26), {a.x + S(28), a.y + S(20)}, kGold, T(Text::kBuildSwapper));
    const SkylanderInfo* top = BuiltHalf(0);
    const SkylanderInfo* bottom = BuiltHalf(1);
    if (top && bottom) {
      const std::string combo = ComboName({top, bottom});
      const ImVec2 cs = TextSize(TitleFont(), S(34), combo);
      OutlinedLabel(dl, TitleFont(), S(34), {b.x - S(28) - cs.x, a.y + S(14)}, kWhite, combo,
                    S(2));
    }

    // Tiles as large as both grids allow, the columns centred.
    size_t cols = 1, rows[2] = {1, 1};
    for (int half = 0; half < 2; ++half) {
      cols = std::max(cols, build_[half].columns.size());
      for (const auto& column : build_[half].columns) rows[half] = std::max(rows[half], column.size());
    }
    const float gap = S(10), label_h = S(38), name_h = S(26), half_gap = S(12);
    const float grids_y = a.y + S(72);
    const float rows_h = b.y - S(18) - grids_y - 2 * label_h - half_gap -
                         float(rows[0] - 1 + rows[1] - 1) * gap;
    const float tile_w =
        std::min({S(150), (b.x - a.x - S(56) - float(cols - 1) * gap) / float(cols),
                  rows_h / float(rows[0] + rows[1]) - name_h});
    const float tile_h = tile_w + name_h;
    const float x0 = (a.x + b.x - (float(cols) * tile_w + float(cols - 1) * gap)) / 2;

    float y = grids_y;
    for (int half = 0; half < 2; ++half) {
      BuildHalf& grid = build_[half];
      const bool focused = build_focus_ == half;
      const char* title = T(half == 0 ? Text::kTop : Text::kBottom);
      Label(dl, BoldFont(), S(23), {x0, y + S(4)}, focused ? kGold : kDim, title);
      if (const BuildTile* tile = BuildTileAt(half)) {
        const float tx = x0 + TextSize(BoldFont(), S(23), title).x + S(18);
        Label(dl, BoldFont(), S(20), {tx, y + S(6)}, focused ? kWhite : kDim,
              WithToyNote(portal::DisplayName(portal::SwapperBaseName(*tile->sky())), *tile->sky()));
      }
      y += label_h;
      for (size_t c = 0; c < grid.columns.size(); ++c) {
        for (size_t r = 0; r < grid.columns[c].size(); ++r) {
          const ImVec2 t0{x0 + float(c) * (tile_w + gap), y + float(r) * (tile_h + gap)};
          const ImVec2 t1{t0.x + tile_w, t0.y + tile_h};
          if (state_ == State::kBuilding &&
              (MouseSelects(t0, t1) ||
               (ImGui::IsMouseHoveringRect(t0, t1) && ImGui::IsMouseClicked(0)))) {
            build_focus_ = half;
            grid.col = c;
            grid.row = r;
          }
          const bool chosen = c == grid.col && r == grid.row;
          DrawBuildTile(dl, t0, t1, grid.columns[c][r], chosen, build_focus_ == half);
        }
      }
      y += float(rows[half]) * (tile_h + gap) - gap + half_gap;
    }
  }

  // A builder tile: the half's picture, the character's name below, the version's own word
  // ("Legendary") and one dot per version on the picture, the level. The other grid is dimmed but
  // for its choice.
  void DrawBuildTile(ImDrawList* dl, ImVec2 a, ImVec2 b, const BuildTile& tile, bool chosen,
                     bool focused) {
    const SkylanderInfo* sky = tile.sky();
    DrawCardFrame(dl, a, b, tile.element, chosen && focused);
    if (chosen && !focused) dl->AddRect(a, b, Rgba(255, 255, 255, 190), S(14), 0, S(3));
    const float pad = S(7);
    const ImVec2 p0{a.x + pad, a.y + pad};
    const ImVec2 p1{b.x - pad, a.y + pad + (b.x - a.x - 2 * pad)};
    DrawFigurePicture(dl, p0, p1, sky, S(10));
    const std::string base = portal::DisplayName(portal::SwapperBaseName(*sky));
    const std::string_view character = portal::CharacterName(*sky);
    const std::string name = character.empty() ? base : portal::DisplayName(character);
    dl->PushClipRect(a, b, true);
    const ImVec2 ts = TextSize(BoldFont(), S(16), name);
    Label(dl, BoldFont(), S(16), {std::max(a.x + S(5), (a.x + b.x - ts.x) / 2), p1.y + S(4)},
          kWhite, name);
    if (base.size() > name.size() &&
        base.compare(base.size() - name.size(), name.size(), name) == 0) {
      std::string word = base.substr(0, base.size() - name.size());
      while (!word.empty() && word.back() == ' ') word.pop_back();
      if (!word.empty()) {
        const float pw = PillWidth(word, 13);
        Pill(dl, {std::max(p0.x, (p0.x + p1.x - pw) / 2), p1.y - S(42)}, word, kGold, kInk, 13);
      }
    }
    if (tile.versions.size() > 1) {
      const float step = S(12);
      float x = (p0.x + p1.x) / 2 - step * float(tile.versions.size() - 1) / 2;
      for (size_t i = 0; i < tile.versions.size(); ++i, x += step) {
        dl->AddCircleFilled({x, p1.y - S(10)}, S(5.5f), Rgba(10, 12, 30, 210));
        dl->AddCircleFilled({x, p1.y - S(10)}, S(4),
                            i == tile.version ? kGold : Rgba(255, 255, 255, 120));
      }
    }
    if (const OwnedFigure* owned = library_.Owned(sky); owned && owned->stats) {
      const std::string lv = "Lv " + std::to_string(owned->stats->level);
      Pill(dl, {p1.x - S(4) - PillWidth(lv, 13), p0.y + S(4)}, lv, kGold, kInk, 13);
    }
    dl->PopClipRect();
    if (!focused && !chosen) dl->AddRectFilled(a, b, Rgba(8, 10, 26, 110), S(14));
    if (auto owner = TakenBy(sky)) DrawTaken(dl, a, b, *owner);
  }

  // In place of the level: a figure never played, one without a file, a guest's whose data hasn't come (or never does,
  // from an older add-on).
  static const char* NoStatsText(const OwnedFigure* owned) {
    return T(!owned ? Text::kNewFigure : owned->held ? Text::kNoProgress : Text::kGuestNoData);
  }
  // The file's name, on whichever PC it is; empty without one.
  static std::string FileName(const OwnedFigure* owned) {
    if (!owned) return {};
    return owned->guest ? owned->guest->name : PathUtf8(owned->path.filename());
  }

  // The details view, for one figure at a time (a swapper's halves with LB / RB): level, hat and
  // the other facts on the left, the upgrades as the game's upgrade screen shows them on the right,
  // with the one the cursor is on described below them.
  void DrawDetails(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    const auto figures = PreviewFigures();
    detail_icons_.clear();
    if (figures.empty()) return;
    detail_half_ = std::min(detail_half_, figures.size() - 1);
    const SkylanderInfo* sky = figures[detail_half_];
    const OwnedFigure* owned = FileOf(sky);
    const portal::FigureStats* stats = owned && owned->stats && !IsItem(sky) ? &*owned->stats : nullptr;
    // Items and sidekicks keep nothing on the figure: a smaller panel with what they do. Traps
    // (their villain) and vehicles (their mods) do, and get the usual one.
    const bool simple = HoldsNoProgress(sky);
    const auto upgrades = !simple ? UpgradesFor(*sky) : nullptr;

    const float avail_w = area1.x - area0.x - S(24), avail_h = area1.y - area0.y - S(24);
    ImVec2 a, b;
    DrawOverlayPanel(dl, area0, area1,
                     simple ? ImVec2{std::min(S(860), avail_w), std::min(S(330), avail_h)}
                            : ImVec2{std::min(S(1240), avail_w), std::min(S(800), avail_h)},
                     a, b);

    // Header: picture, name, version / element / game, the halves.
    const Element element = ElementOf(*sky);
    DrawFigurePicture(dl, {a.x + S(26), a.y + S(22)}, {a.x + S(110), a.y + S(106)}, sky, S(14));
    OutlinedLabel(dl, TitleFont(), S(34), {a.x + S(126), a.y + S(26)}, kWhite, ShownName(*sky),
                  S(2));
    std::string line = IsAdventurePack(sky) ? AdventurePackName()
                       : IsItem(sky)          ? std::string(T(Text::kItems))
                                              : BadgeLabel(portal::VersionBadge(*sky)) + "   " +
                                           std::string(ElementLabel(element));
    line += "   " + std::string(sky->game);
    DrawFigureBadge(dl, {a.x + S(140), a.y + S(88)}, S(14), *sky, element);
    Label(dl, BoldFont(), S(19), {a.x + S(162), a.y + S(77)}, kDim, line);
    // The trait (a swapper's from its bottom half) after the line, with its symbol.
    const SkylanderInfo* trait_sky = figures.empty() ? sky : figures.back();
    if (auto trait = TraitOf(trait_sky, OwnedStats(trait_sky))) {
      const float tx = a.x + S(162) + TextSize(BoldFont(), S(19), line).x + S(28);
      DrawTraitSymbol(dl, {tx, a.y + S(88)}, S(14), *trait);
      Label(dl, BoldFont(), S(19), {tx + S(20), a.y + S(77)}, kGold, trait->name);
    }
    // A trap: who it holds, at the top right (TrapTeamRecomp #17).
    if (owned && owned->trap) {
      char text[96];
      std::snprintf(text, sizeof(text), T(Text::kTrapHolds), TrapVillainText(*owned->trap).c_str());
      const char* shown = owned->trap->villain_id ? text : T(Text::kTrapEmpty);
      const float pill_h = TextSize(BoldFont(), S(17), shown).y + S(4);
      const float pill_x = b.x - S(26) - PillWidth(shown, 17);
      Pill(dl, {pill_x, a.y + S(30)}, shown,
           owned->trap->villain_id ? Rgba(120, 40, 160, 235) : Rgba(255, 255, 255, 40), kWhite, 17);
      // The villain's picture from the game, round just left of the pill (SkylandersCoreOfLight #98).
      if (owned->trap->villain_id != 0) {
        if (ImTextureID art = GameArtTexture("villain:" + std::to_string(owned->trap->villain_id))) {
          const float r = S(32);
          const ImVec2 c{pill_x - S(6) - r - S(3), a.y + S(30) + pill_h / 2};
          dl->AddCircleFilled(c, r + S(3), Rgba(120, 40, 160, 235), 64);
          dl->AddImageRounded(art, {c.x - r, c.y - r}, {c.x + r, c.y + r}, {0, 0}, {1, 1},
                              IM_COL32_WHITE, r);
        }
      }
    }
    if (figures.size() == 2) {
      float px = b.x - S(26);
      for (int i = 1; i >= 0; --i) {
        const char* text = T(i == 0 ? Text::kTop : Text::kBottom);
        const float w = PillWidth(text, 17);
        px -= w;
        Pill(dl, {px, a.y + S(30)}, text, size_t(i) == detail_half_ ? kGold : Rgba(255, 255, 255, 40),
             size_t(i) == detail_half_ ? kInk : kWhite, 17);
        px -= S(10);
      }
    }
    const float top = a.y + S(126);
    dl->AddLine({a.x + S(24), top - S(8)}, {b.x - S(24), top - S(8)}, Rgba(255, 255, 255, 30),
                S(1.5f));

    if (simple) {
      const float tx = a.x + S(28), tw = b.x - a.x - S(56);
      float ty = top + S(10);
      const char* info = T(IsAdventurePack(sky) ? Text::kAdventurePackInfo
                           : IsItem(sky)          ? Text::kItemInfo
                                                  : Text::kSidekickInfo);
      Label(dl, BoldFont(), S(20), {tx, ty}, kWhite, info, tw);
      ty += TextSize(BoldFont(), S(20), info, tw).y + S(14);
      if (const auto seconds = IsItem(sky) ? ItemDurationFor(*sky) : std::nullopt) {
        char text[64];
        std::snprintf(text, sizeof(text), T(Text::kItemDuration), *seconds);
        Label(dl, BoldFont(), S(20), {tx, ty}, kGold, text, tw);
      }
      if (owned) {
        Label(dl, BoldFont(), S(15), {tx, b.y - S(36)}, Rgba(160, 170, 205),
              std::string(T(Text::kFile)) + texts::Colon() + FileName(owned), tw);
      }
      return;
    }

    // Left column.
    const float left_w = S(380);
    float y = top + S(6);
    const float lx = a.x + S(28);
    if (stats) {
      y = DrawLevelBar(dl, {lx, y}, left_w - S(20), *stats, 0.95f);
      if (stats->hat && HatKnown(stats->hat)) y = DrawHat(dl, {lx, y}, left_w - S(20), stats->hat, false);
      for (const std::string& text : StatsLines(*stats)) {
        Label(dl, BoldFont(), S(17), {lx, y}, kDim, text, left_w - S(20));
        y += TextSize(BoldFont(), S(17), text, left_w - S(20)).y + S(8);
      }
    } else if (!IsItem(sky) && !IsCompanion(sky)) {
      Label(dl, BoldFont(), S(19), {lx, y}, kDim, NoStatsText(owned),
            left_w - S(20));
      y += S(80);
    }
    if (!FileName(owned).empty()) {
      Label(dl, BoldFont(), S(15), {lx, b.y - S(36)}, Rgba(160, 170, 205),
            std::string(T(Text::kFile)) + texts::Colon() + FileName(owned), left_w - S(10));
    }

    // Right column: the upgrade tree.
    const float rx = a.x + left_w + S(30), rw = b.x - S(28) - rx;
    dl->AddLine({rx - S(16), top}, {rx - S(16), b.y - S(24)}, Rgba(255, 255, 255, 26), S(1.5f));
    if (!upgrades) return;
    const float icon = S(62), gap = S(12);
    float ry = top + S(4);
    int path_index = 0;
    auto add_icon = [&](const FigureUpgradePath& path, int pi, const FigureUpgrade& u, ImVec2 at) {
      const bool owned_upgrade = stats ? UpgradeOwned(*stats, path, pi, u) : u.bit < 0;
      const bool focused = detail_icons_.size() == detail_focus_;
      DrawUpgradeIcon(dl, at, icon, u, owned_upgrade, focused);
      if (!owned_upgrade && u.cost) {
        // The price with a small coin before it, centred under the icon.
        const std::string cost = std::to_string(u.cost);
        const ImVec2 cs = TextSize(BoldFont(), S(14), cost);
        const float r = S(6), w = 2 * r + S(3) + cs.x;
        const float x0 = at.x + (icon - w) / 2;
        DrawGoldCoin(dl, {x0 + r, at.y + icon + S(2) + cs.y / 2}, r);
        Label(dl, BoldFont(), S(14), {x0 + 2 * r + S(3), at.y + icon + S(2)},
              Rgba(250, 205, 70), cost);
      }
      detail_icons_.push_back({&u, owned_upgrade, {at.x, at.y}, {at.x + icon, at.y + icon}});
    };
    // The starting attacks with the soul gem and Wow Pow beside them, the basic upgrades, the two
    // paths side by side.
    std::vector<std::pair<const FigureUpgradePath*, int>> paths, extras;
    const FigureUpgradePath* start = nullptr;
    const FigureUpgradePath* basic = nullptr;
    for (const FigureUpgradePath& path : upgrades->paths) {
      switch (path.kind) {
        case FigureUpgradePath::Kind::kStart: start = &path; break;
        case FigureUpgradePath::Kind::kBasic: basic = &path; break;
        case FigureUpgradePath::Kind::kPath: paths.emplace_back(&path, path_index++); break;
        default: extras.emplace_back(&path, 0); break;
      }
    }
    auto row = [&](const FigureUpgradePath& path, const std::string& title, float x, float width) {
      Label(dl, BoldFont(), S(17), {x, ry}, kGold, title, width);
      float ix = x;
      for (const FigureUpgrade& u : path.upgrades) {
        add_icon(path, 0, u, {ix, ry + S(24)});
        ix += icon + gap;
      }
      return ix;
    };
    if (start || !extras.empty()) {
      float x = rx;
      if (start) x = std::max(row(*start, T(Text::kStartingAttacks), x, S(300)), x + S(220)) + S(24);
      for (const auto& [path, pi] : extras) {
        x = std::max(row(*path, path->name, x, S(240)), x + S(200)) + S(24);
      }
      ry += S(24) + icon + S(22);
    }
    if (basic) {
      row(*basic, basic->name, rx, rw);
      ry += S(24) + icon + S(22);
    }
    if (!paths.empty()) {
      const float col_w = (rw - S(16)) / float(paths.size());
      const int chosen = stats ? portal::UpgradePath(*stats) : 0;
      for (size_t i = 0; i < paths.size(); ++i) {
        const auto& [path, pi] = paths[i];
        const float x0 = rx + i * (col_w + S(16));
        const bool is_chosen = chosen == pi + 1;
        const ImVec2 box0{x0 - S(8), ry - S(6)}, box1{x0 + col_w - S(4), ry + S(28) + icon + S(24)};
        dl->AddRectFilled(box0, box1, is_chosen ? Rgba(244, 196, 84, 38) : Rgba(255, 255, 255, 10),
                          S(12));
        if (is_chosen) dl->AddRect(box0, box1, Rgba(244, 196, 84, 170), S(12), 0, S(2));
        Label(dl, BoldFont(), S(17), {x0, ry}, is_chosen || chosen == 0 ? kGold : kDim, path->name,
              col_w - S(16));
        float x = x0;
        for (const FigureUpgrade& u : path->upgrades) {
          add_icon(*path, pi, u, {x, ry + S(28)});
          x += icon + gap;
        }
      }
      ry += S(28) + icon + S(32);
    }
    // The upgrade under the cursor.
    if (detail_icons_.empty()) return;
    detail_focus_ = std::min(detail_focus_, detail_icons_.size() - 1);
    const DetailIcon& focus = detail_icons_[detail_focus_];
    const float box_top = std::max(ry, b.y - S(140));
    dl->AddRectFilled({rx - S(6), box_top}, {b.x - S(24), b.y - S(22)}, Rgba(8, 10, 30, 170), S(12));
    Label(dl, BoldFont(), S(21), {rx + S(8), box_top + S(10)}, kWhite, focus.upgrade->name);
    char status[96];
    if (focus.owned) {
      std::snprintf(status, sizeof(status), "%s", focus.upgrade->bit < 0 ? "" : T(Text::kBought));
    } else {
      std::snprintf(status, sizeof(status), T(Text::kPrice), unsigned(focus.upgrade->cost));
    }
    const ImVec2 st = TextSize(BoldFont(), S(17), status);
    Label(dl, BoldFont(), S(17), {b.x - S(40) - st.x, box_top + S(13)},
          focus.owned ? Rgba(120, 220, 130) : Rgba(250, 205, 70), status);
    Label(dl, BoldFont(), S(17), {rx + S(8), box_top + S(42)}, kDim, focus.upgrade->description,
          b.x - S(48) - rx);
  }

  // The details in the new look: a page of its own beside the portal, which already has the picture, the name, the level
  // and the gold. The upgrades large, in the game's order, and the chosen one's name, price and words under them.
  void DrawDetailsPage(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    const auto figures = PreviewFigures();
    detail_icons_.clear();
    if (figures.empty()) return;
    detail_half_ = std::min(detail_half_, figures.size() - 1);
    const SkylanderInfo* sky = figures[detail_half_];
    const OwnedFigure* owned = FileOf(sky);
    const portal::FigureStats* stats = owned && owned->stats && !IsItem(sky) ? &*owned->stats : nullptr;
    const float width = b.x - a.x;
    float y = a.y;
    // A swapper: which half.
    if (figures.size() == 2) {
      const std::vector<std::string> halves{T(Text::kTop), T(Text::kBottom)};
      size_t first = 0;
      float end = 0;
      const int t = DrawPlainTabs(dl, {a.x, y - S(10)}, b.x, S(27), halves, detail_half_, first, true, &end);
      if (t >= 0) detail_half_ = size_t(t), detail_focus_ = 0;
      if (!stats) {
        Label(dl, BoldFont(), S(21), {end + S(40), y - S(4)}, kDim, NoStatsText(owned));
      }
      y += S(52);
    }
    const float foot = b.y - S(34);
    if (!FileName(owned).empty()) {
      Label(dl, BoldFont(), S(17), {a.x, b.y - S(22)}, Rgba(130, 142, 185),
            std::string(T(Text::kFile)) + texts::Colon() + FileName(owned), width);
    }
    const auto paragraph = [&](float size, ImU32 colour, const std::string& text) {
      Label(dl, BoldFont(), size, {a.x, y}, colour, text, width * 0.92f);
      y += TextSize(BoldFont(), size, text, width * 0.92f).y + S(18);
    };
    if (HoldsNoProgress(sky)) {
      paragraph(S(27), kWhite, T(IsAdventurePack(sky) ? Text::kAdventurePackInfo
                                 : IsItem(sky)          ? Text::kItemInfo
                                                        : Text::kSidekickInfo));
      if (const auto seconds = IsItem(sky) ? ItemDurationFor(*sky) : std::nullopt) {
        char text[64];
        std::snprintf(text, sizeof(text), T(Text::kItemDuration), *seconds);
        paragraph(S(27), kGold, text);
      }
      return;
    }
    // A trap: who it holds (TrapTeamRecomp #17), as large as the Skylander's upgrades.
    if (owned && owned->trap) {
      const float r = S(74);
      const ImVec2 c{a.x + r + S(6), y + r + S(6)};
      dl->AddCircleFilled(c, r + S(5), owned->trap->villain_id ? Rgba(120, 40, 160) : Rgba(255, 255, 255, 40), 64);
      dl->AddCircleFilled(c, r, Rgba(16, 20, 52), 64);
      if (owned->trap->villain_id) {
        if (ImTextureID art = GameArtTexture("villain:" + std::to_string(owned->trap->villain_id))) {
          dl->AddImageRounded(art, {c.x - r, c.y - r}, {c.x + r, c.y + r}, {0, 0}, {1, 1}, IM_COL32_WHITE, r);
        }
      }
      char text[96];
      std::snprintf(text, sizeof(text), T(Text::kTrapHolds), TrapVillainText(*owned->trap).c_str());
      OutlinedLabel(dl, BoldFont(), S(30), {c.x + r + S(34), CapCentredY(c.y, S(30))}, kWhite,
                    owned->trap->villain_id ? text : T(Text::kTrapEmpty), S(1.5f));
      y += 2 * r + S(44);
    }
    if (!stats && !IsCompanion(sky) && figures.size() < 2) paragraph(S(24), kDim, NoStatsText(owned));
    const auto upgrades = UpgradesFor(*sky);
    if (!upgrades) {
      if (stats && !IsCompanion(sky)) {
        for (const std::string& fact : StatsLines(*stats)) paragraph(S(27), kWhite, fact);
      }
      return;
    }

    // The rows: the starting attacks with the soul gem and the Wow Pow beside them, the basic upgrades, the two paths.
    struct Group {
      const FigureUpgradePath* path;
      std::string title;
      int index;  // a path's number, 0 for the others
    };
    std::vector<Group> row1, row2, row3;
    int paths = 0;
    // Swap Force's English texts call the basic upgrades "BasicUpgrades" or "Basic" and some Soul Gems "SoulGem": our own words then.
    for (const FigureUpgradePath& path : upgrades->paths) {
      switch (path.kind) {
        case FigureUpgradePath::Kind::kStart: row1.insert(row1.begin(), {&path, T(Text::kStartingAttacks), 0}); break;
        case FigureUpgradePath::Kind::kBasic:
          row2.push_back({&path, T(Text::kBasicUpgrades), 0});
          break;
        case FigureUpgradePath::Kind::kSoulGem:
          row1.push_back({&path, path.name.empty() || path.name == "SoulGem" ? T(Text::kSoulGemUpgrade) : path.name, 0});
          break;
        case FigureUpgradePath::Kind::kPath: row3.push_back({&path, path.name, ++paths}); break;
        case FigureUpgradePath::Kind::kWowPow: row1.push_back({&path, "Wow Pow", 0}); break;
        default: row1.push_back({&path, path.name, 0}); break;
      }
    }
    const std::vector<Group>* const all[] = {&row1, &row2, &row3};
    // As large as the widest row and the height allow; the words under them keep their room.
    const float gap = S(18), between = S(56), words = S(178), head = S(40), price = S(30);
    float rows = 0, icon = S(112);
    for (const auto* row : all) {
      if (row->empty()) continue;
      ++rows;
      size_t icons = 0;
      for (const Group& group : *row) icons += group.path->upgrades.size();
      const float fixed = gap * float(icons - std::min(icons, row->size())) + between * float(row->size() - 1);
      icon = std::min(icon, (width - S(12) - fixed) / float(std::max<size_t>(1, icons)));
    }
    if (rows > 0) icon = std::min(icon, (foot - words - y) / rows - head - price - S(16));
    icon = std::max(icon, S(48));
    const int chosen = stats ? portal::UpgradePath(*stats) : 0;
    for (const auto* row : all) {
      if (row->empty()) continue;
      float x = a.x + S(6);
      for (const Group& group : *row) {
        // The path not taken steps back.
        const bool other = group.index && chosen && chosen != group.index;
        const size_t count = group.path->upgrades.size();
        const float span = float(count) * icon + float(count ? count - 1 : 0) * gap;
        const float title = std::min(S(25), S(25) * (span + between * 0.7f) /
                                                std::max(1.0f, TextSize(BoldFont(), S(25), group.title).x));
        OutlinedLabel(dl, BoldFont(), title, {x, y}, other ? kDim : kGold, group.title, S(1.5f));
        for (const FigureUpgrade& u : group.path->upgrades) {
          const bool bought = stats ? UpgradeOwned(*stats, *group.path, std::max(0, group.index - 1), u) : u.bit < 0;
          const ImVec2 at{x, y + head};
          DrawUpgradeIcon(dl, at, icon, u, bought, detail_icons_.size() == detail_focus_);
          if (!bought && u.cost) {
            const std::string cost = std::to_string(u.cost);
            const ImVec2 cs = TextSize(BoldFont(), S(18), cost);
            const float r = S(8), px = at.x + (icon - 2 * r - S(4) - cs.x) / 2;
            DrawGoldCoin(dl, {px + r, at.y + icon + S(6) + cs.y / 2}, r);
            Label(dl, BoldFont(), S(18), {px + 2 * r + S(4), at.y + icon + S(6)}, kDim, cost);
          }
          detail_icons_.push_back({&u, bought, at, {at.x + icon, at.y + icon}});
          x += icon + gap;
        }
        x += between - gap;
      }
      y += head + icon + price + S(16);
    }
    if (detail_icons_.empty()) return;
    detail_focus_ = std::min(detail_focus_, detail_icons_.size() - 1);
    const DetailIcon& focus = detail_icons_[detail_focus_];
    y = std::max(y, foot - words) + S(10);
    dl->AddLine({a.x + S(6), y}, {b.x, y}, Rgba(150, 190, 255, 60), S(2));
    y += S(18);
    OutlinedLabel(dl, BoldFont(), S(30), {a.x + S(6), y}, kWhite, focus.upgrade->name, S(1.5f));
    char status[96];
    if (focus.owned) {
      std::snprintf(status, sizeof(status), "%s", focus.upgrade->bit < 0 ? "" : T(Text::kBought));
    } else {
      std::snprintf(status, sizeof(status), T(Text::kPrice), unsigned(focus.upgrade->cost));
    }
    const ImVec2 st = TextSize(BoldFont(), S(24), status);
    Label(dl, BoldFont(), S(24), {b.x - st.x, y + S(4)}, focus.owned ? Rgba(120, 220, 130) : kGold, status);
    y += S(46);
    Label(dl, BoldFont(), S(23), {a.x + S(6), y}, Rgba(200, 210, 240), focus.upgrade->description, width - S(12));
  }

  // Details view: the cursor moves to the nearest icon in that direction.
  void MoveDetailFocus(int dx, int dy) {
    if (detail_icons_.empty()) return;
    const DetailIcon& from = detail_icons_[std::min(detail_focus_, detail_icons_.size() - 1)];
    const ImVec2 c{(from.a.x + from.b.x) / 2, (from.a.y + from.b.y) / 2};
    size_t best = detail_focus_;
    float best_score = FLT_MAX;
    for (size_t i = 0; i < detail_icons_.size(); ++i) {
      const DetailIcon& to = detail_icons_[i];
      const ImVec2 t{(to.a.x + to.b.x) / 2, (to.a.y + to.b.y) / 2};
      const float ddx = t.x - c.x, ddy = t.y - c.y;
      if (dx && (ddx * dx <= S(4) || std::abs(ddy) > S(40))) continue;
      if (dy && ddy * dy <= S(4)) continue;
      const float score = dx ? std::abs(ddx) + std::abs(ddy) * 4 : std::abs(ddy) + std::abs(ddx) * 0.6f;
      if (score < best_score) {
        best_score = score;
        best = i;
      }
    }
    detail_focus_ = best;
  }

  // --- details view: the figure file's backups ---
  //
  // Y in the details view lists the backups of the file shown (the copies portal_rex.cpp keeps
  // before the game first saves over a figure file in a run and every 30 minutes, figure_file.h),
  // newest first with the level and gold each holds. A asks ("No" chosen) and puts the chosen one
  // back; the file as it was becomes a backup itself, so a restore can be undone the same way. Only
  // while the figure is off the portal: the game would save its own data over it.

  struct BackupEntry {
    enum class Kind { kCopy, kShareAgain, kForAll };  // the other two: rows for Shared progress, the figure as it is
    Kind kind = Kind::kCopy;
    std::filesystem::path path;
    std::string when;            // its date and time as the menu writes them
    std::optional<portal::FigureStats> stats;
  };

  // The figure file the details view shows, if it can have backups: nullptr for a figure without a
  // file, an item, a sidekick.
  const OwnedFigure* DetailFile() const {
    if (library_.FromGuest()) return nullptr;  // on the guest's PC
    const std::vector<const SkylanderInfo*> figures = PreviewFigures();
    if (figures.empty()) return nullptr;
    const SkylanderInfo* sky = figures[std::min(detail_half_, figures.size() - 1)];
    return HoldsNoProgress(sky) ? nullptr : library_.Owned(sky);
  }

  void OpenBackups() {
    const OwnedFigure* owned = DetailFile();
    if (!owned) return;
    backups_file_ = owned->path;
    backups_sky_ = owned->sky;
    LoadBackups();
    backup_ = backup_scroll_ = 0;
    followed_backup_ = SIZE_MAX;  // follow the choice again
    backup_ask_ = false;
    backups_open_ = true;
  }

  void LoadBackups() {
    backups_.clear();
    std::vector<std::filesystem::path> files = portal::ListFigureBackups(portal::FigureBackupDir(backups_file_, FiguresDir()));
    // And those from before Shared progress changed the figure; the first of them is kept for good.
    const portal::SharedCopies shared = portal::ListSharedCopies(backups_file_, FiguresDir());
    files.insert(files.end(), shared.changes.begin(), shared.changes.end());
    if (!shared.first.empty()) files.push_back(shared.first);
    std::ranges::stable_sort(files, [](const auto& a, const auto& b) { return portal::OlderFigureBackup(b, a); });
    if (FigureLeftOut(backups_file_)) backups_.push_back({BackupEntry::Kind::kShareAgain, {}, T(Text::kShareAgain), {}});
    if (FigureCanLead(backups_file_)) {
      BackupEntry entry{BackupEntry::Kind::kForAll, {}, T(Text::kForAll), {}};
      if (const auto data = portal::LoadFigureFile(backups_file_)) entry.stats = portal::ParseFigureStats(*data);
      backups_.push_back(std::move(entry));
    }
    for (const auto& path : files) {
      BackupEntry entry;
      entry.path = path;
      entry.when = BackupTime(path);
      if (path == shared.first) entry.when += std::string(" ") + T(Text::kBeforeSharing);
      if (const auto data = portal::LoadFigureFile(path)) entry.stats = portal::ParseFigureStats(*data);
      backups_.push_back(std::move(entry));
    }
    backup_ = backups_.empty() ? 0 : std::min(backup_, backups_.size() - 1);
  }

  void HandleBackups(const Actions& a) {
    if (backup_ask_) {
      if (a.up || a.down) backup_ask_choice_ = 1 - backup_ask_choice_;
      if (a.back) {
        backup_ask_ = false;
      } else if (a.accept) {
        ChooseRestore(backup_ask_choice_);
      }
      return;
    }
    if (a.back || a.take_off) {
      backups_open_ = false;
      return;
    }
    if (backups_.empty()) return;
    if (a.up) backup_ = (backup_ + backups_.size() - 1) % backups_.size();
    if (a.down) backup_ = (backup_ + 1) % backups_.size();
    if (a.accept) AskRestore();
  }

  // A on a backup: the question, unless the figure is on the portal now.
  void AskRestore() {
    if (backup_ >= backups_.size()) return;
    if (backups_[backup_].kind == BackupEntry::Kind::kShareAgain) {
      if (!TakeFigureBack(backups_file_)) {
        ShowToast(T(Text::kShareNotWritten), 5.0f);
        return;
      }
      REXLOG_INFO("Portal menu: a restored figure is back in Shared progress");
      ShowToast(T(Text::kSharesAgain));
      library_.Rescan();
      backups_open_ = false;
      return;
    }
    if (FileOnPortal(backups_file_)) {
      ShowOnPortalToast();
      return;
    }
    backup_ask_ = true;
    backup_ask_choice_ = 1;  // "No" first: A twice by mistake doesn't restore
  }

  void ShowOnPortalToast() {
    char text[256];
    std::snprintf(text, sizeof(text), T(Text::kRestoreOnPortal),
                  backups_sky_ ? ShownName(*backups_sky_).c_str() : "?");
    ShowToast(text);
  }

  // The question's answer: 0 yes, 1 no.
  void ChooseRestore(int choice) {
    backup_ask_ = false;
    if (choice != 0 || backup_ >= backups_.size()) return;
    const BackupEntry entry = backups_[backup_];
    // Asked again: the figure may have gone on meanwhile (the developer tools).
    if (FileOnPortal(backups_file_)) {
      ShowOnPortalToast();
      return;
    }
    if (entry.kind == BackupEntry::Kind::kForAll) {
      if (!LeadSharedProgress(backups_file_)) {
        ShowToast(T(Text::kShareNotWritten), 5.0f);
        return;
      }
      REXLOG_INFO("Portal menu: one figure's progress is the shared one for all its versions now");
      ShowToast(T(Text::kForAllDone), 5.0f);
      library_.Rescan();
      backups_open_ = false;
      return;
    }
    if (!portal::RestoreFigureBackup(entry.path, backups_file_,
                                     portal::FigureBackupDir(backups_file_, FiguresDir()))) {
      REXLOG_WARN("Portal menu: could not restore a figure backup");
      ShowToast(T(Text::kRestoreFailed));
      LoadBackups();
      return;
    }
    REXLOG_INFO("Portal menu: player {} restored {} from its backup of {}", player_ + 1,
                backups_sky_ ? std::string(backups_sky_->name) : std::string("a figure"),
                PathUtf8(entry.path.stem()));
    const RestoredFigure restored = KeepRestoredFigure(backups_file_);
    // The details view shows what the file holds now.
    library_.Reload(backups_file_);
    backups_open_ = false;
    char text[256];
    std::snprintf(text, sizeof(text),
                  T(restored == RestoredFigure::kKeepsItsOwn       ? Text::kRestoredOwn
                    : restored == RestoredFigure::kWouldKeepItsOwn ? Text::kRestoredOwnLater
                    : restored == RestoredFigure::kNotKept         ? Text::kRestoredNotKept
                                                                   : Text::kRestored),
                  entry.when.c_str());
    ShowToast(text, restored == RestoredFigure::kNotShared ? 2.4f : 6.0f);
  }

  // One backup as a line: its date and time at the left, the level and gold it holds at the right.
  void DrawBackupLine(ImDrawList* dl, ImVec2 r0, ImVec2 r1, const BackupEntry& entry) {
    const float cy = (r0.y + r1.y) / 2;
    Label(dl, BoldFont(), S(23), {r0.x + S(20), CapCentredY(cy, S(23))}, entry.kind == BackupEntry::Kind::kCopy ? kWhite : kGold, entry.when);
    if (entry.kind == BackupEntry::Kind::kShareAgain) return;
    float x = r1.x - S(20);
    if (!entry.stats) {
      const char* text = T(Text::kNoProgressShort);
      x -= TextSize(BoldFont(), S(19), text).x;
      Label(dl, BoldFont(), S(19), {x, CapCentredY(cy, S(19))}, kDim, text);
      return;
    }
    // The gold with the game's coin before it, as on the level bar.
    const std::string gold = std::to_string(entry.stats->gold);
    x -= TextSize(BoldFont(), S(20), gold).x;
    Label(dl, BoldFont(), S(20), {x, CapCentredY(cy, S(20))}, kWhite, gold);
    const float coin = S(10);
    DrawGoldCoin(dl, {x - S(6) - coin, cy}, coin);
    x -= S(6) + 2 * coin + S(22);
    char level[32];
    std::snprintf(level, sizeof(level), German() ? "Stufe %u" : texts::T("Level %u"), unsigned(entry.stats->level));
    x -= TextSize(BoldFont(), S(20), level).x;
    Label(dl, BoldFont(), S(20), {x, CapCentredY(cy, S(20))}, kGold, level);
  }

  // The backups of the details view's figure file over the details view, newest first.
  void DrawBackups(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    const float row_h = S(62);
    const size_t fits = std::max<size_t>(1, size_t((area1.y - area0.y - S(120)) / (row_h + S(8))));
    const size_t visible = std::min({backups_.size(), fits, size_t(7)});
    const float w = std::min(S(720), area1.x - area0.x - S(24));
    const float tw = w - S(56);
    const float h = backups_.empty() ? S(114) + TextSize(BoldFont(), S(20), T(Text::kNoBackups), tw).y
                                     : S(96) + visible * (row_h + S(8));
    ImVec2 a, b;
    DrawOverlayPanel(dl, area0, area1, {w, h}, a, b);
    Label(dl, BoldFont(), S(28), {a.x + S(28), a.y + S(22)}, kGold, T(Text::kBackups));
    // The figure's name at the right of the title.
    if (backups_sky_) {
      const std::string name = ShownName(*backups_sky_);
      const ImVec2 ns = TextSize(BoldFont(), S(20), name);
      Label(dl, BoldFont(), S(20), {b.x - S(28) - ns.x, a.y + S(29)}, kDim, name);
    }
    if (backups_.empty()) {
      Label(dl, BoldFont(), S(20), {a.x + S(28), a.y + S(84)}, kDim, T(Text::kNoBackups), tw);
      return;
    }
    ScrollList(backup_scroll_, followed_backup_, wheel_, backup_, visible, backups_.size(), !backup_ask_);
    for (size_t i = backup_scroll_; i < backups_.size() && i < backup_scroll_ + visible; ++i) {
      const ImVec2 r0{a.x + S(24), a.y + S(78) + (i - backup_scroll_) * (row_h + S(8))};
      const ImVec2 r1{b.x - S(24), r0.y + row_h};
      const bool active = i == backup_;
      if (!backup_ask_) {
        if (MouseSelects(r0, r1)) backup_ = i;
        if (ImGui::IsMouseHoveringRect(r0, r1) && ImGui::IsMouseClicked(0)) {
          backup_ = i;
          AskRestore();
          return;
        }
      }
      DrawListRow(dl, r0, r1, active);
      DrawBackupLine(dl, r0, r1, backups_[i]);
    }
    if (backup_ask_) DrawRestoreAsk(dl, area0, area1);
  }

  // The question before a backup goes back: the backup, what happens, "Yes" / "No".
  void DrawRestoreAsk(ImDrawList* dl, ImVec2 area0, ImVec2 area1) {
    const BackupEntry& entry = backups_[std::min(backup_, backups_.size() - 1)];
    const float w = std::min(S(760), area1.x - area0.x - S(40));
    const float tw = w - S(72);
    const bool for_all = entry.kind == BackupEntry::Kind::kForAll;
    const char* info = T(for_all ? Text::kForAllInfo : Text::kRestoreInfo);
    const float info_h = TextSize(BoldFont(), S(20), info, tw).y;
    ImVec2 a, b;
    // The list behind it goes dark: the question is what counts now.
    if (NewLook()) dl->AddRectFilled({0, 0}, ImGui::GetIO().DisplaySize, Rgba(5, 9, 26, 165));
    DrawOverlayPanel(dl, area0, area1, {w, S(316) + info_h}, a, b);
    OutlinedLabel(dl, TitleFont(), S(32), {a.x + S(36), a.y + S(26)}, kGold, T(for_all ? Text::kForAllAsk : Text::kRestoreAsk), S(2));
    const ImVec2 l0{a.x + S(36), a.y + S(80)}, l1{b.x - S(36), a.y + S(132)};
    dl->AddRectFilled(l0, l1, Rgba(8, 10, 30, 170), S(12));
    DrawBackupLine(dl, l0, l1, entry);
    Label(dl, BoldFont(), S(20), {a.x + S(36), l1.y + S(14)}, kDim, info, tw);
    if (const int picked = DrawYesNo(dl, a.x + S(36), b.x - S(36), l1.y + S(34) + info_h, backup_ask_choice_); picked >= 0) {
      ChooseRestore(picked);
    }
  }

  // "Yes" and "No" below each other, `choice` (0 yes, 1 no) marked; the mouse moves it. The one clicked, or -1.
  int DrawYesNo(ImDrawList* dl, float x0, float x1, float y, int& choice) {
    const char* options[] = {T(Text::kYes), T(Text::kNo)};
    return DrawAnswers(dl, x0, x1, y, options, choice);
  }

  // The same for any answers.
  int DrawAnswers(ImDrawList* dl, float x0, float x1, float y, std::span<const char* const> options, int& choice) {
    for (int i = 0; i < int(options.size()); ++i) {
      const ImVec2 r0{x0, y}, r1{x1, y + S(56)};
      if (MouseSelects(r0, r1)) choice = i;
      if (ImGui::IsMouseHoveringRect(r0, r1) && ImGui::IsMouseClicked(0)) return i;
      const bool active = i == choice;
      DrawListRow(dl, r0, r1, active);
      Label(dl, BoldFont(), S(23), {r0.x + S(22), CapCentredY((r0.y + r1.y) / 2, S(23))},
            active ? kGold : kWhite, options[i]);
      y += S(66);
    }
    return -1;
  }

  std::function<void()> on_done_;
  DeviceId device_;
  uint32_t user_;
  // The player's number for the header, its colour and the log lines (PlayerIndexOfUser): Spyro's Adventure's player 3
  // plays on guest user 3 and player 4 on 2, so player_ + 1 named them "Player 4" and "Player 3" (code review 2026-12-09).
  // user_ stays the key for the input, the recent figures and the game.
  uint32_t player_;
  bool keyboard_;
  bool auto_opened_;
  bool quick_ = false;  // a quick swap: never shown
  const Clock::time_point opened_at_ = Clock::now();
  bool own_input_only_ = false;  // and it holds back this player's controllers alone (SetUserHidden)
  std::optional<Element> companion_request_;  // the game asked for a companion when it opened
  bool stays_on_ = false;  // the player's Skylander wasn't lifted on open (a companion request, KeepSkylanderOn...)
  bool paused_game_ = false;    // the menu stopped the game on open (PauseGameWhileMenuOpen)
  bool still_picture_ = false;  // and it did so by holding its frames, not with Start (portal_menu_still_picture)
  bool choosing_companion_ = false;           // the version list is a companion's
  bool keyboard_controls_ = false;
  MenuGuard guard_;
  bool software_ = false;
  bool asks_ = false;  // AsksForToys: A asks for the host's toy
  bool revealed_ = true;
  std::optional<Clock::time_point> reveal_at_;  // RevealSoon
  Clock::time_point reveal_time_ = Clock::now();
  int frames_this_second_ = 0;  // the debug log's frames per second (OnDraw)
  Clock::time_point second_start_ = Clock::now();
  bool leave_ = false;
  bool leave_lifted_ = false;                      // the Skylander came off with "Leave the game", not when the menu opened
  std::optional<Clock::time_point> leave_asked_;  // the game's portal screen for this player since then
  size_t option_ = 0;
  size_t option_scroll_ = 0;
  size_t followed_option_ = SIZE_MAX;  // ScrollList's, for the options
  bool new_run_ask_ = false;    // the options view asks before a new run
  int new_run_ask_choice_ = 1;  // 0 yes, 1 no
  // State::kOlderHint: what goes on after it, the card's version to keep then (ConfirmChoice), and where B goes back to.
  std::vector<std::filesystem::path> older_paths_;
  std::vector<const SkylanderInfo*> older_figures_;
  std::pair<std::string, std::string> older_version_;
  State older_from_ = State::kBrowsing;
  int older_choice_ = 1;
  int older_frame_ = -1;  // the frame in which it opened
  bool game_mode_page_ = false;  // the options view shows the page "Game mode"
  std::optional<run_way_text::PageRow> mode_group_;  // the group open on it
  enum class CodePanel { kNone, kShow, kAsk };       // over it: the run's code, or a pasted one's rules
  CodePanel code_panel_ = CodePanel::kNone;
  int code_choice_ = 0;  // copy / paste, or yes / no
  std::string code_;     // this mode's own
  uint32_t code_luck_ = 0;  // the run's luck in it
  const run_way_text::Line* code_note_ = nullptr;  // under it: copied, or what is wrong with the one on the clipboard
  portal::run::RunCode pasted_;
  uint32_t setup_seed_ = 0;  // the luck of the new run being prepared: a pasted code's, 0: the run draws its own
  bool run_offer_shown_ = false;  // looked once for a choice after a level
  bool run_shop_page_ = false;    // State::kRun: the shop, else the choice
  size_t run_focus_ = 0;
  run::Choices run_choices_;
  std::vector<std::string> run_packs_;  // State::kRun: a Nuzlocke run's packs to open
  std::string run_opened_;              // who came out of the pack, until the player goes on
  Clock::time_point run_opened_at_{};
  bool first_frame_ = true;
  bool waiting_for_release_ = true;
  std::optional<ImVec2> mouse_start_;
  bool mouse_moved_ = false;
  State state_ = State::kBrowsing;
  State previous_state_ = State::kBrowsing;
  Library library_;
  std::vector<LiftedFigure> lifted_;
  std::optional<LiftWait> save_wait_;  // TakeOff: the game writes the Skylander's progress before it goes off
  bool plays_on_ = false;              // the player has their controller back while that takes
  SwapperHalf beside_ = SwapperHalf::kNone;  // the real toy's half: the other one of the menu's stays on (RealFigurePlaced)
  bool toy_came_ = false;
  // By character, what this player has on the portal while the menu is open (the cards' pills).
  std::unordered_set<std::string> mine_on_, mine_real_;
  Library other_library_;              // a co-op guest's menu: the one of the two that isn't on the screen (library_)
  bool two_libraries_ = false;         // the guest's own figures and the host's
  int32_t guest_on_ = -1;              // the guest's own figure on the portal, by its place in their list
  Clock::time_point guest_read_{};     // RefreshGuestFigures
  bool guest_named_ = false;           // a crystal's name came: the cards are to be made again
  int guest_slot_ = -1;                // the co-op guest slot whose pad opened the menu (-1: not a guest's)
  std::optional<portal::NetworkGuestFigure> guest_pick_;  // picked: asked for at the end of the wait
  bool wants_back_ = false;  // WantBack: the message instead of the figures
  std::string wanted_name_;
  std::vector<std::pair<std::filesystem::path, uint32_t>> taken_;  // figure files other players have on, and who
  std::vector<std::pair<const SkylanderInfo*, uint32_t>> taken_versions_;  // the Skylanders they have on, and who
  const SkylanderInfo* current_item_ = nullptr;
  Clock::time_point lift_time_ = Clock::now();
  std::vector<std::filesystem::path> pending_paths_;
  bool restore_ = false;
  bool item_change_ = false;
  bool held_extra_ = false;  // an item or sidekick chosen while the game waits for a Skylander (HoldExtra)
  std::optional<std::filesystem::path> item_path_;
  const SkylanderInfo* current_sidekick_ = nullptr;  // the sidekick on the portal
  // Recent's first cards: the item and the sidekick on the portal (character indices, FindExtras).
  std::vector<size_t> extras_;
  // Details view: the half shown, the icons drawn last frame and the one under the cursor.
  struct DetailIcon {
    const FigureUpgrade* upgrade = nullptr;
    bool owned = false;
    ImVec2 a, b;
  };
  size_t detail_half_ = 0;
  int choices_frame_ = -1;  // the frame in which the list of versions opened
  size_t detail_focus_ = 0;
  std::vector<DetailIcon> detail_icons_;
  // Details view: the backups of the file shown (Y), the one chosen, and the question before one
  // goes back.
  bool backups_open_ = false;
  std::filesystem::path backups_file_;
  const SkylanderInfo* backups_sky_ = nullptr;
  std::vector<BackupEntry> backups_;
  size_t backup_ = 0;
  size_t backup_scroll_ = 0;
  size_t followed_backup_ = SIZE_MAX;  // ScrollList's, for the backups
  bool backup_ask_ = false;
  int backup_ask_choice_ = 1;  // 0 yes, 1 no
  bool sidekick_change_ = false;
  std::optional<std::filesystem::path> sidekick_path_;
  size_t tab_ = 0;
  Kind kind_ = Kind::kSkylanders;  // the one picked with LB / RB: the next game opens on it too
  size_t kind_first_ = 0;
  size_t tab_first_ = 0;  // the first tab shown while the row scrolls (DrawTabRow)
  size_t element_ = 0;  // row of the current tab
  size_t selected_ = 0;
  size_t scroll_row_ = 0;
  size_t followed_row_ = SIZE_MAX;  // ScrollList's, for the cards
  size_t followed_card_ = SIZE_MAX;
  size_t columns_ = 1;
  size_t row_first_ = 0;                  // the new look's named rows: the first one shown
  const SkylanderInfo* hero_ = nullptr;   // the figure in its portal, and since when
  Clock::time_point hero_time_{};
  std::vector<Choice> choices_;
  size_t choice_ = 0;
  size_t choice_scroll_ = 0;
  size_t followed_choice_ = SIZE_MAX;  // ScrollList's, for the variants
  float wheel_ = 0.0f;                 // ScrollList's: the open list's part of a notch
  BuildHalf build_[2];  // the top grid, the bottom grid
  int build_focus_ = 0;
  std::optional<RecentEntry> build_keep_;  // the recent entry the builder changes
  std::unordered_map<uint64_t, PadReader> pad_readers_;  // by device
};

// UI thread only.
std::unique_ptr<PortalMenuDialog> g_menu;
rex::ui::ImGuiDrawer* g_drawer = nullptr;
rex::ui::WindowedAppContext* g_app_context = nullptr;
std::atomic<rex::ui::WindowedAppContext*> g_menu_thread_context{nullptr};  // CallInMenuThread, any thread

// Whether the wishes can be seen: not over a menu, where they would cover its tabs for a minute.
bool WishesShown() { return !g_wishes.All().empty() && !menu_input::MenuOpen(); }

// The asking players who were in the game while their wish stood: it is at their health bar then, and stays there when their
// Skylander goes off for the toy. UI thread only.
std::array<bool, rex::input::kMaxGuestUsers> g_wish_at_bar{};
bool WishAtBar(uint32_t user) {
  if (user >= g_wish_at_bar.size()) return false;
  if (!g_wish_at_bar[user]) g_wish_at_bar[user] = !PlayerSkylanderSlots(user).empty();
  return g_wish_at_bar[user];
}

// How many wishes stand at the top of the screen, where the messages go below them.
size_t WishesOnTop() {
  if (!WishesShown()) return 0;
  return size_t(std::ranges::count_if(g_wishes.All(), [](const portal::FigureWish& wish) { return !WishAtBar(wish.player); }));
}

// The middle of a wish's lower edge above this player's health bar (portal/figure_wish.h WishSideOf).
ImVec2 WishPlace(const ImGuiIO& io, uint32_t player) {
  const float y = S(REXCVAR_GET(portal_swap_row).empty() ? portal::kWishAboveBar : portal::kWishAboveSwapRow);
  if (player == 2 && RunningGame() == "Giants") {
    // Giants makes its row for player 4 only; without one player 3's bar is in the middle.
    bool four = false;
    for (uint32_t user = 0; user < g_player_slots.size(); ++user) {
      four = four || (PlayerIndexOfUser(user) == 3 && !PlayerSkylanderSlots(user).empty());
    }
    if (!four) return {io.DisplaySize.x / 2, y};
  }
  const portal::WishSide side = portal::WishSideOf(player);
  return {side.left ? S(side.in) : io.DisplaySize.x - S(side.in), y};
}

// What the players ask for, for everybody to see, until each has it, withdraws it, leaves, or its time is over
// (portal/figure_wish.h): above the asking player's own health bar, at the top of the screen while they aren't in the game.
class WishBars final : public rex::ui::ImGuiDialog {
 public:
  WishBars(rex::ui::ImGuiDrawer* drawer, std::function<void()> on_done) : ImGuiDialog(drawer), on_done_(std::move(on_done)) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (!on_done_) return;
    // Who is still here is asked once a second; the time counts in every frame.
    const auto now = Clock::now();
    const bool look = now - looked_ >= std::chrono::seconds(1);
    if (look) looked_ = now;
    g_wishes.Keep(now, [&](uint32_t user) {
      if (!look || (AsksForToys(user) && menu_input::DeviceForUser(user) && !CoopGuestGone(user))) return true;
      REXLOG_INFO("Portal menu: player {}'s wish is over (they or the real portal are gone)", PlayerIndexOfUser(user) + 1);
      return false;
    });
    for (uint32_t user = 0; user < g_wish_at_bar.size(); ++user) {
      if (!g_wishes.Of(user)) g_wish_at_bar[user] = false;
    }
    if (g_wishes.All().empty()) {
      std::exchange(on_done_, nullptr)();
      return;
    }
    if (!WishesShown()) return;
    SetScale(io.DisplaySize.y / 1080.0f);
    // Above every window, as the messages.
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const int first = dl->VtxBuffer.Size;
    std::vector<WishLook> bars;
    for (const portal::FigureWish& wish : g_wishes.All()) {
      WishLook bar;
      bar.player = PlayerIndexOfUser(wish.player);
      bar.name = wish.name;
      char text[256];
      std::snprintf(text, sizeof(text), T(Text::kWouldLike), unsigned(bar.player + 1), wish.name.c_str());
      bar.text = text;
      // The first toy still to come: of a Swapper the half that is missing.
      const SkylanderInfo* sky = portal::FindSkylander(wish.toys.front().id, wish.toys.front().variant);
      bar.picture = [sky](ImDrawList* dl, ImVec2 c, float r) {
        dl->AddCircleFilled(c, r, ElementColor(sky ? ElementOf(*sky) : Element::kNone, 0.42f), 48);
        DrawFigurePicture(dl, {c.x - r, c.y - r}, {c.x + r, c.y + r}, sky, r);
      };
      if (WishAtBar(wish.player)) {
        DrawWishAtBar(dl, WishPlace(io, bar.player), bar);
      } else {
        bars.push_back(std::move(bar));
      }
    }
    DrawWishBars(dl, io.DisplaySize.x, bars);
    FadeVertices(dl, first, std::min(1.0f, std::chrono::duration<float>(now - start_).count() / 0.15f));
  }

 private:
  std::function<void()> on_done_;
  Clock::time_point start_ = Clock::now(), looked_ = start_;
};
std::unique_ptr<WishBars> g_wish_bars;  // UI thread only

void ShowWishes() {
  if (g_wish_bars || !g_drawer || !g_app_context) return;
  g_wish_bars = std::make_unique<WishBars>(g_drawer, [] {
    g_app_context->CallInUIThreadDeferred([] {
      g_wish_bars.reset();
      if (!g_wishes.All().empty()) ShowWishes();  // asked for between the last frame and now
    });
  });
}

// A short message at the top of the screen: in lines of at most 60 % of its width, fading out after 2.4 seconds or more,
// by its length (portal/toast_text.h).
class Toast final : public rex::ui::ImGuiDialog {
 public:
  Toast(rex::ui::ImGuiDrawer* drawer, std::string text, std::function<void()> on_done, float seconds, bool edge)
      : ImGuiDialog(drawer), text_(std::move(text)), on_done_(std::move(on_done)),
        seconds_(toast_text::Seconds(text_, seconds)), edge_(edge) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const float t = std::chrono::duration<float>(Clock::now() - start_).count();
    if (t > seconds_) {
      if (on_done_) on_done_();
      on_done_ = nullptr;
      return;
    }
    SetScale(io.DisplaySize.y / 1080.0f);
    // On the foreground draw list, above every window: in a window of its own it sat behind the F6
    // menu, which it often answers ("lift it off", the owner's test, 2026-11-11).
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const int first = dl->VtxBuffer.Size;
    ImFont* const font = BoldFont();
    const float letters = S(26);
    const auto width_of = [&](std::string_view text) { return TextSize(font, letters, text).x; };
    if (font != font_ || letters != letters_ || io.DisplaySize.x != width_) {
      font_ = font, letters_ = letters, width_ = io.DisplaySize.x;
      lines_ = toast_text::Lines(text_, 0.6f * width_, width_of);
    }
    float widest = 0;
    for (const std::string& line : lines_) widest = std::max(widest, width_of(line));
    const float line_height = TextSize(font, letters, "A").y, step = line_height * 1.25f;
    const ImVec2 ts{widest, line_height + step * float(lines_.size() - 1)};
    const bool stone = NewLook();
    const float pad = S(stone ? 52 : 30);
    const size_t wishes = WishesOnTop();
    const float under = WishBarsTop() + WishBarsHeight(wishes);
    const float top = S(toast_text::Top(edge_, wishes > 0, under / S(1)));
    const ImVec2 a{(io.DisplaySize.x - ts.x) / 2 - pad, top};
    const ImVec2 b{a.x + ts.x + 2 * pad, a.y + ts.y + S(stone ? 32 : 24)};
    if (stone) {
      DrawMenuBar(dl, a, b, line_height + S(32));
    } else {
      dl->AddRectFilled(a, b, Rgba(16, 22, 60, 230), S(22));
      dl->AddRect(a, b, kGold, S(22), 0, S(3));
    }
    float y = (a.y + b.y - ts.y) / 2;
    for (const std::string& line : lines_) {
      Label(dl, font, letters, {(io.DisplaySize.x - width_of(line)) / 2, y}, kWhite, line);
      y += step;
    }
    // Fades in over 0.15 s and out over the last 0.4 s of its own time.
    FadeVertices(dl, first, std::min(t / 0.15f, (seconds_ - t) / 0.4f));
  }

 private:
  std::string text_;
  std::function<void()> on_done_;
  float seconds_;
  bool edge_;  // at the screen's very top (toast_text::Top)
  Clock::time_point start_ = Clock::now();
  // The lines for the font, letter size and screen width of the last frame.
  std::vector<std::string> lines_;
  ImFont* font_ = nullptr;
  float letters_ = 0, width_ = 0;
};

// AfterSave's wait: nothing to see, only a look in every frame.
class LaterOff final : public rex::ui::ImGuiDialog {
 public:
  LaterOff(rex::ui::ImGuiDrawer* drawer, std::unique_ptr<LiftWait> wait, std::function<void()> then)
      : ImGuiDialog(drawer), wait_(std::move(wait)), then_(std::move(then)) {}
  LaterOff(rex::ui::ImGuiDrawer* drawer, std::function<bool()> ready, std::function<void()> then)
      : ImGuiDialog(drawer), ready_(std::move(ready)), then_(std::move(then)) {}
  bool done() const { return !then_; }

 protected:
  void OnDraw(ImGuiIO&) override {
    if (!then_ || !(wait_ ? wait_->Over() : ready_())) return;
    std::exchange(then_, nullptr)();
    // It finishes inside its own OnDraw; destroyed afterwards.
    g_app_context->CallInUIThreadDeferred(&LaterOff::Clear);
  }

 private:
  static void Clear();
  std::unique_ptr<LiftWait> wait_;
  std::function<bool()> ready_;  // AfterGone's, without a wait_
  std::function<void()> then_;
};
std::vector<std::unique_ptr<LaterOff>> g_later_offs;  // UI thread only
void LaterOff::Clear() { std::erase_if(g_later_offs, [](const auto& later) { return later->done(); }); }

bool AfterSave(const std::vector<int>& slots, std::string what, std::function<void()> then) {
  auto wait = std::make_unique<LiftWait>(slots, std::move(what));
  if (wait->Over() || !g_drawer || !g_app_context) {
    then();
    return true;
  }
  g_later_offs.push_back(std::make_unique<LaterOff>(g_drawer, std::move(wait), std::move(then)));
  return false;
}

void AfterGone(std::vector<int> slots, std::function<void()> then) {
  // 0.2 s at least, for a game whose steps aren't told; 2 s at most, for one that doesn't look at its portal.
  // Counted in the game's time, which stands still behind a menu: it sees nothing of its portal then.
  auto ready = [slots, start = g_game_time.At(Clock::now())] {
    const auto waited = g_game_time.At(Clock::now()) - start;
    if (waited < std::chrono::milliseconds(200)) return false;
    portal::SoftwarePortal* software = GetSoftwarePortal();
    if (!software || waited > std::chrono::seconds(2)) return true;
    return std::none_of(slots.begin(), slots.end(), [&](int slot) { return software->StillLeaving(slot); });
  };
  const bool nothing_left = std::all_of(slots.begin(), slots.end(), [](int slot) { return slot < 0; });
  if (nothing_left || !g_drawer || !g_app_context) {
    then();
    return;
  }
  g_later_offs.push_back(std::make_unique<LaterOff>(g_drawer, std::move(ready), std::move(then)));
}

void CloseOverviewIfOpen();  // below, with the overview

// Bumped by CloseAutoOpenedPortalMenu: a deferred open (AutoOpenPortalMenu) from before it is dropped.
std::atomic<uint32_t> g_auto_open_generation{0};
// The player the game asked for a Skylander while another player's menu was up, and the generation of that moment: the
// games ask once, so theirs opens when that menu is gone, unless the game stopped asking meanwhile. UI thread.
std::optional<std::pair<uint32_t, uint32_t>> g_asked_meanwhile;

void OpenMenu(DeviceId device, uint32_t user, bool keyboard, bool auto_opened = false,
              const std::vector<std::filesystem::path>& quick_paths = {},
              const std::vector<const SkylanderInfo*>& quick_figures = {},
              const std::optional<portal::NetworkGuestFigure>& quick_guest = {}) {
  if (g_menu || !g_drawer) return;
  // The portal overview closes first: taking a vehicle or trap off there makes the game ask for
  // another, the menu opened for it, and the overview behind it went on reading the buttons (A on
  // a vehicle also took the Skylander off, the owner, 2026-10-25).
  CloseOverviewIfOpen();
  run::FollowMode();  // the profile's game mode: Core of Light or another game may have changed it
  g_menu = std::make_unique<PortalMenuDialog>(
      g_drawer,
      [] {
        // The dialog finishes inside its own OnDraw; destroy it afterwards.
        g_app_context->CallInUIThreadDeferred([] {
          g_menu.reset();
          if (const auto asked = std::exchange(g_asked_meanwhile, std::nullopt);
              asked && asked->second == g_auto_open_generation.load()) {
            REXLOG_INFO("Portal menu: the game asked player {} meanwhile", asked->first + 1);
            AutoOpenPortalMenu(asked->first);
          }
        });
      },
      device, user, keyboard, auto_opened, quick_paths, quick_figures, quick_guest);
}

// One of a co-op guest's own Skylanders for the ways past the menu (quick swap, the swap wheel).
struct GuestSkylander {
  portal::NetworkGuestFigure figure;
  const SkylanderInfo* sky = nullptr;
};

// Those of guest slot `guest` that this game takes and that go on whole: a guest puts on one figure at a time, so no half of
// a Swapper, and nothing that stands beside a Skylander. Empty for a guest without any, who plays with the host's. The same
// Skylanders as in the menu's "own figures" (Library::GuestCount). UI thread (GuestEntry).
std::vector<GuestSkylander> GuestSkylanders(int guest) {
  std::vector<GuestSkylander> out;
  if (guest < 0) return out;
  for (const portal::GuestLibraryFigure& listed : portal::GuestLibraryOf(NetworkGuestFigures(guest))) {
    if (portal::GetSwapperHalf(*listed.sky) != SwapperHalf::kNone || !GameTakes(*listed.sky) || IsItem(listed.sky) ||
        StandsBeside(*listed.sky) || (IsNintendoOnly(*listed.sky) && !REXCVAR_GET(portal_menu_nintendo))) {
      continue;
    }
    out.push_back({listed.figure, GuestEntry(guest, *listed.sky, listed.copy)});
  }
  return out;
}

const GuestSkylander* GuestSkylanderAt(const std::vector<GuestSkylander>& own, int32_t index) {
  const auto it = std::ranges::find(own, index, [](const GuestSkylander& one) { return one.figure.index; });
  return it == own.end() ? nullptr : &*it;
}

// An Imaginator of a guest's by its own name, on the screen only.
std::string GuestSkylanderName(int guest, const GuestSkylander& own) {
  if (own.sky->category == "Creation Crystals") {
    const auto data = NetworkGuestFigureData(guest, own.figure);
    const auto stats = data ? portal::ParseFigureStats(*data) : std::nullopt;
    if (stats && !stats->nickname.empty()) return stats->nickname;
  }
  return ShownName(*own.sky);
}

// The files of the Skylander this player has on.
std::vector<std::filesystem::path> SkylanderFilesOn(uint32_t user) {
  std::vector<std::filesystem::path> files;
  portal::SoftwarePortal* software = GetSoftwarePortal();
  for (int slot : software ? PlayerSkylanderSlots(user) : std::vector<int>{}) {
    if (auto source = software->Source(slot)) files.push_back(source->lexically_normal());
  }
  return files;
}

// What a co-op guest has on belongs to what they played, however it came on.
void NoteGuestOn(int guest, uint32_t user) {
  if (const int32_t own = NetworkGuestFigureOn(guest); own >= 0) {
    NoteGuestPlay(guest, {{}, own});
  } else if (const auto files = SkylanderFilesOn(user); !files.empty()) {
    NoteGuestPlay(guest, PlayOfFiles(files));
  }
}

// portal_quick_swap_buttons / bind_portal_quick_swap: the Skylander this player played before goes
// back on the portal without the menu. The newest entry of the player's Recent list that has none
// of the files on the portal now and whose files are all there; pressed again, it swaps back. A co-op guest's by what they played,
// their own figures and the host's (GuestRecent). Not while a menu is open or the game asks for a trap or vehicle. UI thread.
void QuickSwap(DeviceId device, uint32_t user) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (g_menu || !g_drawer || menu_input::MenuOpen() || !software || CompanionRequest()) return;
  if (user >= g_player_slots.size()) return;
  const std::vector<std::filesystem::path> on_portal = SkylanderFilesOn(user);
  const int guest = GuestSlotOf(device);
  const std::vector<GuestSkylander> own = GuestSkylanders(guest);
  const int32_t own_on = NetworkGuestFigureOn(guest);
  // What is on now goes to the front of Recent first, so the next press swaps back to it even if it
  // came on some other way (the real portal, a start-up figure, a script) and isn't in Recent yet.
  std::vector<GuestPlay> before;
  if (guest >= 0) {
    NoteGuestOn(guest, user);
    before = GuestRecent(guest);
  } else {
    if (!on_portal.empty()) AddRecent(user, on_portal);
    for (auto& paths : LoadRecentPaths(user)) before.push_back({std::move(paths)});
  }
  for (const GuestPlay& play : before) {
    if (play.own >= 0) {
      const GuestSkylander* next = GuestSkylanderAt(own, play.own);
      if (!next || play.own == own_on || OtherPlayerWith(user, {}, {next->sky})) continue;
      if (run::Nuzlocke() && run::Locked(*next->sky)) continue;
      char text[160];
      std::snprintf(text, sizeof(text), T(Text::kQuickSwapTo), GuestSkylanderName(guest, *next).c_str());
      ShowToast(text);
      OpenMenu(device, user, false, false, {}, {next->sky}, next->figure);
      return;
    }
    const std::vector<std::filesystem::path>& paths = play.paths;
    bool usable = !paths.empty();
    std::vector<const SkylanderInfo*> figures;
    for (const auto& path : paths) {
      std::error_code ec;
      const auto normal = path.lexically_normal();
      if (std::find(on_portal.begin(), on_portal.end(), normal) != on_portal.end() ||
          !std::filesystem::exists(path, ec)) {
        usable = false;
        break;
      }
      const std::optional<portal::FigureData> data = portal::LoadFigureFile(path);
      const SkylanderInfo* sky = data ? SkyOfFile(*data, path) : nullptr;
      if (!sky || !GameTakes(*sky) ||  // a file the catalog doesn't know (ComboName and the log need the figure)
          RealPortalHoldsBack(portal::RealPortalBridge::UidOf(*data))) {
        usable = false;
        break;
      }
      figures.push_back(sky);
    }
    if (!usable || OtherPlayerWith(user, paths, figures)) continue;
    // Who asks for the host's toys skips the entries that are none.
    const bool asks = AsksForToys(user);
    if (asks && !std::ranges::all_of(paths, [](const auto& path) { return portal::IsRealToyFile(path, FiguresDir()); })) continue;
    // Somebody who isn't in the Nuzlocke run, or fell in it: the one before.
    if (std::any_of(figures.begin(), figures.end(), [](const SkylanderInfo* sky) { return run::Nuzlocke() && run::Locked(*sky); })) continue;
    char text[160];
    std::snprintf(text, sizeof(text), T(Text::kQuickSwapTo), ShownComboName(figures).c_str());
    if (!asks) ShowToast(text);  // else the wish says it
    OpenMenu(device, user, false, false, paths, figures);
    return;
  }
  ShowToast(T(Text::kQuickSwapNone));
}

// The figures in these files, or none when a file is gone or the catalog or the running game doesn't know one of them.
std::vector<const SkylanderInfo*> FiguresOfFiles(const std::vector<std::filesystem::path>& paths) {
  std::vector<const SkylanderInfo*> figures;
  for (const auto& path : paths) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return {};
    const std::optional<portal::FigureData> data = portal::LoadFigureFile(path);
    const SkylanderInfo* sky = data ? SkyOfFile(*data, path) : nullptr;
    if (!sky || !GameTakes(*sky)) return {};
    figures.push_back(sky);
  }
  return figures;
}

// --- The swap wheel (SkylandersCoreOfLight #280) ------------------------------------------------

// Where each player's Skylanders sit in the wheel, a line per place (portal/swap_wheel.h keeps them there).
std::filesystem::path WheelFile(uint32_t user) {
  return FiguresDir() / ("portal_menu_wheel_p" + std::to_string(user + 1) + ".txt");
}

std::function<std::optional<ScreenPoint>(uint32_t)> g_player_point;  // SetPlayerScreenPoint; UI thread only

// The player's figure files, read on a thread of its own when a wheel opens: a folder can hold hundreds of them, and the
// game's picture would stand still meanwhile. That takes seconds on some PCs (a player, 2026-12-28: "hold it a few seconds
// longer until the pages show up"), so the last reading is kept and shown at once; the new one takes its place when it is in.
struct WheelRead {
  struct File {
    std::filesystem::path path;
    portal::FigureData data{};
    std::filesystem::file_time_type changed{};
    std::optional<portal::FigureStats> stats;
    std::optional<portal::TrapContents> trap;
  };
  std::vector<File> files;       // the thread's until `done`, never changed after it
  // A co-op guest's instead (StartGuest, never kept as `last`): what their figures hold, by the place in their list.
  std::unordered_map<int32_t, std::optional<portal::FigureStats>> guest;
  std::atomic<bool> done{false};

  static inline std::mutex last_mutex;
  static inline std::shared_ptr<const WheelRead> last;  // a finished one; under last_mutex

  static std::shared_ptr<const WheelRead> Last() {
    std::lock_guard lock(last_mutex);
    return last;
  }
  // The same files, each as it was: its pages would be the same ones.
  bool Same(const WheelRead& other) const {
    return std::equal(files.begin(), files.end(), other.files.begin(), other.files.end(),
                      [](const File& a, const File& b) { return a.path == b.path && a.changed == b.changed; });
  }

  static std::shared_ptr<WheelRead> Start() {
    auto read = std::make_shared<WheelRead>();
    std::thread([read, dir = FiguresDir()] {
      for (const portal::FigureCatalogEntry& entry : portal::ScanFigureCatalog(dir)) {
        const std::optional<portal::FigureData> data = portal::LoadFigureFileKept(entry.path, entry.mtime, entry.size);
        if (!data) continue;
        read->files.push_back({entry.path, *data, entry.mtime, portal::ParseFigureStats(*data), portal::ReadTrapVillain(*data)});
      }
      read->done.store(true, std::memory_order_release);
      std::lock_guard lock(last_mutex);
      last = read;
    }).detach();
    return read;
  }
  static std::shared_ptr<WheelRead> StartGuest(int guest, std::vector<portal::NetworkGuestFigure> figures) {
    auto read = std::make_shared<WheelRead>();
    std::thread([read, guest, figures = std::move(figures)] {
      for (const portal::NetworkGuestFigure& figure : figures) {
        const auto data = NetworkGuestFigureData(guest, figure);
        read->guest[figure.index] = data ? portal::ParseFigureStats(*data) : std::nullopt;
      }
      read->done.store(true, std::memory_order_release);
    }).detach();
    return read;
  }
};

// Whether the run's rules keep these figures off now: what PortalMenuDialog::ConfirmFiles refuses with a message.
bool RunKeepsOff(uint32_t user, const std::vector<const SkylanderInfo*>& figures, const portal::FigureStats* stats) {
  for (const SkylanderInfo* sky : figures) {
    if (run::Hidden(*sky) || run::Locked(*sky)) return true;
    if (run::Active() && sky->category == "Creation Crystals" && run::CrystalLocked(*sky, stats)) return true;
    if (run::KeepsTiredOut() && run::InPlay() && IsTired(sky)) return true;
  }
  std::string why;
  return !figures.empty() && run::TeamRefuses(user, *figures.front(), German(), why);
}

// Open while the player holds portal_swap_wheel_buttons: eight Skylanders in a ring over the player's Skylander or
// at the player's health bar, the right stick points, and letting go puts that one on the portal in place of the player's own. The game
// goes on, for this player too: only the right stick and the buttons held are kept from it. Left and right on the d-pad
// turn to more pages (portal/swap_wheel.h WheelPages), and only while there are some are they kept from it too. `beside`: the
// second wheel, with a button of its own, that has only the pages of magic items, traps, vehicles or sidekicks. UI thread.
class SwapWheelDialog final : public rex::ui::ImGuiDialog {
 public:
  SwapWheelDialog(rex::ui::ImGuiDrawer* drawer, DeviceId device, uint32_t user, bool beside, std::function<void()> on_done)
      : ImGuiDialog(drawer), device_(device), user_(user), beside_(beside), on_done_(std::move(on_done)) {
    pages_.emplace_back();
    // A co-op guest's is made of what they played and pinned themselves, never of the lists of the host's player with that
    // number (two players, 2026-12-27 and 28: the host's stood there, or nothing). The pages behind it: their own figures, and
    // the host's for a guest without any.
    guest_slot_ = GuestSlotOf(device_);
    own_ = GuestSkylanders(guest_slot_);
    if (!beside_) guest_slot_ < 0 ? Fill() : FillGuest();
    menu_input::SetRightStickHidden(user_, true);
    if (!HasPages() || empty()) return;
    if (own_.empty()) {
      shown_read_ = WheelRead::Last();
      read_ = WheelRead::Start();
      if (shown_read_) AddPages(*shown_read_, false);
    } else {
      std::vector<portal::NetworkGuestFigure> figures;
      for (const GuestSkylander& one : own_) figures.push_back(one.figure);
      read_ = WheelRead::StartGuest(guest_slot_, std::move(figures));
    }
  }
  static std::string NothingBeside() {
    return German() ? "Hier gibt es noch nichts f\xC3\xBCr dieses Rad" : texts::T("There is nothing for this wheel here yet");
  }
  ~SwapWheelDialog() override {
    menu_input::SetRightStickHidden(user_, false);
    menu_input::SetPageButtonsHidden(user_, false);
    if (user_ < open_at_.size()) open_at_[user_].reset();
  }

  bool empty() const {
    if (beside_) return !HasPages();
    // A guest who hasn't played this game yet: the elements' pages come in a moment.
    return FirstPageEmpty() && (guest_slot_ < 0 || !HasPages());
  }

  bool FirstPageEmpty() const {
    const Places& first = pages_.front().places;
    return std::none_of(first.begin(), first.end(), [](const Place& p) { return !p.figures.empty(); });
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (done_) return;
    if (waiting_) {  // chosen while another player's swap is on its way: right after it
      if (!g_menu) {
        Swap();
      } else if (Clock::now() - let_go_ > std::chrono::seconds(12)) {  // longer than a save takes at most (SaveWait::kLongest)
        Close();
      }
      return;
    }
    const std::optional<rex::input::X_INPUT_GAMEPAD> pad = menu_input::ReadPad(device_);
    // A menu that comes up (the game asks for a trap, the settings) takes the wheel away without a swap.
    if (!pad || menu_input::MenuOpen()) return Close();
    if (!menu_input::IsActionChord(beside_ ? menu_input::ButtonAction::kBesideWheel : menu_input::ButtonAction::kSwapWheel,
                                   pad->buttons)) {
      let_go_ = Clock::now();
      if (chosen_ && !Shown()[*chosen_].figures.empty() && (!Shown()[*chosen_].on || Recalls(Shown()[*chosen_]))) {
        waiting_ = true;
        return;
      }
      return Close();
    }
    if (read_ && read_->done.load(std::memory_order_acquire)) {
      const std::shared_ptr<const WheelRead> now = std::exchange(read_, nullptr);
      // Not under the player's hand: with a page turned or somebody chosen, what is there stays until the next opening.
      // The second wheel with nothing in the kept reading: the new one says so and closes, also when it is the same.
      if (!own_.empty()) {  // a co-op guest's own
        AddOwnPages(*now);
      } else if (!shown_read_ || nothing_beside_ || (page_ == 0 && !chosen_ && !now->Same(*shown_read_))) {
        AddPages(*now, true);
      }
      shown_read_ = now;
    }
    if (done_) return;
    // A guest with nothing on the first page starts on the second one.
    if (guest_slot_ >= 0 && !past_first_) {
      if (pages_.size() > 1) {
        past_first_ = true;
        if (FirstPageEmpty()) page_ = 1;
      } else if (!read_ && FirstPageEmpty()) {
        ShowToast(T(Text::kQuickSwapNone));
        return Close();
      }
    }
    TurnPages(uint16_t(pad->buttons));
    chosen_ = portal::PointAt(float(int16_t(pad->thumb_rx)) / 32767.0f, float(int16_t(pad->thumb_ry)) / 32767.0f, chosen_);
    SetScale(io.DisplaySize.y / 1080.0f);
    if (!middle_) {
      middle_ = BesideOthers(io, Middle(io));
      if (user_ < open_at_.size()) open_at_[user_] = middle_;
    }
    Draw(io);
  }

 private:
  struct Place {
    std::vector<std::filesystem::path> paths;
    std::vector<const SkylanderInfo*> figures;  // none: a free place
    bool pinned = false;
    bool on = false;  // the player's Skylander now
    bool taken = false;  // another player's
    std::string name;    // when it isn't the figures' own: an Imaginator's, the villain in a trap
    std::optional<portal::NetworkGuestFigure> guest;  // a co-op guest's own figure: no paths then
  };
  using Places = std::array<Place, portal::kWheelSlots>;
  static constexpr int kItems = portal::kWheelExtras, kCompanions = portal::kWheelExtras + 1;
  struct Page {
    int group = -1;  // portal::WheelPage::group; -1: the first page, pinned and played last
    Places places;
    bool Extra() const { return group >= portal::kWheelExtras; }
  };
  const Page& Open() const { return pages_[size_t(page_)]; }
  const Places& Shown() const { return Open().places; }

  // Which kinds of pages this wheel has by the settings, beside the first one's own page.
  // Not for a co-op guest: magic items, traps and vehicles are the host's, and in the menu.
  bool HasExtras() const { return guest_slot_ < 0 && (beside_ || menu_input::BesideWheelButtons().empty()); }
  bool HasItems() const { return HasExtras() && REXCVAR_GET(portal_swap_wheel_items); }
  bool HasCompanions() const { return HasExtras() && REXCVAR_GET(portal_swap_wheel_companions); }
  bool HasElements() const { return !beside_ && REXCVAR_GET(portal_swap_wheel_elements); }
  bool HasPages() const { return HasItems() || HasCompanions() || HasElements(); }

  // The magic item that is on already: choosing it again takes it off (tropicalpunchy, Discord, 2026-12-28).
  bool Recalls(const Place& place) const { return place.on && Open().group == kItems; }

  static std::string NameOf(const Place& place) { return place.name.empty() ? ShownComboName(place.figures) : place.name; }

  static std::string KeyOf(const std::vector<std::filesystem::path>& paths) {
    std::string key;
    for (const auto& path : paths) {
      std::error_code ec;
      const std::filesystem::path rel = std::filesystem::relative(path, FiguresDir(), ec);
      key += (key.empty() ? "" : "|") + PathUtf8(ec ? path : rel);
    }
    return key;
  }

  // A place for these files of this PC's; nullopt when one is gone or this game doesn't know it.
  std::optional<Place> FilePlace(const std::vector<std::filesystem::path>& paths, bool pinned,
                                 const std::vector<std::filesystem::path>& on_portal) const {
    Place place{paths, FiguresOfFiles(paths), pinned, false};
    if (place.figures.empty()) return std::nullopt;
    // One file is enough: a swapper's half that is on can't go on a second time.
    for (const auto& path : paths) {
      place.on = place.on || std::find(on_portal.begin(), on_portal.end(), path.lexically_normal()) != on_portal.end();
    }
    place.taken = OtherPlayerWith(user_, place.paths, place.figures).has_value();
    return place;
  }

  void Fill() {
    const std::vector<std::filesystem::path> on_portal = SkylanderFilesOn(user_);
    // As in QuickSwap: what is on now belongs to Recent, however it came on.
    if (!on_portal.empty()) AddRecent(user_, on_portal);
    std::map<std::string, Place> known;
    auto keys = [&](const std::vector<std::vector<std::filesystem::path>>& entries, bool pinned) {
      std::vector<std::string> out;
      for (const auto& paths : entries) {
        const std::string key = KeyOf(paths);
        if (!known.contains(key)) {
          std::optional<Place> place = FilePlace(paths, pinned, on_portal);
          if (!place) continue;
          known.emplace(key, std::move(*place));
        }
        out.push_back(key);
      }
      return out;
    };
    const std::vector<std::string> pinned = keys(LoadEntries(ReadPinnedFrom(user_)), true);
    const std::vector<std::string> recent = keys(LoadRecentPaths(user_), false);
    portal::WheelSlots before;
    {
      std::ifstream in(WheelFile(user_));
      for (std::string& slot : before) {
        if (!std::getline(in, slot)) break;
      }
    }
    const portal::WheelSlots slots = portal::FillWheel(before, pinned, recent);
    if (slots != before) {
      std::ofstream out(WheelFile(user_), std::ios::trunc);
      for (const std::string& slot : slots) out << slot << "\n";
    }
    for (int i = 0; i < portal::kWheelSlots; ++i) {
      if (auto it = known.find(slots[i]); it != known.end()) pages_.front().places[i] = it->second;
    }
  }

  Place OwnPlace(const GuestSkylander& own, bool pinned) const {
    Place place{{}, {own.sky}, pinned, false};
    place.guest = own.figure;
    place.on = own.figure.index == NetworkGuestFigureOn(guest_slot_);
    place.taken = OtherPlayerWith(user_, {}, place.figures).has_value();
    if (own.sky->category == "Creation Crystals") place.name = GuestSkylanderName(guest_slot_, own);
    return place;
  }

  // The first page of a guest, as Fill makes a player's own: what they pinned and played, here and at home, their own figures
  // and the host's. Where each sits at home counts for their first wheel here.
  void FillGuest() {
    NoteGuestOn(guest_slot_, user_);
    const std::vector<std::filesystem::path> on_portal = SkylanderFilesOn(user_);
    const std::optional<portal::GuestMarks> marks = NetworkGuestMarks(guest_slot_);
    const auto own_key = [](int32_t index) { return "own " + std::to_string(index); };
    std::map<std::string, Place> known;
    const auto keys = [&](const std::vector<GuestPlay>& plays, bool pinned) {
      std::vector<std::string> out;
      for (const GuestPlay& play : plays) {
        const std::string key = play.own >= 0 ? own_key(play.own) : KeyOf(play.paths);
        if (!known.contains(key)) {
          std::optional<Place> place;
          if (play.own < 0) {
            place = FilePlace(play.paths, pinned, on_portal);
          } else if (const GuestSkylander* own = GuestSkylanderAt(own_, play.own)) {
            place = OwnPlace(*own, pinned);
          }
          if (!place) continue;
          known.emplace(key, std::move(*place));
        }
        out.push_back(key);
      }
      return out;
    };
    GuestSession& session = SessionOf(guest_slot_);
    std::vector<GuestPlay> pins = session.pinned;
    for (const portal::GuestMarkEntry& entry : marks ? marks->pinned : std::vector<portal::GuestMarkEntry>{}) {
      if (entry.figures[1] < 0) pins.push_back({{}, entry.figures[0]});
    }
    const std::vector<std::string> pinned = keys(pins, true), recent = keys(GuestRecent(guest_slot_), false);
    if (marks && session.wheel == portal::WheelSlots{}) {
      for (size_t i = 0; i < session.wheel.size(); ++i) {
        const portal::GuestMarkEntry& entry = marks->wheel[i];
        if (!entry.empty() && entry.figures[1] < 0) session.wheel[i] = own_key(entry.figures[0]);
      }
    }
    session.wheel = portal::FillWheel(session.wheel, pinned, recent);
    for (size_t i = 0; i < session.wheel.size(); ++i) {
      if (const auto it = known.find(session.wheel[i]); it != known.end()) pages_.front().places[i] = it->second;
    }
  }

  // The pages behind it for a guest: an element each, from what their figures hold (AddPages' rules for a player's own).
  // The version they picked at home stands for a character, whatever this PC's portal_menu_ask_version says.
  void AddOwnPages(const WheelRead& read) {
    const auto& stats_of = read.guest;
    const std::vector<std::string> games = AllowedGames();
    const std::string running_game = RunningGame();
    const std::optional<portal::GuestMarks> marks = NetworkGuestMarks(guest_slot_);
    std::map<std::string, Place> known;
    std::vector<portal::WheelFigure> figures;
    for (const GuestSkylander& own : own_) {
      // What the host hid of their own games says nothing about a guest's.
      const std::optional<int> group = GroupOf(*own.sky, games, games, running_game);
      if (!group || *group >= portal::kWheelExtras) continue;
      const auto held = stats_of.find(own.figure.index);
      const std::optional<portal::FigureStats> stats = held == stats_of.end() ? std::nullopt : held->second;
      Place place = OwnPlace(own, false);
      portal::WheelFigure figure;
      figure.group = *group;
      figure.key = std::to_string(own.figure.index);
      if (own.sky->category == "Creation Crystals") {
        if (!stats || stats->nickname.empty()) continue;  // nobody was made on it yet, or it hasn't come
        place.name = stats->nickname;
        figure.character = "crystal " + figure.key;
      } else {
        figure.character = portal::FavouriteName(*own.sky);
        figure.picked = marks && portal::FitsPick(portal::PickedVersion(marks->versions, figure.character), own.sky->name,
                                                  portal::FileSide::kOnly) != portal::PickFit::kNo;
      }
      figure.used = stats ? stats->play_seconds : 0;
      figure.changed = portal::PlayedOrder(stats);
      figure.free = !place.taken;
      if (RunKeepsOff(user_, place.figures, stats ? &*stats : nullptr)) continue;
      figure.name = NameOf(place);
      known.emplace(figure.key, std::move(place));
      figures.push_back(std::move(figure));
    }
    for (const portal::WheelPage& page : portal::WheelPages(figures)) {
      Page made;
      made.group = page.group;
      for (int i = 0; i < portal::kWheelSlots; ++i) {
        if (const auto it = known.find(page.slots[i]); it != known.end()) made.places[i] = it->second;
      }
      pages_.push_back(std::move(made));
    }
    menu_input::SetPageButtonsHidden(user_, pages_.size() > 1);
    REXLOG_DEBUG("Swap wheel: player {}: {} pages of a co-op guest's {} own Skylanders", PlayerIndexOfUser(user_) + 1,
                 pages_.size(), own_.size());
  }

  // The page a figure belongs on, or none: what this game has no use for, a game the player hid, a mystery chest (opening
  // one is no swap) and the adventure and battle packs (they lead into a level of their own).
  static std::optional<int> GroupOf(const SkylanderInfo& sky, const std::vector<std::string>& games,
                                    const std::vector<std::string>& shown, const std::string& running_game) {
    if (Contains(games, sky.game) && !Contains(shown, sky.game)) return std::nullopt;
    if (IsItem(&sky)) {
      if (!Contains(games, sky.game) || ItemSection(sky.id) != 0 || sky.id == portal::kChestId) return std::nullopt;
      return kItems;
    }
    if (!GameTakes(sky) || (IsNintendoOnly(sky) && !REXCVAR_GET(portal_menu_nintendo))) return std::nullopt;
    if (IsCompanion(&sky)) {
      // Imaginators' story stops over a vehicle until it is off again (kReasonVehicle).
      if (running_game == "Imaginators") return std::nullopt;
      return kCompanions;
    }
    const Element element = ElementOf(sky);
    if (StandsBeside(sky) || element == Element::kNone) return std::nullopt;
    return ElementRank(element);
  }

  // The pages behind the first, from the files of a reading, in place of an earlier one's. `newest`: not the kept one.
  void AddPages(const WheelRead& read, bool newest) {
    const auto start = Clock::now();
    const std::vector<WheelRead::File>& files = read.files;
    portal::SoftwarePortal* software = GetSoftwarePortal();
    if (!software) return;
    const std::vector<std::string> games = AllowedGames(), shown = ShownGames(games);
    const std::string running_game = RunningGame();
    const bool ask_version = REXCVAR_GET(portal_menu_ask_version);
    const std::vector<std::string> picked = ask_version ? std::vector<std::string>() : portal::LoadFavourites(VersionsFile(user_, guest_slot_));
    const bool toys_only = AsksForToys(user_);
    std::set<std::filesystem::path> others;
    for (const OtherFigure& other : OtherPlayersFigures(user_)) {
      if (const auto source = software->Source(other.slot)) others.insert(source->lexically_normal());
    }
    const auto is_free = [&](const std::filesystem::path& path) { return !others.contains(path.lexically_normal()); };
    const auto is_toy = [&](const std::filesystem::path& path) { return !toys_only || portal::IsRealToyFile(path, FiguresDir()); };
    // A swapper's bottom half goes with its own top: the one played last that nobody else has on.
    std::vector<const SkylanderInfo*> skies;
    // An own figure and a real toy's copy of it, as in the menu's library (Library::SplitToys): asked of the files anew,
    // the menu may not have been open yet.
    std::vector<portal::SideFile> kinds;
    for (const WheelRead::File& file : files) {
      const SkylanderInfo* sky = SkyOfFile(file.data, file.path);
      if (const SkylanderInfo* base = ToyBase(sky)) sky = base;
      skies.push_back(sky);
      const bool apart = sky && KeepsSidesApart(*sky) && is_toy(file.path);
      kinds.push_back({apart ? sky : nullptr, portal::IsToyCopy(file.path, portal::RealPortalBridge::UidOf(file.data), FiguresDir())});
    }
    const std::vector<portal::FileSide> sides = portal::SidesOf(kinds);
    std::unordered_map<std::string, const SkylanderInfo*> by_path;
    for (size_t i = 0; i < files.size(); ++i) {
      if (sides[i] == portal::FileSide::kToy) skies[i] = ToyEntry(*skies[i]);
      by_path.emplace(PathUtf8(files[i].path.lexically_normal()), skies[i]);
    }
    // The first page was made before the files were read: the same names there.
    for (Place& place : pages_.front().places) {
      for (size_t i = 0; i < place.paths.size() && i < place.figures.size(); ++i) {
        const auto it = by_path.find(PathUtf8(place.paths[i].lexically_normal()));
        if (it != by_path.end() && it->second) place.figures[i] = it->second;
      }
    }
    std::map<const SkylanderInfo*, size_t> bottoms;
    for (size_t i = 0; i < files.size(); ++i) {
      const SkylanderInfo* sky = skies[i];
      if (!sky || portal::GetSwapperHalf(*sky) != SwapperHalf::kBottom || !is_toy(files[i].path)) continue;
      const auto [best, first] = bottoms.emplace(sky, i);
      const auto rank = [&](size_t at) { return std::make_pair(is_free(files[at].path), files[at].changed); };
      if (!first && rank(i) > rank(best->second)) best->second = i;
    }
    std::map<std::string, Place> known;
    std::vector<portal::WheelFigure> figures;
    for (size_t i = 0; i < files.size(); ++i) {
      const WheelRead::File& file = files[i];
      const SkylanderInfo* sky = skies[i];
      if (!sky || portal::GetSwapperHalf(*sky) == SwapperHalf::kBottom) continue;
      const std::optional<int> group = GroupOf(*sky, games, shown, running_game);
      if (!group) continue;
      const bool wanted = *group == kItems ? HasItems() : *group == kCompanions ? HasCompanions() : HasElements();
      if (!wanted) continue;
      Place place;
      place.paths = {file.path};
      place.figures = {sky};
      portal::WheelFigure figure;
      figure.group = *group;
      figure.changed = int64_t(file.changed.time_since_epoch().count());
      figure.free = is_free(file.path);
      if (*group >= portal::kWheelExtras) {
        if (run::Hidden(*sky) || run::Locked(*sky)) continue;
        const bool villain = file.trap && file.trap->villain_id != 0;
        if (villain) place.name = TrapVillainText(*file.trap);
        // A trap by its shape and who is in it, a vehicle or sidekick with its versions.
        figure.character = IsItem(sky) || GameCompanionKind() == CompanionKind::kTrap
                               ? std::to_string(Key(*sky)) + "/" + (villain ? place.name : std::string())
                               : portal::FavouriteName(*sky);
        // They don't count their time: the ones a game kept something on, the last used first.
        if (villain || HoldsProgress(file.stats)) {
          constexpr int64_t kLong = int64_t(100) * 365 * 24 * 3600;
          const auto age = std::filesystem::file_time_type::clock::now() - file.changed;
          const int64_t seconds = std::chrono::duration_cast<std::chrono::seconds>(age).count();
          figure.used = uint64_t(kLong - std::clamp<int64_t>(seconds, 0, kLong - 1));
        }
      } else {
        if (!is_toy(file.path)) continue;
        if (portal::GetSwapperHalf(*sky) == SwapperHalf::kTop) {
          const SkylanderInfo* partner = portal::SwapperPartner(*sky);
          // A real toy's top with a real toy's bottom, where the player has one of their own too.
          auto bottom = kinds[i].toy && partner ? bottoms.find(ToyEntry(*partner)) : bottoms.end();
          if (bottom == bottoms.end()) bottom = bottoms.find(partner);
          if (bottom == bottoms.end()) continue;  // half a Skylander
          const std::filesystem::path& other_half = files[bottom->second].path;
          place.paths.push_back(other_half);
          place.figures.push_back(bottom->first);
          figure.free = figure.free && is_free(other_half);
        }
        if (sky->category == "Creation Crystals") {
          if (!file.stats || file.stats->nickname.empty()) continue;  // nobody was made on it yet
          place.name = file.stats->nickname;
          figure.character = "crystal " + std::to_string(portal::RealPortalBridge::UidOf(file.data));
        } else {
          figure.character = portal::FavouriteName(*sky);
          figure.picked = !ask_version && portal::FitsPick(portal::PickedVersion(picked, figure.character), sky->name,
                                                           sides[i]) != portal::PickFit::kNo;
        }
        figure.used = file.stats ? file.stats->play_seconds : 0;
        if (RunKeepsOff(user_, place.figures, file.stats ? &*file.stats : nullptr)) continue;
      }
      figure.name = NameOf(place);
      for (const auto& path : place.paths) figure.key += (figure.key.empty() ? "" : "|") + PathUtf8(path);
      known.emplace(figure.key, std::move(place));
      figures.push_back(std::move(figure));
    }
    // What this player has on: their Skylander, the item, their trap or vehicle.
    std::set<std::filesystem::path> on;
    std::vector<int> slots = PlayerSkylanderSlots(user_);
    if (PortalItem()) slots.push_back(g_item_slot);
    if (PortalSidekick(user_)) slots.push_back(CompanionSlot(user_));
    for (const int slot : slots) {
      if (const auto source = software->Source(slot)) on.insert(source->lexically_normal());
    }
    const std::vector<portal::WheelPage> found = portal::WheelPages(figures);
    if (beside_) {  // no page of its own in front
      if (found.empty()) {
        nothing_beside_ = true;
        if (!newest) return;  // the new reading may have some
        ShowToast(NothingBeside());
        return Close();
      }
      nothing_beside_ = false;
      pages_.clear();
    } else {
      pages_.erase(pages_.begin() + 1, pages_.end());
    }
    for (const portal::WheelPage& page : found) {
      Page made;
      made.group = page.group;
      for (int i = 0; i < portal::kWheelSlots; ++i) {
        const auto it = known.find(page.slots[i]);
        if (it == known.end()) continue;
        Place& place = made.places[i] = it->second;
        place.on = std::any_of(place.paths.begin(), place.paths.end(),
                               [&](const std::filesystem::path& path) { return on.contains(path.lexically_normal()); });
        place.taken = (made.Extra() ? OtherPlayersVehicle(user_, place.paths.front())
                                    : OtherPlayerWith(user_, place.paths, place.figures)).has_value();
      }
      pages_.push_back(std::move(made));
    }
    menu_input::SetPageButtonsHidden(user_, pages_.size() > 1);
    REXLOG_DEBUG("Swap wheel: player {}: {} pages of {} files in {:.1f} ms", PlayerIndexOfUser(user_) + 1, pages_.size(),
                 files.size(), std::chrono::duration<double, std::milli>(Clock::now() - start).count());
  }

  void TurnPages(uint16_t buttons) {
    const uint16_t pressed = uint16_t(buttons & ~buttons_.value_or(buttons));  // held since before the wheel: no press
    buttons_ = buttons;
    const int by = ((pressed & rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : 0) -
                   ((pressed & rex::input::X_INPUT_GAMEPAD_DPAD_LEFT) ? 1 : 0);
    const int page = portal::TurnPage(page_, by, int(pages_.size()));
    if (page == page_) return;
    page_ = page;
    chosen_.reset();  // with the stick at rest nobody is chosen on the new page
    REXLOG_INFO("Swap wheel: player {} turns to page {} of {}", PlayerIndexOfUser(user_) + 1, page_ + 1, pages_.size());
  }

  // A magic item, trap or vehicle goes on beside the Skylander, in place of the one there. As the menu does it.
  void PutBeside(const Place& place, bool item) {
    const SkylanderInfo& sky = *place.figures.front();
    if (RealPortalHas(item ? IsItem : IsCompanion)) return ShowToast(T(item ? Text::kRealItem : Text::kRealSidekick));
    if (OnRealPortal(place.paths.front())) return ShowToast(T(Text::kOnRealPortal));
    char text[160];
    if (item && Recalls(place)) {
      std::snprintf(text, sizeof(text), T(Text::kOverviewTook), NameOf(place).c_str());
      ShowToast(text);
      REXLOG_INFO("Swap wheel: player {} takes off {}", PlayerIndexOfUser(user_) + 1, sky.name);
      return ScheduleItemChange(user_, std::nullopt);
    }
    if (std::string why; run::LockedMessage(sky, German(), why)) return ShowToast(why, 3.5f);
    if (const auto other = item ? std::nullopt : OtherPlayersVehicle(user_, place.paths.front())) {
      std::snprintf(text, sizeof(text), T(Text::kTaken), PlayerIndexOfUser(*other) + 1);
      return ShowToast(text);
    }
    std::snprintf(text, sizeof(text), T(Text::kQuickSwapTo), NameOf(place).c_str());
    ShowToast(text);
    REXLOG_INFO("Swap wheel: player {} puts on {}{}", PlayerIndexOfUser(user_) + 1, sky.name, ToyLogNote(&sky));
    if (item) return ScheduleItemChange(user_, place.paths.front());
    if (sky.category == "Traps") MarkTrapPlayedLast(place.paths.front());
    ScheduleSidekickChange(user_, place.paths.front());
  }

  void Swap() {
    const Place place = Shown()[*chosen_];
    if (Open().Extra()) {
      PutBeside(place, Open().group == kItems);
      return Close();
    }
    char text[160];
    // Looked up again: the other player may have taken it while the wheel was open.
    if (const auto other = OtherPlayerWith(user_, place.paths, place.figures)) {
      std::snprintf(text, sizeof(text), T(Text::kTaken), PlayerIndexOfUser(*other) + 1);
      ShowToast(text);
      return Close();
    }
    if (place.guest) {
      std::snprintf(text, sizeof(text), T(Text::kQuickSwapTo), NameOf(place).c_str());
      ShowToast(text);
      REXLOG_INFO("Swap wheel: player {} takes place {} of page {} (their own {})", PlayerIndexOfUser(user_) + 1, *chosen_ + 1,
                  page_ + 1, place.figures.front()->name);
      OpenMenu(device_, user_, false, false, {}, place.figures, place.guest);
      return Close();
    }
    // Its toy stands on the real portal, and the run keeps it out.
    if (std::any_of(place.paths.begin(), place.paths.end(), [](const std::filesystem::path& path) {
          const std::optional<portal::FigureData> data = portal::LoadFigureFile(path);
          return data && RealPortalHoldsBack(portal::RealPortalBridge::UidOf(*data));
        })) {
      ShowToast(T(Text::kOnRealPortal));
      return Close();
    }
    std::snprintf(text, sizeof(text), T(Text::kQuickSwapTo), NameOf(place).c_str());
    if (!AsksForToys(user_)) ShowToast(text);
    REXLOG_INFO("Swap wheel: player {} takes place {} of page {} ({}{})", PlayerIndexOfUser(user_) + 1, *chosen_ + 1,
                page_ + 1, ComboName(place.figures), ToyLogNote(place.figures.front()));
    OpenMenu(device_, user_, false, false, place.paths, place.figures);
    Close();
  }

  void Close() {
    done_ = true;
    if (on_done_) on_done_();
  }

  // As the rings under the Skylanders in Spyro's Adventure: red, green, and blue and yellow for players 3 and 4
  // (portal/player_ring.h). The menus' PlayerColor has red for player 2, beside his green ring that would mislead.
  static ImU32 RimColour(uint32_t player) {
    constexpr int kRgb[4][3] = {{226, 87, 74}, {87, 194, 90}, {78, 140, 240}, {240, 200, 60}};
    const auto& rgb = kRgb[std::min<uint32_t>(player, 3)];
    return Rgba(rgb[0], rgb[1], rgb[2], 255);
  }

  static float Ring() { return S(118); }
  static float Size() { return S(74); }
  static float Band() { return S(90); }
  static float Outer() { return Ring() + Band() / 2; }

  // The nearest place on the same height where no other player's open wheel is.
  ImVec2 BesideOthers(ImGuiIO& io, ImVec2 at) const {
    const float apart = 2 * Outer() + S(12), edge = Outer() + S(12);
    const auto is_free = [&](float x) {
      if (x < edge || x > io.DisplaySize.x - edge) return false;
      for (size_t other = 0; other < open_at_.size(); ++other) {
        if (other == user_ || !open_at_[other]) continue;
        if (std::hypot(open_at_[other]->x - x, open_at_[other]->y - at.y) < apart) return false;
      }
      return true;
    };
    for (float away = 0; away < io.DisplaySize.x; away += S(16)) {
      if (is_free(at.x + away)) return {at.x + away, at.y};
      if (is_free(at.x - away)) return {at.x - away, at.y};
    }
    return at;
  }

  // The wheel's middle, once when it opens: it doesn't run along with the Skylander, the thumb aims better at
  // something that stands still.
  ImVec2 Middle(ImGuiIO& io) {
    if (REXCVAR_GET(portal_swap_wheel_place) != "bar" && g_player_point) {
      if (const auto point = g_player_point(user_); point && point->known) {
        const float edge = Outer() + S(12);
        // The game's picture: in the middle of the window with bars around it, in the shape the SDK gives it (the
        // resolution's, else 16:9), or all of the window (the ultrawide view, no bars).
        float w = io.DisplaySize.x, h = io.DisplaySize.y;
        if (REXCVAR_GET(present_letterbox)) {
          int32_t across = 0, down = 0;
          if (!REXCVAR_GET(present_use_actual_aspect) ||
              !rex::graphics::video_mode_util::TryParseResolutionPreset(REXCVAR_GET(resolution), across, down) ||
              across <= 0 || down <= 0) {
            across = 16;
            down = 9;
          }
          w = std::min(w, h * float(across) / float(down));
          h = w * float(down) / float(across);
        }
        const ImVec2 p{(io.DisplaySize.x - w) / 2 + point->x * w, (io.DisplaySize.y - h) / 2 + point->y * h - Outer() - S(16)};
        return {std::clamp(p.x, edge, std::max(edge, io.DisplaySize.x - edge)),
                std::clamp(p.y, edge, std::max(edge, io.DisplaySize.y - edge))};
      }
    }
    // Over the player's health bar: players 1 and 3 on the left, 2 and 4 on the right, 3 and 4 further in.
    const uint32_t player = PlayerIndexOfUser(user_);
    const float side = S(262) + (player >= 2 ? S(400) : 0.0f);
    return {player % 2 == 0 ? side : io.DisplaySize.x - side, S(412)};
  }

  void Draw(ImGuiIO&) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const int first_vertex = dl->VtxBuffer.Size;
    const ImVec2 c = *middle_;
    const float ring = Ring(), size = Size(), band = Band();
    // A band with a lighter middle: the game shows through. The rim is the player's colour, for two wheels at once.
    dl->AddCircleFilled(c, ring - band / 2, Rgba(12, 22, 48, 118), 64);
    dl->AddCircle(c, ring, Rgba(12, 22, 48, 190), 64, band);
    dl->AddCircle(c, Outer(), RimColour(PlayerIndexOfUser(user_)), 64, S(4));
    constexpr float kTurn = 6.2831853f / portal::kWheelSlots;
    if (chosen_) {
      const float middle = float(*chosen_) * kTurn - 1.5707963f;
      dl->PathArcTo(c, ring, middle - kTurn / 2, middle + kTurn / 2, 12);
      dl->PathStroke(Rgba(255, 203, 61, 107), 0, band - S(4));
    }
    for (int i = 0; i < portal::kWheelSlots; ++i) {
      const Place& place = Shown()[i];
      const bool chosen = chosen_ == i;
      const float angle = float(i) * kTurn - 1.5707963f;
      const ImVec2 p{c.x + std::cos(angle) * ring, c.y + std::sin(angle) * ring};
      const float r = size * (chosen ? 0.56f : 0.46f);
      if (place.figures.empty()) {
        dl->AddCircle(p, r, Rgba(77, 121, 180, 110), 32, S(3));
        continue;
      }
      const Element element = ElementOf(*place.figures.front());
      dl->AddCircleFilled(p, r, ElementColor(element, 0.8f, 255), 32);
      DrawFigurePicture(dl, {p.x - r, p.y - r}, {p.x + r, p.y + r}, place.figures.front(), r);
      if (place.figures.size() > 1) {  // the swapper's bottom half, small at its foot
        const float s = r * 0.42f;
        const ImVec2 q{p.x + r * 0.62f, p.y + r * 0.62f};
        DrawFigurePicture(dl, {q.x - s, q.y - s}, {q.x + s, q.y + s}, place.figures[1], s);
        dl->AddCircle(q, s, Rgba(77, 121, 180, 255), 24, S(2));
      }
      if ((place.on && !(chosen && Recalls(place))) || place.taken) dl->AddCircleFilled(p, r, Rgba(10, 24, 62, 140), 32);
      if (chosen) dl->AddCircle(p, r + S(2), kGold, 32, S(4));
      if (place.pinned) {
        const ImVec2 q{p.x + r * 0.72f, p.y - r * 0.72f};
        dl->AddCircleFilled(q, S(12), kGold, 24);
        dl->AddCircleFilled({q.x, q.y - S(3)}, S(4.5f), Rgba(22, 38, 74, 255), 16);
        dl->AddLine({q.x, q.y}, {q.x, q.y + S(8)}, Rgba(22, 38, 74, 255), S(2));
      }
    }
    if (chosen_ && !Shown()[*chosen_].figures.empty()) {
      const Place& place = Shown()[*chosen_];
      const Element element = ElementOf(*place.figures.front());
      std::vector<std::string> lines = NameLines(NameOf(place));
      if (Recalls(place)) lines.push_back(T(Text::kTakeOff));  // what letting go does
      // The sign over the name; with four lines and more it makes room.
      const ImVec2 sign{c.x, std::min(c.y - S(34), c.y + S(16) - float(lines.size()) * S(13) - S(17))};
      if (element != Element::kNone || !Open().Extra() || !DrawSymbol(dl, sign, S(17), ExtraSymbol(), Rgba(255, 255, 255, 255))) {
        DrawElementIcon(dl, sign, S(17), element, ElementColor(element, 1.0f, 255), true);
      }
      DrawName(dl, {c.x, c.y + S(16)}, lines);
    } else if (Open().Extra()) {
      DrawSymbolBadge(dl, c, S(26), ExtraSymbol());
    } else if (page_ > 0) {
      DrawElementBadge(dl, c, S(26), kElementOrder[Open().group]);
    }
    if (pages_.size() > 1) DrawPageDots(dl, c);
    const float age = std::chrono::duration<float>(Clock::now() - opened_).count();
    if (age < 0.1f) FadeVertices(dl, first_vertex, age / 0.1f);
  }

  // The menu's symbol for what this page has.
  Symbol ExtraSymbol() const {
    if (Open().group == kItems) return Symbol::kMagicItem;
    switch (GameCompanionKind()) {
      case CompanionKind::kTrap: return Symbol::kTrap;
      case CompanionKind::kVehicle: return Symbol::kVehicle;
      default: return Symbol::kSidekick;
    }
  }

  // A dot per page along the wheel's lower rim, the open one's larger, with a small arrow at each end.
  void DrawPageDots(ImDrawList* dl, ImVec2 c) const {
    const float ring = Outer() + S(11), step = S(13) / ring;
    const int count = int(pages_.size());
    const auto at = [&](float i) { return 1.5707963f + step * (float(count - 1) / 2 - i); };  // from left to right
    const ImU32 shade = Rgba(8, 14, 36, 150), quiet = Rgba(214, 226, 245, 170);
    for (int i = 0; i < count; ++i) {
      const ImVec2 p{c.x + std::cos(at(float(i))) * ring, c.y + std::sin(at(float(i))) * ring};
      const float r = i == page_ ? S(4) : S(2.5f);
      dl->AddCircleFilled(p, r + S(1.5f), shade, 16);
      dl->AddCircleFilled(p, r, i == page_ ? kGold : quiet, 16);
    }
    for (const float side : {-1.0f, 1.0f}) {
      const float a = at(side < 0 ? -1.2f : float(count) + 0.2f);
      const ImVec2 p{c.x + std::cos(a) * ring, c.y + std::sin(a) * ring};
      // Both turned by `side`, so the two arrows have their corners in the same order.
      const ImVec2 out{std::cos(a) * side, std::sin(a) * side}, along{std::sin(a) * side, -std::cos(a) * side};
      const auto arrow = [&](float s, ImU32 colour) {
        dl->AddTriangleFilled({p.x + along.x * s, p.y + along.y * s},
                              {p.x - along.x * s * 0.6f + out.x * s, p.y - along.y * s * 0.6f + out.y * s},
                              {p.x - along.x * s * 0.6f - out.x * s, p.y - along.y * s * 0.6f - out.y * s}, colour);
      };
      arrow(S(6.5f), shade);
      arrow(S(4), quiet);
    }
  }

  // The name's lines in the middle: as many words in each as fit.
  static std::vector<std::string> NameLines(const std::string& name) {
    std::vector<std::string> lines;
    std::stringstream words(name);
    std::string word;
    while (words >> word) {
      if (!lines.empty() && TextSize(BoldFont(), S(22), lines.back() + " " + word).x <= S(122)) {
        lines.back() += " " + word;
      } else {
        lines.push_back(word);
      }
    }
    return lines;
  }
  void DrawName(ImDrawList* dl, ImVec2 c, const std::vector<std::string>& lines) {
    float y = c.y - float(lines.size()) * S(13);
    for (const std::string& line : lines) {
      Label(dl, BoldFont(), S(22), {c.x - TextSize(BoldFont(), S(22), line).x / 2, y}, kGold, line);
      y += S(26);
    }
  }

  DeviceId device_;
  uint32_t user_;
  const bool beside_;
  int guest_slot_ = -1;              // a co-op guest's wheel
  std::vector<GuestSkylander> own_;  // their own figures; none: the host's stand on the pages
  bool past_first_ = false;          // a guest's: looked whether the first page has anybody
  std::function<void()> on_done_;
  std::vector<Page> pages_;  // the first one always (an empty one in the second wheel until then); the others once the files are read
  int page_ = 0;
  std::shared_ptr<WheelRead> read_;  // until its pages are in
  std::shared_ptr<const WheelRead> shown_read_;  // whose pages are shown
  bool nothing_beside_ = false;  // the second wheel: that reading had no page for it
  std::optional<uint16_t> buttons_;  // in the last frame
  std::optional<int> chosen_;
  std::optional<ImVec2> middle_;
  static inline std::array<std::optional<ImVec2>, rex::input::kMaxGuestUsers> open_at_;  // UI thread only
  Clock::time_point opened_ = Clock::now();
  Clock::time_point let_go_{};
  bool waiting_ = false;
  bool done_ = false;
};

std::array<std::unique_ptr<SwapWheelDialog>, rex::input::kMaxGuestUsers> g_wheels;  // by guest user; UI thread only

void OpenSwapWheel(DeviceId device, uint32_t user, bool beside) {
  if (!g_drawer || g_menu || menu_input::MenuOpen() || !GetSoftwarePortal() || CompanionRequest()) return;
  if (user >= g_wheels.size() || g_wheels[user]) return;
  g_wheels[user] = std::make_unique<SwapWheelDialog>(g_drawer, device, user, beside, [user] {
    // It finishes inside its own OnDraw; destroyed afterwards.
    g_app_context->CallInUIThreadDeferred([user] { g_wheels[user].reset(); });
  });
  if (g_wheels[user]->empty()) {
    g_wheels[user].reset();
    ShowToast(beside ? SwapWheelDialog::NothingBeside() : std::string(T(Text::kQuickSwapNone)));
  }
}

// The three Skylanders a swap would most likely take, small above the player's health bar (the owner, 2026-12-22: a small
// wheel that grows into the big one while its button is held). Only shows; off by default. UI thread.
class SwapRowOverlay final : public rex::ui::ImGuiDialog {
 public:
  explicit SwapRowOverlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    // This window is there from the start on, in every frame: once the first level has its player, a Challenge from before
    // is told (run_rules.h TellChallenge), looked at once a session.
    if (!challenge_looked_ && dev::HasPlayer()) {
      challenge_looked_ = true;
      if (std::string line = run::TellChallenge(German()); !line.empty()) ShowToast(std::move(line), 8.0f, true);
      // The first wheel of the session has its pages at once too.
      if (GetSoftwarePortal() && !WheelRead::Last() &&
          (REXCVAR_GET(portal_swap_wheel_items) || REXCVAR_GET(portal_swap_wheel_companions) ||
           REXCVAR_GET(portal_swap_wheel_elements))) {
        WheelRead::Start();
      }
    }
    const std::string when = REXCVAR_GET(portal_swap_row);
    if (when.empty() || !GetSoftwarePortal()) return;
    SetScale(io.DisplaySize.y / 1080.0f);
    const auto now = Clock::now();
    if (now - looked_ > std::chrono::milliseconds(500)) {
      looked_ = now;
      for (uint32_t user = 0; user < rows_.size(); ++user) Look(user, now);
    }
    const bool menu = menu_input::MenuOpen();
    for (uint32_t user = 0; user < rows_.size(); ++user) {
      Row& row = rows_[user];
      // Not over a menu, the big wheel, or while the game says the Skylander isn't in the picture (a film, a level loading).
      // A player the game never told a place for (a second one, in some of the games) counts as there.
      const bool in_view = g_player_point && g_player_point(user);
      row.told = row.told || in_view;
      const bool wanted = !menu && !row.places.empty() && !g_wheels[user] && (in_view || !row.told) &&
                          (when == "always" || now - row.changed < std::chrono::seconds(5));
      row.shown = std::clamp(row.shown + (wanted ? 1.0f : -1.0f) * io.DeltaTime / 0.25f, 0.0f, 1.0f);
      if (row.shown > 0) Draw(io, user, row);
    }
  }

 private:
  struct Place {
    const SkylanderInfo* top = nullptr;
    const SkylanderInfo* bottom = nullptr;
    bool on = false;
  };
  struct Row {
    std::vector<std::filesystem::path> on_portal;
    std::string seen;  // the lists' times and the setting, when it was made
    std::vector<Place> places;
    Clock::time_point changed{};
    float shown = 0;
    bool told = false;  // the game told where this player's Skylander is, since it is on
  };

  // Reads the lists again only when one of them, the setting or the player's figure changed.
  void Look(uint32_t user, Clock::time_point now) {
    Row& row = rows_[user];
    std::vector<std::filesystem::path> on_portal;
    for (int slot : PlayerSkylanderSlots(user)) {
      if (auto source = GetSoftwarePortal()->Source(slot)) on_portal.push_back(source->lexically_normal());
    }
    // A co-op guest swaps by what they played themselves (SwapWheelDialog): not what this PC's lists say.
    if (!on_portal.empty()) {
      if (const auto device = menu_input::DeviceForUser(user); device && GuestSlotOf(device->id) >= 0) on_portal.clear();
    }
    const bool pins = REXCVAR_GET(portal_swap_row_from) == "pinned";
    std::string seen = pins ? "p" : "r";
    for (const std::filesystem::path& file : {ReadPinnedFrom(user), ReadRecentFrom(user)}) {
      std::error_code ec;
      const auto time = std::filesystem::last_write_time(file, ec);
      seen += ec ? "-" : std::to_string(time.time_since_epoch().count());
    }
    if (on_portal == row.on_portal && seen == row.seen) return;
    if (!on_portal.empty() && on_portal != row.on_portal) row.changed = now;
    if (on_portal != row.on_portal) row.told = false;  // the game may not know a place for the new one
    row.on_portal = on_portal;
    row.seen = seen;
    row.places.clear();
    if (on_portal.empty()) return;
    for (const auto& paths : pins ? LoadEntries(ReadPinnedFrom(user)) : LoadRecentPaths(user)) {
      const bool on = std::any_of(paths.begin(), paths.end(), [&](const std::filesystem::path& path) {
        return std::find(on_portal.begin(), on_portal.end(), path.lexically_normal()) != on_portal.end();
      });
      if (on && !pins) continue;  // the last played: the ones before this one
      const std::vector<const SkylanderInfo*> figures = FiguresOfFiles(paths);
      if (figures.empty()) continue;
      row.places.push_back({figures.front(), figures.size() > 1 ? figures[1] : nullptr, on});
      if (row.places.size() == 3) break;
    }
  }

  static void Draw(ImGuiIO& io, uint32_t user, const Row& row) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const int first_vertex = dl->VtxBuffer.Size;
    const uint32_t player = PlayerIndexOfUser(user);
    const float r = S(27), step = S(66), side = S(262) + (player >= 2 ? S(400) : 0.0f);
    const float middle = player % 2 == 0 ? side : io.DisplaySize.x - side, y = S(742);
    float x = middle - step * float(row.places.size() - 1) / 2;
    for (const Place& place : row.places) {
      const Element element = ElementOf(*place.top);
      dl->AddCircleFilled({x, y + S(2)}, r + S(5), Rgba(8, 14, 36, 110), 32);
      dl->AddCircleFilled({x, y}, r + S(3), Rgba(214, 206, 186), 32);
      dl->AddCircleFilled({x, y}, r, ElementColor(element, 0.8f, 255), 32);
      DrawFigurePicture(dl, {x - r, y - r}, {x + r, y + r}, place.top, r);
      if (place.bottom && !IsOwnBottom(*place.top, place.bottom)) {
        const float s = r * 0.45f;
        const ImVec2 q{x + r * 0.62f, y + r * 0.62f};
        dl->AddCircleFilled(q, s + S(2), Rgba(214, 206, 186), 24);
        DrawFigurePicture(dl, {q.x - s, q.y - s}, {q.x + s, q.y + s}, place.bottom, s);
      }
      if (place.on) dl->AddCircleFilled({x, y}, r + S(3), Rgba(10, 24, 62, 150), 32);
      x += step;
    }
    FadeVertices(dl, first_vertex, row.shown);
  }

  std::array<Row, rex::input::kMaxGuestUsers> rows_;
  Clock::time_point looked_{};
  bool challenge_looked_ = false;
};

std::unique_ptr<SwapRowOverlay> g_swap_row;  // UI thread only

std::unique_ptr<Toast> g_toast;  // UI thread only
bool g_toast_whole = false;      // the one there stays its whole time
struct WaitingToast {
  std::string text;
  float seconds;
  bool whole;
  bool edge;
};
std::vector<WaitingToast> g_toasts_waiting;  // UI thread only

// --- Portal check -------------------------------------------------------------------------------

// The game's EMagicMomentReason values the check tells apart.
constexpr uint32_t kReasonTooManyCharacters = 1;
constexpr uint32_t kReasonTooManyItems = 2;
// Ours, not the game's: a vehicle where the game takes none (Imaginators' story). It is the one to take off.
constexpr uint32_t kReasonVehicle = 100;

// What is on the emulated portal: one entry per player's Skylander (both halves of a swapper),
// then every other figure (the item, the sidekick, figures placed some other way).
struct PortalEntry {
  enum class Kind { kSkylander, kItem, kSidekick } kind = Kind::kSkylander;
  std::vector<int> slots;
  std::vector<const SkylanderInfo*> figures;  // null for a figure the catalog doesn't know
  std::optional<uint32_t> player;              // whose Skylander
  std::optional<portal::TrapContents> trap;    // a trap's villain, as the portal has it now
  bool remove = false;
};

std::vector<PortalEntry> PortalEntries() {
  std::vector<PortalEntry> entries;
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return entries;
  std::vector<bool> seen(portal::kMaxFigures, false);
  for (uint32_t u = 0; u < g_player_slots.size(); ++u) {
    PortalEntry entry;
    entry.player = u;
    for (int slot : g_player_slots[u]) {
      if (slot < 0 || slot >= portal::kMaxFigures || seen[slot] || !software->HasFigure(slot)) {
        continue;
      }
      entry.slots.push_back(slot);
      entry.figures.push_back(FigureIn(slot));
      seen[slot] = true;
    }
    if (!entry.slots.empty()) entries.push_back(std::move(entry));
  }
  for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
    if (seen[slot] || !software->HasFigure(slot)) continue;
    PortalEntry entry;
    const SkylanderInfo* sky = FigureIn(slot);
    if (IsItem(sky) || IsItemSlot(slot)) {
      entry.kind = PortalEntry::Kind::kItem;
    } else if (IsCompanion(sky) || IsSidekickSlot(slot)) {
      entry.kind = PortalEntry::Kind::kSidekick;
      // A trap: who it holds now (the game writes a catch into it while it is on the portal).
      if (const auto data = software->Figure(slot)) entry.trap = portal::ReadTrapVillain(*data);
    }
    entry.slots.push_back(slot);
    entry.figures.push_back(sky);
    entries.push_back(std::move(entry));
  }
  return entries;
}

// What an entry is called on the screen, a crystal by its Imaginator's own name; for the log the catalog's name (the
// player's own names stay out of reports).
std::string EntryName(const PortalEntry& e, bool for_log = false) {
  std::vector<const SkylanderInfo*> known;
  for (const SkylanderInfo* sky : e.figures) {
    if (sky) known.push_back(sky);
  }
  std::string name = known.empty() ? std::string("?") : for_log ? ComboName(known) : ShownComboName(known);
  // A trap with who it holds (TrapTeamRecomp #17).
  if (e.trap) name += texts::Colon() + TrapVillainText(*e.trap);
  return name;
}

// Opens when the game shows its portal error and stays until the player continues or closes it:
// everything on the portal, what there is too much of marked, A marks a figure to take off,
// Continue takes the marked ones off.
class PortalCheckDialog final : public rex::ui::ImGuiDialog {
 public:
  PortalCheckDialog(rex::ui::ImGuiDrawer* drawer, uint32_t reason, std::function<void()> on_done)
      : ImGuiDialog(drawer), reason_(reason), on_done_(std::move(on_done)) {
    menu_input::SetMenuOpen(true);
    menu_input::SetMenuCloser([this] { Close(); });
    entries_ = PortalEntries();
    for (size_t i = 0; i < entries_.size(); ++i) {
      if (TooMany(entries_[i])) {
        cursor_ = i;
        break;
      }
    }
    // One clear answer: the vehicle is marked already, the cursor waits on Continue.
    if (reason_ == kReasonVehicle) {
      for (PortalEntry& e : entries_) e.remove = e.kind == PortalEntry::Kind::kSidekick;
      cursor_ = entries_.size();
    }
    std::string list;
    for (const PortalEntry& e : entries_) list += (list.empty() ? "" : ", ") + EntryName(e, true);
    REXLOG_INFO("Portal check: the game reports a problem with the figures (reason {}); on the "
                "portal: {}",
                reason_, list);
  }

  ~PortalCheckDialog() override {
    if (!done_) menu_input::SetMenuOpen(false);
  }

  void Close() {
    if (done_) return;
    done_ = true;
    menu_input::SetMenuOpen(false);
    if (on_done_) on_done_();
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (done_) return;
    SetScale(io.DisplaySize.y / 1080.0f);
    HandleInput(ReadActions());
    if (done_) return;
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    if (first_frame_) {
      ImGui::SetNextWindowFocus();
      first_frame_ = false;
    }
    ImGui::Begin("##portal_check", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int first_vertex = dl->VtxBuffer.Size;
    Draw(dl, io.DisplaySize);
    FadeVertices(dl, first_vertex,
                 std::chrono::duration<float>(Clock::now() - open_time_).count() / 0.15f);
    ImGui::End();
  }

 private:
  size_t Count(PortalEntry::Kind kind) const {
    return size_t(std::count_if(entries_.begin(), entries_.end(),
                                [&](const PortalEntry& e) { return e.kind == kind; }));
  }

  // One sidekick and one item at a time; a Skylander nobody plays, and for "too many Skylanders"
  // every one, is for the player to look at.
  bool TooMany(const PortalEntry& e) const {
    switch (e.kind) {
      case PortalEntry::Kind::kItem: return Count(PortalEntry::Kind::kItem) > 1;
      case PortalEntry::Kind::kSidekick:
        return reason_ == kReasonVehicle || Count(PortalEntry::Kind::kSidekick) > 1;
      default: return reason_ != kReasonVehicle && (!e.player || reason_ == kReasonTooManyCharacters);
    }
  }

  std::string KindOf(const PortalEntry& e) const {
    char text[64];
    std::string kind;
    switch (e.kind) {
      case PortalEntry::Kind::kItem:
        kind = !e.figures.empty() && IsAdventurePack(e.figures.front()) ? AdventurePackName()
                                                                        : T(Text::kCheckItem);
        break;
      case PortalEntry::Kind::kSidekick:
        kind = GameCompanionKind() == CompanionKind::kTrap      ? T(Text::kTrap)
               : GameCompanionKind() == CompanionKind::kVehicle ? T(Text::kVehicle)
                                                                : T(Text::kCheckSidekick);
        break;
      default:
        if (!e.player) {
          kind = T(Text::kCheckStraySkylander);
        } else {
          std::snprintf(text, sizeof(text), T(Text::kCheckPlayerSkylander), *e.player + 1);
          kind = text;
        }
        break;
    }
    if (!e.slots.empty() && IsRealPortalCopy(e.slots[0])) {
      kind += std::string(" \xC2\xB7 ") + T(Text::kCheckRealPortal);
    }
    return kind;
  }

  Actions ReadActions() {
    Actions actions;
    bool released = true;
    for (const menu_input::ConnectedDevice& device : menu_input::ConnectedDevices()) {
      if (!device.pollable || device.guest) continue;  // the co-op guest steers none of the host's screens
      const auto pad = menu_input::ReadPad(device.id);
      if (!pad) continue;
      PadReader& reader = pads_[uint64_t(device.id)];
      released = released && reader.Released(*pad);
      const Actions read = reader.Read(*pad);
      if (!waiting_for_release_) Merge(actions, read);
    }
    if (waiting_for_release_) {
      if (released) waiting_for_release_ = false;
      return {};
    }
    Merge(actions, ReadKeyboard());
    return actions;
  }

  void HandleInput(const Actions& a) {
    const size_t rows = entries_.size() + 1;  // the figures, then Continue
    if (a.up) cursor_ = (cursor_ + rows - 1) % rows;
    if (a.down) cursor_ = (cursor_ + 1) % rows;
    if (a.back) {
      REXLOG_INFO("Portal check: closed without changes");
      Close();
      return;
    }
    if (a.accept) Choose(cursor_);
  }

  void Choose(size_t row) {
    if (row < entries_.size()) {
      // A figure standing on the real portal only leaves by lifting the toy off: taking its copy
      // off here left the toy unseen until it was lifted and put back (TrapTeamRecomp #22).
      if (!entries_[row].slots.empty() && IsRealPortalCopy(entries_[row].slots[0])) {
        ShowToast(T(Text::kRealStays), 3.5f);
        return;
      }
      entries_[row].remove = !entries_[row].remove;
      return;
    }
    // Continue: the marked figures leave the portal, so the game sees them go.
    for (const PortalEntry& e : entries_) {
      if (!e.remove) continue;
      for (int slot : e.slots) {
        RemoveFigureFromSlot(slot);
        if (slot == g_item_slot) g_item_slot = -1;
        if (slot == g_sidekick_slot) g_sidekick_slot = -1;
        for (int& vehicle : g_vehicle_slots) {
          if (slot == vehicle) vehicle = -1;
        }
        for (auto& slots : g_player_slots) {
          slots.erase(std::remove(slots.begin(), slots.end(), slot), slots.end());
        }
      }
      REXLOG_INFO("Portal check: took off {}", EntryName(e, true));
    }
    FirstVehicleForAll();
    Close();
  }

  // An adventure pack among the items: the game counts it with them ("Zu viele Spielzeuge auf
  // dem Portal of Power" in Spyro's Adventure for a magic item and a location piece).
  bool PackAmongItems() const {
    return std::any_of(entries_.begin(), entries_.end(), [](const PortalEntry& e) {
      return e.kind == PortalEntry::Kind::kItem && !e.figures.empty() &&
             IsAdventurePack(e.figures.front());
    });
  }

  // The title for "too many items" names what there is too much of, so a game without sidekicks
  // (Spyro's Adventure) never mentions them; both only when both are doubled, or when the game
  // complains and a sidekick is on the portal but nothing looks doubled here.
  const char* ItemsTitle() const {
    const size_t items = Count(PortalEntry::Kind::kItem);
    const size_t sidekicks = Count(PortalEntry::Kind::kSidekick);
    if (sidekicks > 1 && items <= 1) return T(Text::kCheckTitleSidekicks);
    if (sidekicks <= 1 && (items > 1 || sidekicks == 0)) {
      return T(items > 1 && PackAmongItems() ? Text::kCheckTitleToys : Text::kCheckTitleMagicItems);
    }
    return T(Text::kCheckTitleItems);
  }

  void Draw(ImDrawList* dl, ImVec2 size) {
    dl->AddRectFilled({0, 0}, size, Rgba(6, 10, 30, 150));
    const float row_h = S(84), gap = S(10);
    std::vector<std::string> notes;
    char text[96];
    if (GameCompanionKind() == CompanionKind::kSidekick && Count(PortalEntry::Kind::kSidekick) > 1) {
      std::snprintf(text, sizeof(text), T(Text::kCheckSidekicks),
                    unsigned(Count(PortalEntry::Kind::kSidekick)));
      notes.push_back(text);
    }
    if (Count(PortalEntry::Kind::kItem) > 1) {
      std::snprintf(text, sizeof(text), T(PackAmongItems() ? Text::kCheckToys : Text::kCheckItems),
                    unsigned(Count(PortalEntry::Kind::kItem)));
      notes.push_back(text);
    }
    if (reason_ == kReasonTooManyCharacters) {
      std::snprintf(text, sizeof(text), T(Text::kCheckSkylanders),
                    unsigned(Count(PortalEntry::Kind::kSkylander)));
      notes.push_back(text);
    }
    const float w = std::min(S(1000), size.x - S(80));
    const float list_top = S(150) + float(notes.size()) * S(32);
    const float h = std::min(size.y - S(60), list_top + float(entries_.size() + 1) * (row_h + gap) +
                                                  S(96));
    const ImVec2 a{(size.x - w) / 2, (size.y - h) / 2}, b{a.x + w, a.y + h};
    DrawPanel(dl, a, b);
    const char* title = reason_ == kReasonTooManyCharacters ? T(Text::kCheckTitleSkylanders)
                        : reason_ == kReasonTooManyItems    ? ItemsTitle()
                                                            : T(Text::kCheckTitleOther);
    OutlinedLabel(dl, TitleFont(), S(36), {a.x + S(36), a.y + S(26)}, kGold, title, S(2));
    Label(dl, BoldFont(), S(21), {a.x + S(36), a.y + S(86)}, kDim, T(Text::kCheckHint), w - S(72));
    float y = a.y + S(124);
    for (const std::string& note : notes) {
      Label(dl, BoldFont(), S(21), {a.x + S(36), y}, Rgba(255, 150, 70), note, w - S(72));
      y += S(32);
    }
    y = a.y + list_top;
    for (size_t i = 0; i <= entries_.size(); ++i) {
      const ImVec2 r0{a.x + S(36), y}, r1{b.x - S(36), y + row_h};
      if (r1.y > b.y - S(70)) break;
      const bool active = i == cursor_;
      if (ImGui::IsMouseHoveringRect(r0, r1)) {
        const ImGuiIO& io = ImGui::GetIO();
        if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) cursor_ = i;
        if (ImGui::IsMouseClicked(0)) {
          Choose(i);
          if (done_) return;
        }
      }
      if (i == entries_.size()) {
        // Continue.
        dl->AddRectFilled(r0, r1, active ? kGold : Rgba(255, 255, 255, 26), S(16));
        const char* go = T(Text::kCheckContinue);
        const ImVec2 ts = TextSize(TitleFont(), S(28), go);
        Label(dl, TitleFont(), S(28), {(r0.x + r1.x - ts.x) / 2, (r0.y + r1.y - ts.y) / 2},
              active ? kInk : kWhite, go);
        break;
      }
      const PortalEntry& e = entries_[i];
      DrawListRow(dl, r0, r1, active);
      const float pic = row_h - S(16);
      DrawFigurePicture(dl, {r0.x + S(10), r0.y + S(8)}, {r0.x + S(10) + pic, r0.y + S(8) + pic},
                        e.figures.empty() ? nullptr : e.figures[0], S(10));
      const float tx = r0.x + S(24) + pic;
      Label(dl, BoldFont(), S(24), {tx, r0.y + S(12)}, kWhite, EntryName(e));
      Label(dl, BoldFont(), S(18), {tx, r0.y + S(46)}, kDim, KindOf(e));
      float px = r1.x - S(16);
      const char* state = e.remove ? T(Text::kCheckOff) : T(Text::kCheckStays);
      px -= PillWidth(state, 17);
      Pill(dl, {px, r0.y + S(26)}, state, e.remove ? kBackRed : Rgba(255, 255, 255, 40), kWhite, 17);
      if (TooMany(e) && reason_ != kReasonVehicle) {
        const char* warn = T(Text::kCheckTooMany);
        px -= PillWidth(warn, 17) + S(10);
        Pill(dl, {px, r0.y + S(26)}, warn, Rgba(230, 120, 40), kWhite, 17);
      }
      y += row_h + gap;
    }
    float x = a.x + S(36);
    const float fy = b.y - S(56);
    const bool on_continue = cursor_ >= entries_.size();
    x += Hint(dl, {x, fy}, "A", kAcceptGreen,
              on_continue ? T(Text::kCheckContinue) : T(Text::kCheckToggle), true, "Enter");
    Hint(dl, {x, fy}, "B", kBackRed, T(Text::kClose), true, "Esc");
  }

  uint32_t reason_;
  std::function<void()> on_done_;
  std::vector<PortalEntry> entries_;
  size_t cursor_ = 0;
  bool done_ = false;
  bool first_frame_ = true;
  bool waiting_for_release_ = true;
  Clock::time_point open_time_ = Clock::now();
  std::unordered_map<uint64_t, PadReader> pads_;  // by device
};

std::unique_ptr<PortalCheckDialog> g_check;  // UI thread only

// The portal overview (SwapForceRecomp #70; Back + Y, F5): everything on the emulated portal as
// cards above a big Portal of Power. A takes the chosen one off at once, without the portal menu,
// so no Skylander is lifted (a trap taken off through the menu had the game introduce the
// Skylander again). B or the buttons again close it. Taking off a player's Skylander closes it:
// the game asks for one, and the portal menu comes up as usual. The game stands still meanwhile, so
// it belongs to who opened it, as the portal menu does: nobody else moves, takes off or closes.
class PortalOverviewDialog final : public rex::ui::ImGuiDialog {
 public:
  PortalOverviewDialog(rex::ui::ImGuiDrawer* drawer, std::function<void()> on_done, DeviceId device, uint32_t user,
                       bool from_keyboard)
      : ImGuiDialog(drawer), on_done_(std::move(on_done)), device_(device), user_(user), keyboard_(from_keyboard) {
    menu_input::SetMenuOpen(true);
    menu_input::SetMenuCloser([this] { Close(); });
    menu_input::SetMenuSteeredBy(user_, device_, keyboard_ || menu_input::KeyboardUser() == user_);
    entries_ = PortalEntries();
    // The game holds still while the overview is open (the owner, 2026-10-25): its next frame
    // waits until the overview closes (rexglue-sdk frame_gate.h).
    held_ = GameMayStop();
    if (held_) HoldGame();
    REXLOG_INFO("Portal overview: opened by player {}, {} figure(s) on the portal, game {}", PlayerIndexOfUser(user_) + 1,
                entries_.size(), held_ ? "paused" : "plays on");
  }

  ~PortalOverviewDialog() override {
    if (!done_) menu_input::SetMenuOpen(false);
    Release();
  }

  void Close() {
    if (done_) return;
    done_ = true;
    Release();
    menu_input::SetMenuOpen(false);
    if (on_done_) on_done_();
  }

 private:
  void Release() {
    if (held_) LetGameGo();
    held_ = false;
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (done_) return;
    if (guard_.Closes("Portal overview", PlayerIndexOfUser(user_), keyboard_)) {
      Close();
      return;
    }
    const QuietMouse quiet_mouse(io, !menu_input::KeyboardSteersMenu());
    SetScale(io.DisplaySize.y / 1080.0f);
    HandleInput(ReadActions());
    if (done_) return;
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    if (first_frame_) {
      ImGui::SetNextWindowFocus();
      first_frame_ = false;
    }
    ImGui::Begin("##portal_overview", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int first_vertex = dl->VtxBuffer.Size;
    Draw(dl, io.DisplaySize);
    FadeVertices(dl, first_vertex,
                 std::chrono::duration<float>(Clock::now() - open_time_).count() / 0.15f);
    ImGui::End();
  }

 private:
  // What a card is: whose Skylander, a trap / vehicle / sidekick, a magic item or adventure pack.
  static std::string KindOf(const PortalEntry& e) {
    char text[64];
    switch (e.kind) {
      case PortalEntry::Kind::kItem:
        return !e.figures.empty() && IsAdventurePack(e.figures.front()) ? AdventurePackName()
                                                                        : T(Text::kCheckItem);
      case PortalEntry::Kind::kSidekick:
        switch (GameCompanionKind()) {
          case CompanionKind::kTrap: return T(Text::kTrap);
          case CompanionKind::kVehicle: return T(Text::kVehicle);
          default: return T(Text::kCheckSidekick);
        }
      default:
        if (!e.player) return T(Text::kCheckStraySkylander);
        std::snprintf(text, sizeof(text), T(Text::kCheckPlayerSkylander), *e.player + 1);
        return text;
    }
  }

  Actions ReadActions() {
    Actions actions;
    bool released = true;
    for (const DeviceId id : menu_input::MenuPads(user_, device_)) {
      if (menu_input::IsDeviceGuest(id)) continue;  // the co-op guest steers none of the host's screens
      const auto pad = menu_input::ReadPad(id);
      if (!pad) continue;
      PadReader& reader = pads_[uint64_t(id)];
      released = released && reader.Released(*pad);
      const Actions read = reader.Read(*pad);
      if (!waiting_for_release_) Merge(actions, read);
    }
    if (waiting_for_release_) {
      if (released && !ImGui::IsKeyDown(ImGuiKey_F5)) waiting_for_release_ = false;
      return {};
    }
    // The overview's own buttons again close it: F5, and Y (Back + Y opened it).
    if (menu_input::KeyboardSteersMenu()) {
      Merge(actions, ReadKeyboard());
      if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) actions.back = true;
    }
    return actions;
  }

  void HandleInput(const Actions& a) {
    const size_t n = entries_.size();
    if (n && (a.left || a.up)) cursor_ = (cursor_ + n - 1) % n;
    if (n && (a.right || a.down)) cursor_ = (cursor_ + 1) % n;
    if (a.back || a.take_off) {
      REXLOG_INFO("Portal overview: closed");
      Close();
      return;
    }
    if (a.accept && n) TakeOff(cursor_);
  }

  void TakeOff(size_t index) {
    const PortalEntry e = entries_[index];
    // What the game still has for it is written first. For that the game has to run, so the overview closes then.
    if (!AfterSave(e.slots, EntryName(e, true), [e, uids = UidsOn(e.slots)] { TakeOffEntry(e, uids); })) {
      Close();
      return;
    }
    entries_.erase(entries_.begin() + std::ptrdiff_t(index));
    if (cursor_ >= entries_.size() && cursor_ > 0) --cursor_;
    // A player's Skylander or vehicle gone: the game asks for one and the portal menu takes over.
    // The overview holds the game still, so it closes for that (left open, the game couldn't ask,
    // and the next A took the Skylander off as well; the owner, 2026-10-25).
    if ((e.kind == PortalEntry::Kind::kSkylander && e.player) ||
        (e.kind == PortalEntry::Kind::kSidekick && GameCompanionKind() == CompanionKind::kVehicle)) {
      Close();
    }
  }

  static void TakeOffEntry(const PortalEntry& e, const std::vector<uint32_t>& uids) {
    if (UidsOn(e.slots) != uids) return;  // swapped or taken off meanwhile
    for (int slot : e.slots) {
      RemoveFigureFromSlot(slot);
      if (slot == g_item_slot) g_item_slot = -1;
      if (slot == g_sidekick_slot) g_sidekick_slot = -1;
      for (int& vehicle : g_vehicle_slots) {
        if (slot == vehicle) vehicle = -1;
      }
      for (auto& slots : g_player_slots) {
        slots.erase(std::remove(slots.begin(), slots.end(), slot), slots.end());
      }
    }
    FirstVehicleForAll();
    const std::string name = EntryName(e);
    REXLOG_INFO("Portal overview: took off {}", EntryName(e, true));
    char text[160];
    std::snprintf(text, sizeof(text), T(Text::kOverviewTook), name.c_str());
    ShowToast(text);
  }

  // The new look: the figures as round pictures in the light of the stone portal.
  void DrawOnStone(ImDrawList* dl, ImVec2 size) {
    const MenuPage page = DrawMenuPage(dl, size.x, size.y, T(Text::kOverviewTitle), S(1500));
    const float width = page.b.x - page.a.x, cx = (page.a.x + page.b.x) / 2;
    Label(dl, BoldFont(), S(21), {page.a.x + S(2), page.a.y - S(16)}, kDim, T(Text::kOverviewHint), width);
    const SkylanderInfo* chosen =
        cursor_ < entries_.size() && !entries_[cursor_].figures.empty() ? entries_[cursor_].figures[0] : nullptr;
    const ImU32 light = chosen ? ElementColor(ElementOf(*chosen), 1.25f, 255) : Rgba(150, 190, 240);
    const float pr = S(270);
    const ImVec2 c{cx, page.b.y - pr * kStonePortalBelow - S(30)};
    DrawStonePortal(dl, c, pr, light, false, Element::kNone, !menu_draw::Animated());
    DrawStonePortal(dl, c, pr, light, true, Element::kNone, !menu_draw::Animated());
    if (entries_.empty()) {
      const char* none = T(Text::kOverviewEmpty);
      OutlinedLabel(dl, BoldFont(), S(28), {cx - TextSize(BoldFont(), S(28), none).x / 2, page.a.y + S(190)}, kWhite, none,
                    S(1.5f));
    }
    const float step = std::min(S(250), width / std::max(1.0f, float(entries_.size()))), r = step * 0.37f;
    const float y = page.a.y + S(60) + S(250) * 0.37f;
    for (size_t i = 0; i < entries_.size(); ++i) {
      const PortalEntry& e = entries_[i];
      const ImVec2 f{cx + (float(i) - float(entries_.size() - 1) / 2) * step, y};
      if (ImGui::IsMouseHoveringRect({f.x - step / 2, f.y - r}, {f.x + step / 2, f.y + r + S(70)})) {
        const ImGuiIO& io = ImGui::GetIO();
        if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) cursor_ = i;
        if (ImGui::IsMouseClicked(0)) {
          cursor_ = i;
          TakeOff(i);
          return;  // the list changed
        }
      }
      const bool active = i == cursor_;
      const SkylanderInfo* sky = e.figures.empty() ? nullptr : e.figures[0];
      if (active) {
        dl->AddCircleFilled(f, r + S(13), Rgba(255, 203, 61, 46), 64);
        dl->AddCircleFilled(f, r + S(6), kGold, 64);
      }
      dl->AddCircleFilled(f, r, ElementColor(sky ? ElementOf(*sky) : Element::kNone, 0.42f), 64);
      DrawFigurePicture(dl, {f.x - r, f.y - r}, {f.x + r, f.y + r}, sky, r);
      const auto line = [&](const std::string& text, float size, float at, ImU32 colour) {
        const float tw = TextSize(BoldFont(), size, text).x, fit = std::min(size, size * (step - S(12)) / std::max(1.0f, tw));
        OutlinedLabel(dl, BoldFont(), fit, {f.x - tw * fit / size / 2, at}, colour, text, S(1.5f));
      };
      line(EntryName(e), S(24), f.y + r + S(18), active ? kGold : kWhite);
      line(KindOf(e), S(18), f.y + r + S(50), kDim);
    }
    float x = page.hints.x;
    const int first_hint = dl->VtxBuffer.Size;
    if (guard_.Offers()) x += Hint(dl, {x, page.hints.y}, "B", kBackRed, T(Text::kHoldToClose), true, "B");
    if (!entries_.empty()) x += Hint(dl, {x, page.hints.y}, "A", kAcceptGreen, T(Text::kTakeOff), true, "Enter");
    x += Hint(dl, {x, page.hints.y}, "B", kBackRed, T(Text::kClose), true, "Esc");
    CentreHints(dl, page, first_hint, x);
  }

  void Draw(ImDrawList* dl, ImVec2 size) {
    if (NewLook()) {
      DrawOnStone(dl, size);
      return;
    }
    dl->AddRectFilled({0, 0}, size, Rgba(6, 10, 30, 150));
    const float w = std::min(S(1400), size.x - S(80));
    const float h = std::min(S(860), size.y - S(60));
    const ImVec2 a{(size.x - w) / 2, (size.y - h) / 2}, b{a.x + w, a.y + h};
    DrawPanel(dl, a, b);
    OutlinedLabel(dl, TitleFont(), S(38), {a.x + S(36), a.y + S(26)}, kGold, T(Text::kOverviewTitle), S(2));
    Label(dl, BoldFont(), S(21), {a.x + S(36), a.y + S(88)}, kDim, T(Text::kOverviewHint), w - S(72));

    // The portal, lit in the chosen figure's element colour.
    const SkylanderInfo* chosen =
        cursor_ < entries_.size() && !entries_[cursor_].figures.empty() ? entries_[cursor_].figures[0] : nullptr;
    const Element element = chosen ? ElementOf(*chosen) : Element::kNone;
    const float portal_w = std::min(S(620), w * 0.55f);
    const ImVec2 portal_c{(a.x + b.x) / 2, b.y - S(150)};
    DrawPortalOfPower(dl, portal_c, portal_w, ElementColor(element, 1.0f, 255));

    // The figures as cards above it.
    if (entries_.empty()) {
      const char* none = T(Text::kOverviewEmpty);
      const ImVec2 ts = TextSize(BoldFont(), S(28), none);
      Label(dl, BoldFont(), S(28), {(a.x + b.x - ts.x) / 2, a.y + S(260)}, kWhite, none);
    }
    const float gap = S(22);
    float card_w = S(210), card_h = S(270);
    const float avail = w - S(72);
    const float n = float(entries_.size());
    if (n * card_w + (n - 1) * gap > avail) card_w = (avail - (n - 1) * gap) / std::max(1.0f, n);
    float x = (a.x + b.x) / 2 - (n * card_w + (n - 1) * gap) / 2;
    // Standing just above the portal's back rim, not high up in the air (the owner, 2026-10-25).
    const float y = std::max(a.y + S(140), portal_c.y - portal_w * 0.15f - card_h + S(10));
    for (size_t i = 0; i < entries_.size(); ++i) {
      const PortalEntry& e = entries_[i];
      const ImVec2 c0{x, y}, c1{x + card_w, y + card_h};
      if (ImGui::IsMouseHoveringRect(c0, c1)) {
        const ImGuiIO& io = ImGui::GetIO();
        if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) cursor_ = i;
        if (ImGui::IsMouseClicked(0)) {
          cursor_ = i;
          TakeOff(i);
          return;  // the list changed
        }
      }
      const bool active = i == cursor_;
      const SkylanderInfo* sky = e.figures.empty() ? nullptr : e.figures[0];
      const Element el = sky ? ElementOf(*sky) : Element::kNone;
      dl->AddRectFilled(c0, c1, active ? ElementColor(el, 0.55f, 245) : ElementColor(el, 0.28f, 225), S(16));
      dl->AddRect(c0, c1, active ? kGold : Rgba(255, 255, 255, 50), S(16), 0, active ? S(3) : S(1.5f));
      const float pic = std::min(card_w - S(28), S(150));
      DrawFigurePicture(dl, {(c0.x + c1.x - pic) / 2, c0.y + S(16)}, {(c0.x + c1.x + pic) / 2, c0.y + S(16) + pic}, sky,
                        S(12));
      const std::string name = EntryName(e);
      Label(dl, BoldFont(), S(20), {c0.x + S(12), c0.y + S(28) + pic}, kWhite, name, card_w - S(24));
      Label(dl, BoldFont(), S(16), {c0.x + S(12), c1.y - S(30)}, kDim, KindOf(e), card_w - S(24));
      x += card_w + gap;
    }

    float hx = a.x + S(36);
    const float hy = b.y - S(56);
    if (guard_.Offers()) hx += Hint(dl, {hx, hy}, "B", kBackRed, T(Text::kHoldToClose), true, "B");
    if (!entries_.empty()) hx += Hint(dl, {hx, hy}, "A", kAcceptGreen, T(Text::kTakeOff), true, "Enter");
    Hint(dl, {hx, hy}, "B", kBackRed, T(Text::kClose), true, "Esc");
  }

  std::function<void()> on_done_;
  std::vector<PortalEntry> entries_;
  size_t cursor_ = 0;
  bool done_ = false;
  bool held_ = false;  // the game stands still for this overview (HoldGame)
  const DeviceId device_;  // what opened it, and the player (guest user index)
  const uint32_t user_;
  const bool keyboard_;  // F5
  MenuGuard guard_;
  bool first_frame_ = true;
  bool waiting_for_release_ = true;
  Clock::time_point open_time_ = Clock::now();
  std::unordered_map<uint64_t, PadReader> pads_;  // by device
};

std::unique_ptr<PortalOverviewDialog> g_overview;  // UI thread only

void CloseOverviewIfOpen() {
  if (!g_overview) return;
  REXLOG_INFO("Portal overview: closed for the portal menu");
  g_overview->Close();
}

void ShowPortalOverview(DeviceId device, uint32_t user, bool keyboard) {
  if (g_overview || g_check || g_menu || !g_drawer || menu_input::MenuOpen() || !GetSoftwarePortal()) return;
  g_overview = std::make_unique<PortalOverviewDialog>(
      g_drawer, [] { g_app_context->CallInUIThreadDeferred([] { g_overview.reset(); }); }, device, user, keyboard);
}

// `toast` goes, unless another one is there already, and the next that waits comes. UI thread, not inside a drawing.
void EndToast(const Toast* toast) {
  if (!toast || g_toast.get() != toast) return;
  g_toast.reset();
  if (g_toasts_waiting.empty()) return;
  WaitingToast next = std::move(g_toasts_waiting.front());
  g_toasts_waiting.erase(g_toasts_waiting.begin());
  ShowToast(std::move(next.text), next.seconds, next.whole, next.edge);
}

void ShowToast(std::string text, float seconds, bool whole, bool edge) {
  if (!g_drawer || !g_app_context) return;
  if (g_toast && g_toast_whole) {
    // Behind it only the newest of the others, as on the screen.
    std::erase_if(g_toasts_waiting, [](const WaitingToast& waiting) { return !waiting.whole; });
    g_toasts_waiting.push_back({std::move(text), seconds, whole, edge});
    return;
  }
  g_toast_whole = whole;
  g_toast = std::make_unique<Toast>(g_drawer, std::move(text), [] {
    g_app_context->CallInUIThreadDeferred([toast = g_toast.get()] { EndToast(toast); });
  }, seconds, edge);
}

}  // namespace

bool CaptureGamePicture(int& width, int& height, std::vector<uint8_t>& rgba) {
  rex::ui::Presenter* presenter = g_immediate_drawer ? g_immediate_drawer->presenter() : nullptr;
  rex::ui::RawImage image;
  if (!presenter || !presenter->CaptureGuestOutput(image) || !image.width || !image.height) return false;
  width = int(image.width);
  height = int(image.height);
  rgba.resize(size_t(width) * height * 4);
  for (int y = 0; y < height; ++y) {
    const uint8_t* src = image.data.data() + size_t(y) * image.stride;
    uint8_t* dst = rgba.data() + size_t(y) * width * 4;
    for (int x = 0; x < width; ++x) {
      dst[x * 4 + 0] = src[x * 4 + 0];
      dst[x * 4 + 1] = src[x * 4 + 1];
      dst[x * 4 + 2] = src[x * 4 + 2];
      dst[x * 4 + 3] = 255;  // R8 G8 B8 X8
    }
  }
  return true;
}

#ifdef REX_PRESENTER_SMALL_CAPTURE  // an SDK from before it: no last seconds
bool HasSmallGamePictures() { return true; }

bool StartSmallGamePicture(int max_width) {
  rex::ui::Presenter* presenter = g_immediate_drawer ? g_immediate_drawer->presenter() : nullptr;
  return presenter && presenter->StartSmallCapture(uint32_t(max_width));
}

bool TakeSmallGamePicture(int& width, int& height, std::vector<uint8_t>& rgba) {
  rex::ui::Presenter* presenter = g_immediate_drawer ? g_immediate_drawer->presenter() : nullptr;
  rex::ui::RawImage image;
  if (!presenter || !presenter->TakeSmallCapture(image)) return false;
  width = int(image.width);
  height = int(image.height);
  rgba = std::move(image.data);  // four bytes a pixel without gaps, as asked for
  return true;
}
#else
bool HasSmallGamePictures() { return false; }
bool StartSmallGamePicture(int) { return false; }
bool TakeSmallGamePicture(int&, int&, std::vector<uint8_t>&) { return false; }
#endif

std::string PortalFiguresText() {
  std::string text;
  auto add = [&](const std::string& part) { text += (text.empty() ? "" : ", ") + part; };
  portal::SoftwarePortal* software = GetSoftwarePortal();
  for (int slot = 0; software && slot < portal::kMaxFigures; ++slot) {
    const SkylanderInfo* sky = software->HasFigure(slot) ? FigureIn(slot) : nullptr;
    if (!sky) continue;
    // Whose it is when the menu put it there (figures put on some other way have no player).
    std::string who;
    for (uint32_t user = 0; user < g_player_slots.size(); ++user) {
      const auto& slots = g_player_slots[user];
      if (std::find(slots.begin(), slots.end(), slot) != slots.end()) who = " (player " + std::to_string(user + 1) + ")";
    }
    if (IsItemSlot(slot)) who = " (item)";
    add(FigureName(*sky) + who);
  }
  return text;
}

void ShowPortalToast(std::string text, bool edge) { ShowToast(std::move(text), 2.4f, false, edge); }

void PostPortalToast(const char* en, const char* de, float seconds, bool whole) {
  if (!g_app_context || !en || !de) return;
  std::string text = texts::Pick(menu_draw::GermanText(), en, de);
  g_app_context->CallInUIThreadDeferred([text, seconds, whole] { ShowToast(text, seconds, whole); });
}

void PostPortalToast(const char* en, const char* de, std::initializer_list<std::string> values, float seconds) {
  if (!g_app_context || !en || !de) return;
  std::string text = texts::Fill(texts::Pick(menu_draw::GermanText(), en, de), values);
  g_app_context->CallInUIThreadDeferred([text, seconds] { ShowToast(text, seconds); });
}

bool NotePortalDriverUnusable(const char* driver) {
  if (!g_app_context || driver == nullptr) return false;
  const std::string name = driver;
  g_app_context->CallInUIThreadDeferred([name] {
    ShowToast(menu_draw::GermanText()
                  ? "Das Spiel kann den Treiber des Portals nicht nutzen (" + name + ").\n"
                        "W\xC3\xA4hl in Zadig WinUSB f\xC3\xBCr das Portal."
                  : texts::T("The game can't use the portal's driver (") + name + texts::T(").\n"
                        "In Zadig, choose WinUSB for the portal."),
              10.0f);
  });
  return true;
}

void NoteRealToyLeftOut(const std::string& name) {
  if (!g_app_context) return;
  g_app_context->CallInUIThreadDeferred([name] {
    ShowToast(menu_draw::GermanText()
                  ? name + " steht schon \xC3\xBC" "ber das Men\xC3\xBC auf dem Portal.\n"
                           "Nimm die Figur dort runter, dann stell sie neu auf."
                  : name + texts::T(" is already on the portal through the menu.\n"
                           "Take it off there, then put the toy on again."),
              7.0f);
  });
}

void NoteRealToySave(const std::string& name, bool saved) {
  if (!g_app_context) return;
  g_app_context->CallInUIThreadDeferred([name, saved] {
    const bool german = menu_draw::GermanText();
    if (saved) {
      ShowToast(name + (german ? ": Der letzte Spielstand ist jetzt auf der Figur." : texts::T(": the last save is on the toy now.")),
                5.0f);
    } else {
      ShowToast(name + (german ? ": Der letzte Spielstand ist noch nicht auf der Figur.\nLass sie stehen oder stell sie wieder auf."
                               : texts::T(": the last save isn't on the toy yet.\nLeave it on the portal, or put it back.")),
                7.0f);
    }
  });
}

namespace {
std::mutex g_failing_mutex;
std::set<std::string> g_failing;  // figure files whose last save failed; under g_failing_mutex
}  // namespace

bool FigureSaveFailing(const std::filesystem::path& file) {
  std::lock_guard<std::mutex> lock(g_failing_mutex);
  return !g_failing.empty() && g_failing.count(PathUtf8(file)) != 0;
}

void NoteFigureChangedElsewhere(const std::filesystem::path& file) {
  if (!g_app_context) return;
  const std::string name = PathUtf8(file.stem());
  g_app_context->CallInUIThreadDeferred([name] {
    ShowToast(menu_draw::GermanText()
                  ? "\xE2\x80\x9E" + name + "\xE2\x80\x9C wurde auch au\xC3\x9F" "erhalb dieses Spiels ge\xC3\xA4ndert. L\xC3\xA4uft ein "
                        "zweites Spiel damit?\nNichts ist verloren: Der andere Stand liegt bei den Sicherungen der Figur "
                        "(Portal-Men\xC3\xBC > Details > Y)."
                  : "\"" + name + texts::T("\" was also changed outside this game. Is a second game using it?\n"
                        "Nothing is lost: the other version is in the figure's backups (portal menu > Details > Y)."),
              12.0f, true);
  });
}

void NoteFigureSave(const std::filesystem::path& file, portal::SaveFailure failure) {
  const std::string key = PathUtf8(file);
  {
    std::lock_guard<std::mutex> lock(g_failing_mutex);
    // Told once each: that it fails, and that it is saved after all.
    if (failure == portal::SaveFailure::kNone ? g_failing.erase(key) == 0 : !g_failing.insert(key).second) return;
  }
  if (!g_app_context) return;
  const std::string name = PathUtf8(file.stem());
  g_app_context->CallInUIThreadDeferred([name, failure] {
    const bool german = menu_draw::GermanText();
    if (failure == portal::SaveFailure::kNone) {
      ShowToast(german ? "\xE2\x80\x9E" + name + "\xE2\x80\x9C ist jetzt gespeichert." : "\"" + name + texts::T("\" is saved now."), 5.0f);
      return;
    }
    const char* why = "";
    switch (failure) {
      case portal::SaveFailure::kFull:
        why = german ? "die Festplatte ist voll" : texts::T("the disk is full");
        break;
      case portal::SaveFailure::kReadOnly:
        why = german ? "die Datei ist schreibgesch\xC3\xBCtzt" : texts::T("the file is read-only");
        break;
      case portal::SaveFailure::kInUse:
        why = german ? "ein anderes Programm benutzt die Datei" : texts::T("another program is using the file");
        break;
      default:
#ifdef _WIN32
        why = german ? "Windows sperrt den Ordner (Ransomware-Schutz?)"
                     : texts::T("Windows blocks the folder (ransomware protection?)");
#else
        why = german ? "das Spiel darf nicht in den Ordner schreiben" : texts::T("the game isn't allowed to write into its folder");
#endif
        break;
    }
    ShowToast(german ? "\xE2\x80\x9E" + name + "\xE2\x80\x9C wird nicht gespeichert: " + why
                     : "\"" + name + texts::T("\" isn't saved: ") + why,
              9.0f);
  });
}

bool TellSharedNotesDamaged() {
  if (!g_app_context || !g_drawer) return false;
  g_app_context->CallInUIThreadDeferred([] {
    ShowToast(menu_draw::GermanText()
                  ? "Geteilter Fortschritt pausiert: shared_progress.txt im Figurenordner ist besch\xC3\xA4" "digt. L\xC3\xB6sch die Datei, "
                    "dann wird wieder geteilt. Aus einer Sicherung geholte Figuren teilen dann auch wieder."
                  : texts::T("Shared progress is paused: shared_progress.txt in the figures folder is damaged. Delete it and sharing "
                    "starts again, also for figures you restored from a backup."),
              12.0f);
  });
  return true;
}

ImTextureID menu_draw::GameArtTexture(const std::string& key) { return ArtTexture(key); }

std::shared_ptr<const FigureImage> menu_draw::GameArtImage(const std::string& key) {
  ArtImageProvider provider;
  {
    std::lock_guard lock(g_provider_mutex);
    provider = g_art_provider;
  }
  return provider ? provider(key) : nullptr;
}

// menu_parts.h
std::string_view menu_draw::ElementWord(portal::Element element) { return ElementLabel(element); }

void menu_draw::DrawElementMark(ImDrawList* dl, ImVec2 c, float r, portal::Element element) {
  DrawElementBadge(dl, c, r, element);
}

void menu_draw::DrawCoin(ImDrawList* dl, ImVec2 c, float r) { DrawGoldCoin(dl, c, r); }

void menu_draw::DrawShards(ImDrawList* dl, ImVec2 c, float r) {
  constexpr int kShrink = 4;
  if (!g_immediate_drawer) return;
  if (!g_light_shards_tried) {
    g_light_shards_tried = true;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (DecodePng(kLightShardsPng, sizeof(kLightShardsPng), w, h, rgba)) {
      // Next to a number it is drawn at a fifth of its size, where a linear filter leaves most of it out: averaged for that.
      const int sw = w / kShrink, sh = h / kShrink;
      std::vector<uint8_t> shrunk(size_t(sw) * size_t(sh) * 4);
      for (int y = 0; y < sh; ++y) {
        for (int x = 0; x < sw; ++x) {
          uint32_t sum[4] = {};  // the colours weighted by their alpha
          for (int i = 0; i < kShrink * kShrink; ++i) {
            const uint8_t* p = &rgba[(size_t(y * kShrink + i / kShrink) * size_t(w) + size_t(x * kShrink + i % kShrink)) * 4];
            for (int k = 0; k < 3; ++k) sum[k] += uint32_t(p[k]) * p[3];
            sum[3] += p[3];
          }
          uint8_t* to = &shrunk[(size_t(y) * size_t(sw) + size_t(x)) * 4];
          for (int k = 0; k < 3; ++k) to[k] = sum[3] ? uint8_t(sum[k] / sum[3]) : 0;
          to[3] = uint8_t(sum[3] / (kShrink * kShrink));
        }
      }
      const auto make = [](int width, int height, const uint8_t* data) {
        return g_immediate_drawer->CreateTexture(uint32_t(width), uint32_t(height), rex::ui::ImmediateTextureFilter::kLinear, false,
                                                 data);
      };
      g_light_shards = make(w, h, rgba.data());
      g_light_shards_small = make(sw, sh, shrunk.data());
      g_light_shards_aspect = float(w) / float(h);
    }
    if (!g_light_shards) REXLOG_WARN("Menus: the Light Shards' picture couldn't be made");
  }
  // A little larger than the coin: the crystals fill less of their square than a circle.
  const float half = r * 1.15f, wide = half * g_light_shards_aspect;
  const auto& texture = g_light_shards_small && half <= 24 ? g_light_shards_small : g_light_shards;
  if (!texture) return;
  dl->AddImage(reinterpret_cast<ImTextureID>(texture.get()), {c.x - wide, c.y - half}, {c.x + wide, c.y + half});
}

void menu_draw::DrawRoundPicture(ImDrawList* dl, ImVec2 c, float r, const portal::SkylanderInfo* sky) {
  DrawFigurePicture(dl, {c.x - r, c.y - r}, {c.x + r, c.y + r}, sky, r);
}

const portal::SkylanderInfo* menu_draw::FigureOfCharacter(const std::string& name) {
  static std::unordered_map<std::string, const SkylanderInfo*> known;  // asked every frame; UI thread
  const auto [it, is_new] = known.try_emplace(name, nullptr);
  if (!is_new) return it->second;
  for (const SkylanderInfo& sky : portal::AllSkylanders()) {
    if (portal::CharacterName(sky) == name && portal::run::IsRunCharacter(sky)) return it->second = &sky;
    if (portal::run::PackOf(sky) == name) return it->second = &sky;  // the run's shop has adventure packs too
  }
  return nullptr;
}

bool menu_draw::HoldGameStill() {
  if (!GameMayStop()) return false;
  HoldGame();
  return true;
}

void menu_draw::ReleaseGameStill() { LetGameGo(); }

ImTextureID menu_draw::FigurePictureTexture(uint16_t id, uint16_t variant) {
  return FigureTexture(portal::FindSkylander(id, variant));
}

ImTextureID menu_draw::MenuFrameTexture(ImVec2& size) {
  size = {};
  if (!g_immediate_drawer) return ImTextureID{};
  if (!g_menu_frame && !g_menu_frame_tried) {
    g_menu_frame_tried = true;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (DecodePng(kMenuFramePng, sizeof(kMenuFramePng), w, h, rgba)) {
      g_menu_frame = g_immediate_drawer->CreateTexture(uint32_t(w), uint32_t(h),
                                                       rex::ui::ImmediateTextureFilter::kLinear, false, rgba.data());
      g_menu_frame_size = {float(w), float(h)};
    }
    if (!g_menu_frame) REXLOG_WARN("Menus: the stone frame couldn't be made; the gold rim stays");
  }
  if (!g_menu_frame) return ImTextureID{};
  size = g_menu_frame_size;
  return reinterpret_cast<ImTextureID>(g_menu_frame.get());
}

ImTextureID menu_draw::ResolutionStepsTexture() {
  if (!g_immediate_drawer) return ImTextureID{};
  if (!g_resolution_steps && !g_resolution_steps_tried) {
    g_resolution_steps_tried = true;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (DecodePng(kResolutionStepsPng, sizeof(kResolutionStepsPng), w, h, rgba)) {
      g_resolution_steps = g_immediate_drawer->CreateTexture(uint32_t(w), uint32_t(h),
                                                             rex::ui::ImmediateTextureFilter::kLinear, false, rgba.data());
    }
  }
  return reinterpret_cast<ImTextureID>(g_resolution_steps.get());
}

bool menu_draw::NewLook() { return !REXCVAR_GET(portal_menu_classic); }
bool menu_draw::Animated() { return REXCVAR_GET(portal_menu_animations); }

namespace {

bool DrawSymbol(ImDrawList* dl, ImVec2 c, float r, Symbol symbol, ImU32 col) {
  constexpr int kLarge = 128, kSmall = 48, kCount = 6;
  if (!g_immediate_drawer) return false;
  if (!g_menu_symbols && !g_menu_symbols_tried) {
    g_menu_symbols_tried = true;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (DecodePng(kMenuSymbolsPng, sizeof(kMenuSymbolsPng), w, h, rgba) && w == kLarge * kCount && h == kLarge + kSmall) {
      g_menu_symbols = g_immediate_drawer->CreateTexture(uint32_t(w), uint32_t(h),
                                                         rex::ui::ImmediateTextureFilter::kLinear, false, rgba.data());
    }
    if (!g_menu_symbols) REXLOG_WARN("Menus: the symbols' picture couldn't be made; drawn ones instead");
  }
  if (!g_menu_symbols) return false;
  // The small row up to its own size and a bit, so a small symbol isn't shrunk to a third and flickers.
  const bool tiny = 2 * r <= float(kSmall) * 1.25f;
  const float cell = float(tiny ? kSmall : kLarge), top = tiny ? float(kLarge) : 0.0f;
  const float w = float(kLarge * kCount), h = float(kLarge + kSmall), i = float(int(symbol));
  dl->AddImage(reinterpret_cast<ImTextureID>(g_menu_symbols.get()), {c.x - r, c.y - r}, {c.x + r, c.y + r},
               {i * cell / w, top / h}, {(i + 1) * cell / w, (top + cell) / h}, col);
  return true;
}

}  // namespace

ImTextureID menu_draw::MenuBarTexture(ImVec2& size) {
  size = {};
  if (!g_immediate_drawer) return ImTextureID{};
  if (!g_menu_bar && !g_menu_bar_tried) {
    g_menu_bar_tried = true;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (DecodePng(kMenuBarPng, sizeof(kMenuBarPng), w, h, rgba)) {
      g_menu_bar = g_immediate_drawer->CreateTexture(uint32_t(w), uint32_t(h), rex::ui::ImmediateTextureFilter::kLinear,
                                                     false, rgba.data());
      g_menu_bar_size = {float(w), float(h)};
    }
    if (!g_menu_bar) REXLOG_WARN("Menus: the button bar's picture couldn't be made; a plain bar instead");
  }
  if (!g_menu_bar) return ImTextureID{};
  size = g_menu_bar_size;
  return reinterpret_cast<ImTextureID>(g_menu_bar.get());
}

namespace {

// Whether the player has a Skylander on the emulated portal that isn't out of health (the same
// figures LiftPlayer would take off).
bool PlayerHasFreshSkylander(uint32_t user) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return false;
  const auto& slots = g_player_slots[user];
  for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
    if (!software->HasFigure(slot) || IsExtraSlot(slot)) continue;
    const SkylanderInfo* sky = FigureIn(slot);
    if (!sky || IsItem(sky) || IsCompanion(sky) || IsTired(sky)) continue;
    const bool mine = std::find(slots.begin(), slots.end(), slot) != slots.end() ||
                      (user == 0 && !OwnedByOther(slot, user));
    if (mine) return true;
  }
  return false;
}

// The first player with a Skylander on and no vehicle, when each has their own (a race); nobody when all have one.
std::optional<uint32_t> PlayerWithoutVehicle() {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software || !OwnVehicles()) return std::nullopt;
  for (uint32_t user = 0; user < g_vehicle_slots.size(); ++user) {
    const int slot = g_vehicle_slots[user];
    if ((slot < 0 || !software->HasFigure(slot)) && PlayerHasFreshSkylander(user)) return user;
  }
  return std::nullopt;
}

// Whom the menu was opened for at the game's last request for a vehicle. UI thread only.
uint32_t g_asked_for_vehicle = 0;

// How long the game must keep asking although the player's Skylander is on the portal.
constexpr auto kAutoOpenWithFigureDelay = std::chrono::milliseconds(1500);

void OpenAutoMenu(uint32_t user) {
  if (CoopGuestGone(user)) return;  // nobody is there to pick one
  // The player's controller steers it; without one, the keyboard.
  const auto device = menu_input::DeviceForUser(user);
  OpenMenu(device ? device->id : DeviceId::kInvalid, user, !device || device->keyboard, true);
}

}  // namespace

void SetPromptBox(bool (*up)(), float bottom) { menu_draw::SetWishBarsBelow(up, bottom); }

bool PortalMenuOpensByItself() {
  return REXCVAR_GET(portal_menu_auto_open) && GetSoftwarePortal() && !RealPortalConnected();
}

void AutoOpenPortalMenu(uint32_t user) {
  if (!g_app_context || user >= rex::input::kMaxGuestUsers) return;
  if (LeaveForGoneGuest(user, LeaveButton())) return;  // a co-op guest who left: nobody is there to pick one
  g_app_context->CallInUIThread([user] {
    // Opened with the button for this player and waiting for the game's portal screen: here it is.
    if (g_menu) {
      if (g_menu->user() == user) {
        g_menu->Reveal();
      } else {
        g_asked_meanwhile = {user, g_auto_open_generation.load()};
      }
      return;
    }
    // With a real portal plugged in the player puts real figures on; the menu opens by hand.
  if (!REXCVAR_GET(portal_menu_auto_open) || !GetSoftwarePortal() || RealPortalConnected()) return;
    // The player's Skylander already on the portal (put on before the game asked, or left on):
    // the game is in its prompt state for a moment only (about 0.1 s in Imaginators) and then
    // loads it. Opening now lifted the figure while it loaded, the game asked again, and so on
    // (seen 2026-10-26 with a figure on from the start). So the menu waits; if the game still
    // asks after that (it didn't take the figure), it opens as usual. A trap or vehicle request
    // keeps the Skylander on anyway.
    if (!CompanionRequest() && PlayerHasFreshSkylander(user)) {
      const uint32_t generation = g_auto_open_generation.load();
      std::thread([user, generation] {
        std::this_thread::sleep_for(kAutoOpenWithFigureDelay);
        if (!g_app_context || g_auto_open_generation.load() != generation) return;
        g_app_context->CallInUIThread([user, generation] {
          if (g_menu || g_auto_open_generation.load() != generation) return;
          // With a real portal plugged in the player puts real figures on; the menu opens by hand.
  if (!REXCVAR_GET(portal_menu_auto_open) || !GetSoftwarePortal() || RealPortalConnected()) return;
          REXLOG_INFO("Portal menu: the game still asks player {} although a Skylander is on", user + 1);
          OpenAutoMenu(user);
        });
      }).detach();
      return;
    }
    OpenAutoMenu(user);
  });
}

void AutoOpenPortalMenuForCompanion(uint32_t user, portal::Element element) {
  {
    std::lock_guard lock(g_request_mutex);
    g_companion_request = element;
    g_companion_terrain.clear();
  }
  AutoOpenPortalMenu(user);
}

void AutoOpenPortalMenuForVehicle(uint32_t user, int terrain, portal::Element element) {
  {
    std::lock_guard lock(g_request_mutex);
    g_companion_request = element;
    g_companion_terrain = terrain == 1 ? "vehicle:land" : terrain == 2 ? "vehicle:sky" : terrain == 3 ? "vehicle:sea" : "";
  }
  if (!g_app_context) return;
  g_app_context->CallInUIThread([user] {
    // Always player 1's until 2026-12-27: in a race of two the pick for player 2 took player 1's vehicle off.
    g_asked_for_vehicle = PlayerWithoutVehicle().value_or(user);
    AutoOpenPortalMenu(g_asked_for_vehicle);
  });
}

void AskNextPlayerForVehicle(int terrain, portal::Element element) {
  if (!g_app_context) return;
  g_app_context->CallInUIThread([terrain, element] {
    if (g_menu) return;
    const auto next = PlayerWithoutVehicle();
    // The same player again: closed the menu without one, or their vehicle is still on its way.
    if (!next || *next == g_asked_for_vehicle) return;
    REXLOG_INFO("Portal menu: player {} still needs a vehicle", PlayerIndexOfUser(*next) + 1);
    AutoOpenPortalMenuForVehicle(*next, terrain, element);
  });
}

void SetOneVehicleForAll(bool one) {
  if (!g_app_context) {
    g_one_vehicle.store(one);
    return;
  }
  g_app_context->CallInUIThread([one] {
    if (g_one_vehicle.exchange(one) != one) VehiclesFollowTheMode();
  });
}

void PlayerSkylanderTired(uint32_t user, std::chrono::milliseconds on_for) {
  if (!g_app_context || user >= rex::input::kMaxGuestUsers) return;
  g_app_context->CallInUIThread([user, on_for] {
    FollowTiredLevel();  // the mark is this level's
    bool saved_half = false;  // this fall was a Swapper's second chance: its other half fell with it, not after it
    // Also one that was on from the start: no menu put it there, so it is in no player's list.
    for (int slot : PlayerSkylanderSlots(user)) {
      const SkylanderInfo* sky = FigureIn(slot);
      if (!sky) continue;
      if (portal::SoftwarePortal* software = GetSoftwarePortal();
          on_for.count() > 0 && software && !software->FigureOnFor(slot, on_for)) {
        REXLOG_INFO("Portal menu: {} was put on just now, so it isn't the one that fell (not marked)", FigureName(*sky));
        continue;
      }
      const uint32_t key = Key(*sky);
      std::erase_if(g_tired_checks, [&](const TiredCheck& check) { return check.key == key; });
      if (g_tired.insert(key).second) {
        REXLOG_INFO("Portal menu: {} is out of health for this level (marked)", FigureName(*sky));
      }
      // Its level from the figure as it stands on the portal now.
      uint32_t level = 0;
      if (portal::SoftwarePortal* software = GetSoftwarePortal()) {
        if (const auto data = software->Figure(slot)) {
          if (const auto stats = portal::ParseFigureStats(*data)) level = stats->level;
        }
      }
      const std::string name = run::FallName(*sky);
      // The game says it again while the same one lies there; a game that tells the fall itself (on_for) doesn't, so there
      // the next one counts, also after the level was started again.
      if (on_for.count() == 0 && g_saved_here.contains(key)) continue;
      const bool half = portal::GetSwapperHalf(*sky) != SwapperHalf::kNone;
      if (saved_half && half) {
        g_saved_here.insert(key);
        continue;
      }
      const run::FellHow how = run::Fell(*sky, CurrentLevelName(), level);
      if (how == run::FellHow::kNot) continue;
      char line[256];
      std::snprintf(line, sizeof(line),
                    how == run::FellHow::kSaved      ? run_way_text::kSaved.In(German())
                    : how == run::FellHow::kGoneHere ? run_way_text::kFellHere.In(German())
                                                     : T(Text::kFell),
                    name.c_str());
      if (how == run::FellHow::kSaved) {
        g_saved_here.insert(key);
        saved_half = half;
        ShowToast(line, 6.0f);
        continue;
      }
      const run::Standing now = run::CurrentStanding();
      const char* over = now.lost_here ? run_way_text::kLostHere.In(German()) : T(Text::kRunLost);
      // Nobody left, but a choice waits or the shop can sell somebody: that isn't the end, and nothing else says so.
      const bool alone = !now.lost && now.alive.empty();
      std::string says = line;
      if (now.lost || alone) says += std::string("\n") + (now.lost ? over : run_way_text::kNobodyLeft.In(German()));
      ShowToast(std::move(says), now.lost || alone ? 9.0f : 5.0f, now.lost || alone);
    }
  });
}

void OnlySkylanderTired() {
  if (!g_app_context) return;
  g_app_context->CallInUIThread([] {
    std::optional<uint32_t> only;
    for (uint32_t user = 0; user < rex::input::kMaxGuestUsers; ++user) {
      if (PlayerSkylanderSlots(user).empty()) continue;
      if (only) {
        REXLOG_INFO("Portal menu: a Skylander is out of health, but several players have one: not marked");
        return;
      }
      only = user;
    }
    if (!only) return;
    PlayerSkylanderTired(*only);
    AutoOpenPortalMenu(*only);
  });
}

// Writes the last portrait; waited for before the next one and when the game closes. UI thread.
static struct PortraitThread {
  std::thread thread;
  void Wait() {
    if (thread.joinable()) thread.join();
  }
  ~PortraitThread() { Wait(); }
} g_portrait_thread;

void KeepImaginatorPicture(uint32_t user, int width, int height, std::vector<uint8_t> rgba) {
  if (!g_app_context || user >= rex::input::kMaxGuestUsers || width <= 0 || height <= 0 ||
      rgba.size() < size_t(width) * height * 4) {
    return;
  }
  g_app_context->CallInUIThread([user, width, height, rgba = std::move(rgba)]() mutable {
    portal::SoftwarePortal* software = GetSoftwarePortal();
    if (!software) return;
    for (int slot : PlayerSkylanderSlots(user)) {
      const SkylanderInfo* sky = FigureIn(slot);
      if (!sky || sky->category != "Creation Crystals") continue;
      const auto data = software->Figure(slot);
      const uint32_t uid = data ? portal::RealPortalBridge::UidOf(*data) : 0;
      if (!uid) continue;
      sky = CrystalEntry(sky, uid);  // a file made since the last look through the folder has the catalog's entry
      // Written on a thread of its own: a PNG takes some 20 ms, a frame has less.
      g_portrait_thread.Wait();
      g_portrait_thread.thread = std::thread([path = portal::GameImaginatorPicture(FiguresDir(), uid), sky, user, width, height,
                   rgba = std::move(rgba)] {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        if (!WritePng(path, width, height, rgba.data())) {
          REXLOG_WARN("Portal menu: an Imaginator's portrait couldn't be written");
          return;
        }
        // No name and no number in the log: the Imaginator is the player's own.
        REXLOG_INFO("Portal menu: kept the portrait of player {}'s Imaginator", user + 1);
        if (!g_app_context) return;
        g_app_context->CallInUIThread([path, sky] {
          // On its card without a new look through the folder, unless the player put a picture of their own there.
          const auto held = g_imaginator_pictures.find(sky);
          if (held != g_imaginator_pictures.end() && held->second.file != path) return;
          std::error_code time_ec;
          g_imaginator_pictures[sky] = {path, std::filesystem::last_write_time(path, time_ec)};
        });
      });
      return;
    }
  });
}

// For tests: an input script's `tired <player 1-4>` marks that player's Skylander as out of health,
// as the game's own signal does (the games tell it at different moments, hard to bring about).
static struct TiredCommand {
  TiredCommand() {
    dev::RegisterScriptCommand("tired", [](const std::string& args) {
      const int player = std::atoi(args.c_str());
      if (player >= 1 && player <= int(rex::input::kMaxGuestUsers)) PlayerSkylanderTired(uint32_t(player - 1));
    });
  }
} g_tired_command;

// For tests: `finished <level> [<stars> <all stars>]` tells a run that the level was finished, as the games do at its end.
static struct FinishedCommand {
  FinishedCommand() {
    dev::RegisterScriptCommand("finished", [](const std::string& args) {
      std::istringstream words(args);
      std::string level;
      uint32_t stars = 0, all = 0;
      words >> level >> stars >> all;
      if (!level.empty()) LevelFinished(level, stars, all);
    });
  }
} g_finished_command;

// For tests: `mouse <x> <y> [click|double]` moves the menus' mouse there (0 to 1 across the window) and clicks once or
// twice, without the real one: only the menus see it. From a little beside it, so the menus take it as moved.
static struct MouseCommand {
  MouseCommand() {
    dev::RegisterScriptCommand("mouse", [](const std::string& args) {
      std::istringstream words(args);
      float x = -1, y = -1;
      std::string click;
      if (!(words >> x >> y) || x < 0 || x > 1 || y < 0 || y > 1 || !g_app_context) {
        REXLOG_ERROR("Input script: mouse {}: two numbers from 0 to 1", args);
        return;
      }
      words >> click;
      const auto step = [](float to_x, float to_y, bool down, int ms = 120) {
        g_app_context->CallInUIThread([to_x, to_y, down] {
          if (!g_drawer) return;
          ImGuiIO& io = g_drawer->GetIO();
          io.MousePos = {to_x * io.DisplaySize.x, to_y * io.DisplaySize.y};
          io.MouseDown[0] = down;
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
      };
      step(x + (x > 0.5f ? -0.03f : 0.03f), y, false);
      step(x, y, false);
      if (click == "click") {
        step(x, y, true);
        step(x, y, false);
      } else if (click == "double") {
        for (const bool down : {true, false, true, false}) step(x, y, down, 60);
      }
      REXLOG_INFO("Input script: mouse {}", args);
    });
  }
} g_mouse_command;

void CompanionRequestNoticed() {
  std::lock_guard lock(g_request_mutex);
  if (g_companion_request) return;
  g_companion_request = Element::kNone;
  g_companion_terrain.clear();
}

void CompanionRequestEnded() {
  {
    std::lock_guard lock(g_request_mutex);
    if (!g_companion_request) return;
    g_companion_request.reset();
    g_companion_terrain.clear();
  }
  CloseAutoOpenedPortalMenu();
}

void AutoOpenPortalMenuForPlayerWithoutFigure() {
  if (!g_app_context) return;
  g_app_context->CallInUIThread([] {
    if (!GetSoftwarePortal()) return;
    // Past a player whose Skylander is on and has health left, also player 1's that was on from the start (no menu put
    // it there, so it is in no list: the menu came up for player 1 when player 2 joined, 2026-12-23), and only to a
    // player with a controller, who can have joined.
    uint32_t user = 0;
    while (user + 1 < g_player_slots.size() && PlayerHasFreshSkylander(user) && menu_input::DeviceForUser(user + 1)) {
      ++user;
    }
    AutoOpenPortalMenu(user);
  });
}

namespace {

// The figures of every player for PlayerOfToy (portal/hybrid/toy_gate.h), without the one in `slot`. Only slots given to
// them: PlayerSkylanderSlots calls every other figure player 1's, also one from a friend's linked copy of the game.
portal::FiguresOn FiguresOfPlayers(int slot = -1) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  portal::FiguresOn on(g_player_slots.size());
  for (size_t u = 0; software && u < on.size(); ++u) {
    for (int s : g_player_slots[u]) {
      if (s == slot || !software->HasFigure(s)) continue;
      const SkylanderInfo* sky = FigureIn(s);
      on[u].push_back(sky ? portal::GetSwapperHalf(*sky) : SwapperHalf::kNone);
    }
  }
  return on;
}

// Nobody but player 1 plays here: no other player has a controller or a Skylander, no friend is connected. With a second
// controller plugged in a toy can be the second player's, who joins with it (unless it is set to "Not playing").
bool PlaysAlone() {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  for (uint32_t user = 1; user < g_player_slots.size(); ++user) {
    if (menu_input::LocalDevicePlaysAs(user)) return false;
    for (const int slot : g_player_slots[user]) {
      // A slot that was this player's can hold an item from the real portal by now.
      const SkylanderInfo* sky = software && software->HasFigure(slot) ? FigureIn(slot) : nullptr;
      if (sky && !StandsBeside(*sky)) return false;
    }
  }
  return std::ranges::none_of(menu_input::ConnectedDevices(), &menu_input::ConnectedDevice::guest);
}

// The slots of a lone player's figures from the menu that a toy takes the place of, with the menu closed (with it open the
// menu does this). Until 2026-12-26 the toy counted as player 2's there: "too many Skylanders" (Core of Light #323).
std::vector<int> LoneFiguresInTheWay(SwapperHalf half) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  std::vector<int> gone;
  if (!software || g_menu || !PlaysAlone()) return gone;
  std::vector<int> slots;
  std::vector<SwapperHalf> on;
  for (const int slot : OwnSlots(0)) {
    const SkylanderInfo* sky = software->HasFigure(slot) && !IsRealPortalCopy(slot) ? FigureIn(slot) : nullptr;
    if (!sky || StandsBeside(*sky)) continue;
    slots.push_back(slot);
    on.push_back(portal::GetSwapperHalf(*sky));
  }
  for (const size_t i : portal::InTheWay(half, on)) gone.push_back(slots[i]);
  return gone;
}

std::optional<uint32_t> WishFor(const SkylanderInfo& sky, uint32_t uid);

// The run's rules for the toys on the real portal (portal/hybrid/toy_gate.h): the menu's own for its figures, with its
// messages. UI thread.
portal::ToyGate& RealToyGate() {
  using Lock = portal::ToyGate::Lock;
  static portal::ToyGate gate({
      .extra = [](const SkylanderInfo& sky) { return StandsBeside(sky); },
      .extra_locked = [](const SkylanderInfo& sky,
                         std::string& why) { return run::ExtraLocked(sky) && run::LockedMessage(sky, German(), why); },
      .locked =
          [](const portal::RealToy& toy, const SkylanderInfo& sky, std::string& why) {
            if (!run::Active()) return Lock::kFree;
            if (sky.category == "Creation Crystals") {  // by the class of the Imaginator on it, past the first blocks
              if (!toy.whole) return Lock::kReadAll;
              const std::optional<portal::FigureStats> stats = portal::ParseFigureStats(toy.data);
              return run::CrystalLockedMessage(sky, stats ? &*stats : nullptr, German(), why) ? Lock::kLocked : Lock::kFree;
            }
            if (!run::InThisGame(sky) || !run::LockedMessage(sky, German(), why)) return Lock::kFree;
            if (toy.in_game && run::Fallen(sky)) why.clear();  // just told (PlayerSkylanderTired)
            return Lock::kLocked;
          },
      .rests =
          [](const SkylanderInfo& sky, std::string& why) {
            if (!run::KeepsTiredOut() || !run::InPlay() || !IsTired(&sky)) return false;
            char line[256];
            std::snprintf(line, sizeof(line), T(Text::kTiredStays), ShownName(sky).c_str());
            why = line;
            return true;
          },
      .player =
          [](const SkylanderInfo& sky, const std::vector<portal::ToyTaken>& taken) {
            std::optional<portal::ToyMenu> menu;
            if (g_menu) menu = portal::ToyMenu{g_menu->user(), g_menu->opened_at()};
            // The first toy takes the lone player's Skylander's place, a second one beside it doesn't.
            const bool second = std::ranges::any_of(taken, [](const portal::ToyTaken& t) { return t.player == 0; });
            if (!second && !LoneFiguresInTheWay(portal::GetSwapperHalf(sky)).empty()) return 0u;
            return portal::PlayerOfToy(portal::GetSwapperHalf(sky), FiguresOfPlayers(), taken, menu).value_or(0);
          },
      .asked = [](const portal::RealToy& toy,
                  const SkylanderInfo& sky) { return WishFor(sky, portal::RealPortalBridge::UidOf(toy.data)); },
      .busy =
          [](uint32_t user, const SkylanderInfo& sky) {
            const std::vector<SwapperHalf> on = FiguresOfPlayers()[user];
            return g_menu || (!on.empty() && !portal::LacksHalf(portal::GetSwapperHalf(sky), on));
          },
      .team_full = [](uint32_t user, const SkylanderInfo& lead,
                      std::string& why) { return run::TeamRefuses(user, lead, German(), why); },
      .joined = [](uint32_t user, const SkylanderInfo& lead) { run::Placed(user, lead); },
      .say =
          [](const SkylanderInfo& sky, const std::string& why) {
            ShowToast(why, 3.5f);
            REXLOG_INFO("Portal menu: {} on the real portal stays out of the game (the run's rules)", sky.name);
          },
  });
  return gate;
}

bool SameHalfGoes(uint32_t user, int toy_slot, SwapperHalf half, std::function<bool()> sure);
void MenuFiguresGo(uint32_t user, std::vector<int> gone, std::string what, std::function<bool()> sure);

// A real toy comes in place of a Skylander from the menu that still has progress to be written. With both on the portal
// meanwhile the game shows "too many Skylanders" and stays there also when the first one is gone (Spyro's Adventure,
// 2026-12-26), so the toy waits outside the game, as one held back by a run's rules does. UI thread only.
struct ToyRoom {
  uint32_t user = 0;
  bool menu = false;                     // the open menu takes the Skylander off
  std::optional<Clock::time_point> made;  // else: since when it is off
  Clock::time_point since{};             // as the game has the time: a menu that holds it holds the wait too
  SwapperHalf half = SwapperHalf::kNone;  // the toy
  int round = 0;                         // how often another one was put on meanwhile and had to go too
};
std::map<uint64_t, ToyRoom> g_toy_rooms;  // by placing, while the toy waits
// Whose a toy is that may come in, until it is there: the menu can be closed by then, and its other half can still be on its
// way. By uid; an old one is of a toy that was lifted again.
struct ToyOwner {
  uint32_t user = 0;
  SwapperHalf half = SwapperHalf::kNone;
  Clock::time_point at{};
  bool Holds() const { return Clock::now() - at < std::chrono::seconds(15); }
};
std::map<uint32_t, ToyOwner> g_toy_owners;
std::atomic<bool> g_toy_waits{false};  // the bridge keeps asking (gate_on) while one waits

// Whether the game may have this toy now. The first time it also begins to make room for it.
bool RoomFor(const portal::RealToy& toy) {
  const uint64_t placing = toy.placing;
  if (toy.in_game) {
    g_toy_rooms.erase(placing);
    return true;
  }
  const uint32_t uid = portal::RealPortalBridge::UidOf(toy.data);
  int round = 0;
  if (const auto it = g_toy_rooms.find(placing); it != g_toy_rooms.end()) {
    const ToyRoom& room = it->second;
    const bool over = room.menu ? !g_menu || g_menu->RoomMade() : room.made && Clock::now() - *room.made >= kRoomPause;
    const auto waited = g_game_time.At(Clock::now()) - room.since;
    if (const auto owner = g_toy_owners.find(uid); owner != g_toy_owners.end()) owner->second.at = Clock::now();
    if (!over && waited < portal::SaveWait::kLongest + std::chrono::seconds(2)) return false;
    // While the toy waited the player may have put on another one, with the menu or the quick swap: that one goes too.
    const bool again = over && !room.menu && room.user == 0 && room.round < 3 && !LoneFiguresInTheWay(room.half).empty();
    round = room.round + 1;
    g_toy_rooms.erase(it);
    if (!again) return true;
  }
  const SkylanderInfo* sky = portal::FindSkylander(portal::ReadFigureId(toy.data), portal::ReadFigureVariant(toy.data));
  if (!sky || StandsBeside(*sky) || !GameTakes(*sky)) return true;
  // Its own backup file is on through the menu: the bridge leaves the toy out (Place), so nobody goes off for it.
  if (portal::SoftwarePortal* software = GetSoftwarePortal()) {
    for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
      const auto source = software->Source(slot);
      const auto data = source && !IsRealPortalCopy(slot) ? software->Figure(slot) : std::nullopt;
      if (data && portal::RealPortalBridge::UidOf(*data) == uid && portal::IsRealToyFile(*source, FiguresDir())) return true;
    }
  }
  const SwapperHalf half = portal::GetSwapperHalf(*sky);
  auto wait = [&](uint32_t user, bool menu) {
    g_toy_rooms[placing] = ToyRoom{user, menu, std::nullopt, g_game_time.At(Clock::now()), half, round};
    g_toy_owners[uid] = ToyOwner{user, half, Clock::now()};
  };
  auto tell = [&](uint32_t user) {
    REXLOG_INFO("Portal menu: {} on the real portal waits for player {}'s Skylander to go off", sky->name, user + 1);
    return false;
  };
  // Right before a Skylander goes off for the toy: false when the toy is gone again, then it stays on.
  auto made = [placing] {
    const auto it = g_toy_rooms.find(placing);
    if (it == g_toy_rooms.end()) return false;
    it->second.made = Clock::now();
    return true;
  };
  // Whose it will be, in the order of RealFigureArrived.
  if (const std::optional<uint32_t> wished = WishFor(*sky, uid)) {
    std::vector<int> slots = PlayerSkylanderSlots(*wished);
    std::erase_if(slots, [](int slot) { return IsRealPortalCopy(slot); });
    if (slots.empty()) return true;
    wait(*wished, false);
    AfterSave(slots, "the one before the toy asked for", [user = *wished, slots, uids = UidsOn(slots), made] {
      if (made() && UidsOn(slots) == uids) GuestFiguresStayOff(LiftPlayer(user));
    });
    return tell(*wished);
  }
  std::optional<uint32_t> owner;
  if (run::AnyRule()) owner = RealToyGate().PlayerOf(uid);
  if (g_menu && (!owner || *owner == g_menu->user())) {
    owner = g_menu->user();
    if (g_menu->RealFigurePlaced(half, true)) {
      g_toy_owners[uid] = ToyOwner{*owner, half, Clock::now()};
      if (g_menu->RoomMade()) return true;
      wait(*owner, true);
      return tell(*owner);
    }
  }
  // One toy takes the Skylander's place (or two halves do). A second one that comes meanwhile is somebody else's.
  const bool second = std::ranges::any_of(g_toy_rooms, [&](const auto& other) {
    const SwapperHalf there = other.second.half;
    return other.first != placing && other.second.user == 0 &&
           (half == SwapperHalf::kNone || there == SwapperHalf::kNone || there == half);
  });
  if (!second) {
    if (std::vector<int> gone = LoneFiguresInTheWay(half); !gone.empty()) {
      wait(0, false);
      MenuFiguresGo(0, std::move(gone), "the one before the real one", made);
      return tell(0);
    }
  }
  if (half == SwapperHalf::kNone) {
    if (owner) g_toy_owners[uid] = ToyOwner{*owner, half, Clock::now()};
    return true;
  }
  // The other half of a real swapper may still be outside, after it took the menu's off: this one is the same player's.
  for (const auto& [other, o] : g_toy_owners) {
    if (!owner && other != uid && o.half != SwapperHalf::kNone && o.half != half && o.Holds()) owner = o.user;
  }
  if (!owner) owner = portal::PlayerOfToy(half, FiguresOfPlayers());
  if (!owner) return true;
  wait(*owner, false);
  if (SameHalfGoes(*owner, -1, half, made)) return tell(*owner);
  g_toy_rooms.erase(placing);  // nothing in its place
  return true;
}

// The bridge asks about the toys while a rule holds, with a menu open, while a figure's progress still waits or was
// written just now (LiftWait waits then too), and while a figure from the menu is on, which may have to make room. From the
// bridge's thread.
bool AsksAboutToys() {
  if (run::AnyRule() || g_toy_waits.load() || g_lift_waits.load() > 0 || menu_input::MenuOpen() ||
      portal::GameFigureSaves().AnyUnsaved()) {
    return true;
  }
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return false;
  const auto now = Clock::now();
  for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
    if (const auto written = software->LastWrite(slot); written && now - *written < std::chrono::seconds(1)) return true;
    if (software->HasFigure(slot) && !IsRealPortalCopy(slot)) return true;
  }
  return false;
}

// From the bridge's thread, twice a second while toys stand there: only the newest look is judged.
void JudgeRealToys(const std::vector<portal::RealToy>& toys) {
  static std::mutex mutex;
  static std::vector<portal::RealToy> newest;
  static bool posted = false;
  if (!g_app_context) return;
  {
    std::lock_guard lock(mutex);
    newest = toys;
    if (std::exchange(posted, true)) return;
  }
  g_app_context->CallInUIThread([] {
    std::vector<portal::RealToy> now;
    {
      std::lock_guard lock(mutex);
      now.swap(newest);
      posted = false;
    }
    std::vector<portal::ToyVerdict> answers;
    if (run::AnyRule()) {
      // Before anyone new is judged: who came along into this level.
      for (uint32_t user = 0; user < g_player_slots.size(); ++user) CountForTeam(user, g_player_slots[user]);
      answers = RealToyGate().Judge(now, Clock::now());
    } else {
      for (const portal::RealToy& toy : now) {
        if (toy.ready) answers.push_back({toy.real_slot, toy.placing, portal::ToyAnswer::kIn});
      }
    }
    auto toy_of = [&](uint64_t placing) {
      return std::find_if(now.begin(), now.end(), [&](const portal::RealToy& toy) { return toy.placing == placing; });
    };
    std::erase_if(g_toy_rooms, [&](const auto& room) { return toy_of(room.first) == now.end(); });
    for (portal::ToyVerdict& v : answers) {
      const auto toy = toy_of(v.placing);
      // Not now, but read on meanwhile.
      if (v.answer == portal::ToyAnswer::kIn && toy != now.end() && !RoomFor(*toy)) v.answer = portal::ToyAnswer::kReadAll;
    }
    std::erase_if(g_toy_owners, [](const auto& owner) { return !owner.second.Holds(); });
    g_toy_waits = !g_toy_rooms.empty();
    AnswerRealToys(answers);
  });
}

// The player who asked for the toy in `slot`, whose wish that ends. With another player's menu open only for the very toy or
// version: they may have put on what they just chose.
std::optional<uint32_t> WishFor(const SkylanderInfo& sky, uint32_t uid) {
  if (g_wishes.All().empty()) return std::nullopt;
  const portal::WishedToy toy = portal::WishedToyOf(sky, uid);
  const auto now = Clock::now();
  const std::optional<uint32_t> who = g_wishes.WhoAsked(toy, now);
  return g_wishes.WhoAsked(toy, now, who && g_menu && g_menu->user() != *who);
}
std::optional<uint32_t> TakeWish(int slot, const SkylanderInfo& sky) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  const auto data = software && !g_wishes.All().empty() ? software->Figure(slot) : std::nullopt;
  if (!data) return std::nullopt;
  const portal::WishedToy toy = portal::WishedToyOf(sky, portal::RealPortalBridge::UidOf(*data));
  const auto now = Clock::now();
  const std::optional<uint32_t> who = g_wishes.WhoAsked(toy, now);
  return g_wishes.Arrived(toy, now, who && g_menu && g_menu->user() != *who);
}

// A real swapper half came for this player: the same half they have on from the menu goes off once its progress is written.
// Without it a real swapper beside a menu one left three halves on (the menu closes with the first of the two toys).
// False when there is none. `sure` is asked right before it goes, and it stays when that says no; null: it goes.
bool SameHalfGoes(uint32_t user, int toy_slot, SwapperHalf half, std::function<bool()> sure) {
  std::vector<int> gone;
  for (const int slot : PlayerSkylanderSlots(user)) {
    const SkylanderInfo* sky = slot != toy_slot && !IsRealPortalCopy(slot) ? FigureIn(slot) : nullptr;
    if (sky && portal::GetSwapperHalf(*sky) == half) gone.push_back(slot);
  }
  if (gone.empty()) return false;
  MenuFiguresGo(user, std::move(gone), "the half before the real one", std::move(sure));
  return true;
}

// These figures of the player from the menu go off for a toy once their progress is written, unless `sure` (null: it is)
// says no then.
void MenuFiguresGo(uint32_t user, std::vector<int> gone, std::string what, std::function<bool()> sure) {
  AfterSave(gone, std::move(what), [user, gone, uids = UidsOn(gone), sure = std::move(sure)] {
    if (sure && !sure()) return;
    if (UidsOn(gone) != uids) return;  // swapped or taken off meanwhile
    portal::SoftwarePortal* software = GetSoftwarePortal();
    std::vector<LiftedFigure> lifted;
    for (const int slot : gone) {
      LiftedFigure figure;
      figure.slot = slot;
      figure.path = software->Source(slot);
      figure.data = software->Figure(slot);
      RemoveFigureFromSlot(slot);
      std::erase(g_player_slots[user], slot);
      lifted.push_back(std::move(figure));
    }
    GuestFiguresStayOff(lifted);
    REXLOG_INFO("Portal menu: player {}'s Skylander from the menu goes off for the real one", user + 1);
  });
}

// The last real toy that arrived in each slot, for RealToyOwner: (user + 1) << 16 | its number, 0 without an owner.
std::array<std::atomic<uint32_t>, 16> g_real_toy_owner{};

// hybrid: a figure from the real portal arrived in `slot`. A Skylander belongs to the player who asked for it
// (portal/figure_wish.h), else to the player whose menu is open (the game waits for that player's figure, and the menu
// closes), else to the player with the other half for a swapper half, else to the first player without a figure; with a run
// on, to the one its rules were asked for, unless somebody asked for the toy. Items and sidekicks belong to no one, as from
// the menu.
void RealFigureArrived(int slot) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  const SkylanderInfo* sky = FigureIn(slot);
  if (size_t(slot) < g_real_toy_owner.size()) g_real_toy_owner[size_t(slot)] = 0;
  if (!software || !sky || StandsBeside(*sky)) return;
  const std::optional<uint32_t> wished = TakeWish(slot, *sky);
  std::optional<uint32_t> owner = wished;
  if (const auto data = software->Figure(slot); data) {
    // Whose it is was found before it came in (RoomFor), and the menu may be closed by now.
    const auto known = g_toy_owners.extract(portal::RealPortalBridge::UidOf(*data));
    if (!owner && !known.empty() && known.mapped().Holds()) owner = known.mapped().user;
  }
  if (const auto data = software->Figure(slot); !owner && data && run::AnyRule()) {
    owner = RealToyGate().PlayerOf(portal::RealPortalBridge::UidOf(*data));
  }
  const SwapperHalf half = portal::GetSwapperHalf(*sky);
  const bool usable = GameTakes(*sky);
  bool menu_does_it = false;
  if (g_menu && (!owner || *owner == g_menu->user())) {
    owner = g_menu->user();
    menu_does_it = g_menu->RealFigurePlaced(half, usable);
  }
  if (!owner) {
    const portal::FiguresOn on = FiguresOfPlayers(slot);
    owner = run::AnyRule() ? portal::PlayerOfToy(half, on, {}, std::nullopt) : portal::PlayerOfToy(half, on);
  }
  for (auto& slots : g_player_slots) slots.erase(std::remove(slots.begin(), slots.end(), slot), slots.end());
  if (!owner) return;
  if (size_t(slot) < g_real_toy_owner.size()) g_real_toy_owner[size_t(slot)] = (*owner + 1) << 16 | sky->id;
  // The one they played until now came from the menu: it goes, the toy they asked for is in its place.
  if (wished) GuestFiguresStayOff(LiftPlayer(*wished));
  g_player_slots[*owner].push_back(slot);
  CountForTeam(*owner, g_player_slots[*owner]);
  if (!wished && !menu_does_it && usable && half != SwapperHalf::kNone) SameHalfGoes(*owner, slot, half, nullptr);
  REXLOG_INFO("Portal menu: {} from the real portal is player {}'s{}", sky->name, PlayerIndexOfUser(*owner) + 1, wished ? " (asked for)" : "");
}

}  // namespace

namespace {

std::atomic<int> g_check_players{2};  // SetPortalCheckPlayers

// The Skylanders on the emulated portal, for "too many Skylanders": a player's entry once (its swapper
// halves are one Skylander), every other Skylander figure once, but loose swapper halves by the more
// numerous kind (a top and a bottom make one).
size_t SkylandersOn(const std::vector<PortalEntry>& entries) {
  size_t count = 0, tops = 0, bottoms = 0;
  for (const PortalEntry& e : entries) {
    if (e.kind != PortalEntry::Kind::kSkylander) continue;
    const SkylanderInfo* sky = !e.player && !e.figures.empty() ? e.figures[0] : nullptr;
    const SwapperHalf half = sky ? portal::GetSwapperHalf(*sky) : SwapperHalf::kNone;
    if (half == SwapperHalf::kTop) {
      ++tops;
    } else if (half == SwapperHalf::kBottom) {
      ++bottoms;
    } else {
      ++count;
    }
  }
  return count + std::max(tops, bottoms);
}

}  // namespace

void SetPortalCheckPlayers(int players) { g_check_players.store(std::clamp(players, 1, 4)); }

void ShowPortalCheck(uint32_t reason) {
  if (!g_app_context) return;
  g_app_context->CallInUIThread([reason] {
    if (g_check || g_menu || !g_drawer || menu_input::MenuOpen() || !GetSoftwarePortal()) return;
    // No more Skylanders than players: the game's "too many" screen is the one the next player joins from
    // (its "Press A to join"), and the check's window would take that press (see the header). Said once per
    // count; the game integrations ask again every 8 s while the screen stays, so a figure more opens it.
    if (reason == kReasonTooManyCharacters) {
      static std::pair<size_t, int> told{0, 0};  // UI thread only
      const std::pair<size_t, int> now{SkylandersOn(PortalEntries()), g_check_players.load()};
      if (now.first <= size_t(now.second)) {
        if (now != told) {
          REXLOG_INFO("Portal check: {} Skylanders on the portal for {} players: the game's screen lets the next "
                      "player join, no check over it",
                      now.first, now.second);
        }
        told = now;
        return;
      }
      told = {0, 0};
    }
    g_check = std::make_unique<PortalCheckDialog>(g_drawer, reason, [] {
      g_app_context->CallInUIThreadDeferred([] { g_check.reset(); });
    });
  });
}

void ClosePortalCheck() {
  if (!g_app_context) return;
  g_app_context->CallInUIThread([] {
    if (g_check) g_check->Close();
  });
}

void CloseAutoOpenedPortalMenu() {
  if (!g_app_context) return;
  EndGuestLeave();
  menu_input::EndTaps();
  ++g_auto_open_generation;  // the game stopped asking: a deferred open doesn't come
  g_app_context->CallInUIThread([] {
    g_wanted_back.reset();
    g_wanted_figure.reset();
    if (g_menu && g_menu->auto_opened()) g_menu->Cancel();
  });
}

void PlayerSkylanderWantedBack(uint32_t user) {
  if (!g_app_context || user >= rex::input::kMaxGuestUsers) return;
  g_app_context->CallInUIThread([user] {
    if (g_wanted_back != user) {
      g_wanted_back = user;
      g_wanted_figure = TakenOffSkylander(user);
      ++g_wanted_back_count;
    }
    if (!g_menu) {
      // With a real portal plugged in the player puts real figures on; the menu opens by hand.
  if (!REXCVAR_GET(portal_menu_auto_open) || !GetSoftwarePortal() || RealPortalConnected()) return;
      OpenAutoMenu(user);
    }
    if (g_menu && g_menu->user() == user) g_menu->WantBack(g_wanted_figure);
  });
}

bool PutBackWantedSkylander() {
  if (!g_wanted_back) return false;
  const uint32_t user = *g_wanted_back;
  if (g_menu && g_menu->user() == user) {
    // The menu holds it (WantBack): it goes back as with B.
    g_menu->WantBack(g_wanted_figure);
    if (!g_menu->wants_back()) return false;
    g_menu->Cancel();
    return true;
  }
  if (!g_wanted_figure) return false;
  RestoreLifted(user, {*g_wanted_figure});
  return true;
}

uint32_t WantedBackCount() { return g_wanted_back_count.load(); }

// Who the box of the game names (GemBoxNames), and until when that counts.
static std::mutex g_gem_box_mutex;
static std::string g_gem_box_name;
static std::chrono::steady_clock::time_point g_gem_box_until{};
// The menu's own line about who joined, while it is up, and whom it names. UI thread only.
static const Toast* g_gem_toast = nullptr;
static std::string g_gem_toast_name;
static std::chrono::steady_clock::time_point g_gem_toast_until{};  // a later line can have the same address

void GemBoxNames(std::string_view skylander) {
  {
    std::lock_guard lock(g_gem_box_mutex);
    g_gem_box_name = skylander;
    g_gem_box_until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  }
  if (!g_app_context) return;
  // Trap Team's message comes up a moment after the find was saved: the line is there already and would cover its heading.
  g_app_context->CallInUIThreadDeferred([name = std::string(skylander)] {
    if (!g_gem_toast || g_toast.get() != g_gem_toast || std::chrono::steady_clock::now() >= g_gem_toast_until || (name != g_gem_toast_name && name != kGemBoxAnyone)) return;
    EndToast(std::exchange(g_gem_toast, nullptr));
    std::lock_guard lock(g_gem_box_mutex);
    g_gem_box_name.clear();  // said: the next gem has its own line again
  });
}

// What a run is told once and couldn't take, as its file couldn't be read (portal/late_news.h), and the look at it in every frame
// while something waits. What still waits when the game closes is lost. UI thread only.
static portal::LateNews g_late_news;
class NewsAgain final : public rex::ui::ImGuiDialog {
 public:
  explicit NewsAgain(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO&) override {
    if (done_ || !g_late_news.Again(Clock::now())) return;
    done_ = true;
    // It finishes inside its own OnDraw; destroyed afterwards.
    g_app_context->CallInUIThreadDeferred(&NewsAgain::Clear);
  }

 private:
  static void Clear();
  bool done_ = false;
};
static std::unique_ptr<NewsAgain> g_news_again;
void NewsAgain::Clear() {
  g_news_again.reset();
  if (g_late_news.Waits() && g_drawer) g_news_again = std::make_unique<NewsAgain>(g_drawer);  // told between the two
}

static void ForgetLateNews() { g_late_news.Forget(); }

// `tell` calls the run's function, and returns before it says anything when run::Untold(). UI thread.
static void TellRun(std::function<void()> tell) {
  const bool told = g_late_news.Tell(
      [tell = std::move(tell), nuzlocke = run::Nuzlocke()] {
        if (!run::Active() || run::Nuzlocke() != nuzlocke) return true;  // the other kind of run has a file of its own
        tell();
        return !run::Untold();
      },
      Clock::now());
  if (!told && !g_news_again && g_drawer) g_news_again = std::make_unique<NewsAgain>(g_drawer);
}

// A Skylander's Soul Gem movie opened (soul_gems.h, the game's file thread): in a Soul Gem run, or a
// Nuzlocke run by Soul Gems, it joins, and the player sees so.
static void RunSoulGemFound(const std::string& skylander, bool from_save) {
  if (!g_app_context || !run::Active()) return;
  auto tell = [skylander, from_save]() mutable {
    // Its own Skylander, or a random one (run_gem_random).
    const std::string joins = run::SoulGemFound(skylander, from_save);
    if (run::Untold()) {
      from_save = true;  // found in a level, wherever the player is when it is told again
      return;
    }
    if (run::GemWaits()) {
      ShowToast(German() ? "Der Seelenstein z\xC3\xA4hlt, sobald du dieses Level wieder schaffst."
                         : texts::T("This Soul Gem counts once you finish the level again."),
                5.0f);
    }
    if (joins.empty()) return;
    {
      std::lock_guard lock(g_gem_box_mutex);
      const std::string named = std::exchange(g_gem_box_name, {});
      if ((named == joins || named == kGemBoxAnyone) && std::chrono::steady_clock::now() < g_gem_box_until) return;
    }
    char line[256];
    std::snprintf(line, sizeof(line), T(Text::kSoulGemFound), joins.c_str());
    const Toast* before = g_toast.get();
    ShowToast(line, 4.5f);
    g_gem_toast = g_toast.get() != before ? g_toast.get() : nullptr;  // behind another one it waits
    g_gem_toast_name = joins;
    g_gem_toast_until = std::chrono::steady_clock::now() + std::chrono::milliseconds(4500);
  };
  g_app_context->CallInUIThread([tell = std::move(tell)]() mutable { TellRun(std::move(tell)); });
}

std::string GemJoiner(std::string_view gem) {
  using Clock = std::chrono::steady_clock;
  struct Known {
    std::mutex mutex;
    std::vector<run::GemContent> gems;
    uint32_t seed = 0;
    Clock::time_point asked{};
  };
  static Known known;
  if (!g_app_context || !run::GemsAreRandom()) return {};
  std::lock_guard lock(known.mutex);
  if (const Clock::time_point now = Clock::now(); now - known.asked >= std::chrono::seconds(1)) {
    known.asked = now;
    g_app_context->CallInUIThreadDeferred([] {
      static uint64_t generation = 0;
      uint32_t seed = 0;
      std::vector<run::GemContent> gems = run::GemContents(generation, seed);
      if (gems.empty()) return;
      std::lock_guard inner(known.mutex);
      // A gem found meanwhile: who came out of it stays the answer, in this run.
      for (size_t i = 0; seed == known.seed && i < gems.size() && i < known.gems.size(); ++i) {
        if (gems[i].opened && gems[i].joins.empty()) gems[i].joins = std::move(known.gems[i].joins);
      }
      known.gems = std::move(gems);
      known.seed = seed;
    });
  }
  const std::string key = portal::run::NameKey(gem);
  for (const run::GemContent& content : known.gems) {
    if (portal::run::NameKey(content.gem) == key) return content.joins;
  }
  return {};
}

void KeepSkylanderOnWhileMenuOpen(bool keep) { g_keep_on_open.store(keep); }

void PauseGameWhileMenuOpen(bool pause) { g_pause_with_menu.store(pause); }

void SetOlderSkylanderHint(OlderSkylanderHint hint) { g_older_hint = std::move(hint); }

void SetTitleUpdateMissing(bool missing) { g_title_update_missing = missing; }

void LevelFinished(std::string_view level, uint32_t stars, uint32_t all_stars) {
  if (!g_app_context || !run::Active()) return;
  auto tell = [level = std::string(level), stars, all_stars] {
    const std::vector<std::string> freed = run::LevelFinished(level, stars, all_stars, German());
    if (run::Untold()) return;
    // A choice waits (this level's, or one put off): said again after every level.
    const bool choose = !run::CurrentChoices().offer.empty();
    const uint32_t brought = run::LevelCoins();
    // The shop came with this level and goes with the next one: said behind every message.
    const bool opened = brought > 0 && REXCVAR_GET(run_shop_every) > 1 && run::ShopOpen();
    const std::string shop = opened ? std::string("\n") + run_way_text::kShopOpenNow.In(German()) : std::string();
    if (freed.empty()) {
      if (choose) ShowToast(T(Text::kRunChooseSoon) + shop, 5.0f, true);
      else if (run::OnlyGemsBring()) ShowToast(T(Text::kRunOnlyGems), 5.0f, true);
      else if (brought) ShowToast(run_way_text::LevelShardsText(brought, run::CurrentChoices().coins, opened, German()), 5.0f, true);
      return;
    }
    const std::string names = run_way_text::NameList(freed, German());
    char line[512];
    std::snprintf(line, sizeof(line), T(Text::kLevelFreed), names.c_str());
    ShowToast((choose ? std::string(line) + "\n" + T(Text::kRunChooseSoon) : std::string(line)) + shop, 5.0f, true);
  };
  g_app_context->CallInUIThread([tell = std::move(tell)]() mutable { TellRun(std::move(tell)); });
}

// The slot was saved with these stars (soul_gems.h): the new ones of the run's levels, behind the level's own message.
void RunStarsSaved(std::vector<portal::run::LevelStars> stars) {
  if (!g_app_context) return;
  auto tell = [stars = std::move(stars)] {
    const portal::run::SavedStars got = run::StarsSaved(stars);
    if (run::Untold()) return;
    std::string text = run_way_text::NewStarsText(got.fresh, got.coins, run::CurrentChoices().coins, got.back, German());
    if (got.more) text += (text.empty() ? "" : "\n") + std::string(T(Text::kRunChooseSoon));
    if (!text.empty()) ShowToast(std::move(text), 5.0f);
  };
  g_app_context->CallInUIThread([tell = std::move(tell)]() mutable { TellRun(std::move(tell)); });
}

void SetPortalMenuConfigPath(std::filesystem::path config_path) {
  g_config_path = std::move(config_path);
  OnSoulGem(&RunSoulGemFound);
  OnStarsSaved(&RunStarsSaved);
}

void PortalScreenComing(uint32_t user) {
  if (!g_app_context) return;
  g_app_context->CallInUIThread([user] {
    if (g_menu && g_menu->user() == user) g_menu->RevealSoon();
  });
}

// --- The figure picture cache for the launcher (StartFigurePictureCache) -------------------------

std::atomic<bool> g_picture_cache_stop{false};

namespace {
std::vector<int> SlotsWithFigure() {
  std::vector<int> slots;
  portal::SoftwarePortal* software = GetSoftwarePortal();
  for (int slot = 0; software && slot < portal::kMaxFigures; ++slot) {
    if (software->HasFigure(slot)) slots.push_back(slot);
  }
  return slots;
}
}  // namespace

void AfterFigureSaves(std::string what, std::function<void()> then) {
  if (!g_app_context) return then();  // before there is a menu nothing is on the portal
  g_app_context->CallInUIThread([what = std::move(what), then = std::move(then)]() mutable {
    AfterSave(SlotsWithFigure(), std::move(what), std::move(then));
  });
}

void FinishFigureSaves(bool hurry) {
  if (!GetSoftwarePortal()) return;
  const std::vector<int> slots = SlotsWithFigure();
  // Held by a menu (HoldGame), the game would never get to it. Nothing holds it again: the program ends after this.
  g_game_time.Go(Clock::now());
  rex::system::SetGuestFramesHeld(false);
  LiftWait wait(slots, "closing the game, every figure");
  const auto until = Clock::now() + std::chrono::milliseconds(hurry ? 3000 : 7000);
  while (!wait.Over() && Clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

void ShutdownPortalMenu() {
  // When the game ends by itself; closing its window has done this before (OnWindowCloseRequested), then it does nothing.
  FinishBeforeClosing("the game has ended");
  // Their threads take pictures through the drawer, which goes at the end of this.
  ShutdownLastSeconds();
  ShutdownPictureCheck();
  ShutdownDevOverlay();
  g_picture_cache_stop = true;
  g_portrait_thread.Wait();
  StopItemThread();
  // The windows go before the drawer they take themselves off.
  run::ShutdownShopPage();
  g_overview.reset();
  for (auto& wheel : g_wheels) wheel.reset();
  g_menu.reset();
  g_check.reset();
  g_later_offs.clear();
  g_news_again.reset();
  g_toasts_waiting.clear();
  g_toast.reset();
  g_textures.clear();
  g_large_faces.Clear();
  g_imaginator_textures.clear();
  g_borrowed_pictures.clear();
  g_square_pictures.clear();
  g_own_picture_asked.clear();
  g_replaced_textures.clear();
  g_art_textures.clear();
  g_menu_frame.reset();
  g_menu_frame_tried = false;
  g_menu_bar.reset();
  g_menu_symbols.reset();
  g_menu_symbols_tried = false;
  g_light_shards.reset();
  g_light_shards_small.reset();
  g_light_shards_tried = false;
  g_resolution_steps.reset();
  g_resolution_steps_tried = false;
  g_swap_row.reset();
  g_menu_bar_tried = false;
  g_immediate_drawer = nullptr;
}

void SetFigureImageProvider(FigureImageProvider provider) {
  std::lock_guard lock(g_provider_mutex);
  g_image_provider = std::move(provider);
}

std::filesystem::path SharedPicturesDir(const std::filesystem::path& user_data_root, std::string_view game) {
  return SharedBase(user_data_root) / "Pictures" / std::filesystem::path(std::u8string(game.begin(), game.end()));
}

// One line of the upgrade cache's text: no tabs or line breaks inside a field.
std::string CacheField(std::string text) {
  for (char& c : text) {
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  }
  return text;
}

// The upgrade trees of the owner's figures for the launcher (StartFigurePictureCache), on the cache's
// thread: the figures in the folder next to Pictures, each figure's tree asked for on the UI thread
// until it comes (the games read some on demand) or ten quiet rounds pass.
void WriteUpgradeCache(const std::filesystem::path& dir) {
  namespace fs = std::filesystem;
  using namespace std::chrono_literals;
  std::error_code ec;
  std::set<std::pair<uint16_t, uint16_t>> pending;
  const fs::path figures = dir.parent_path().parent_path() / "Figures";
  for (fs::recursive_directory_iterator it(figures, ec), end; it != end; it.increment(ec)) {
    if (ec) break;
    if (!it->is_regular_file(ec)) continue;
    const auto data = portal::LoadFigureFile(it->path());
    if (!data) continue;
    const uint16_t id = portal::ReadFigureId(*data), variant = portal::ReadFigureVariant(*data);
    char name[48];
    std::snprintf(name, sizeof(name), "upgrades-%u-%u.txt", unsigned(id), unsigned(variant));
    if (!fs::exists(dir / name, ec)) pending.insert({id, variant});
  }
  size_t written = 0;
  int quiet = 0;
  // A tree whose pictures are still loading (the games read them on demand once asked) waits a few
  // rounds for them.
  std::map<std::pair<uint16_t, uint16_t>, int> waited;
  for (int round = 0; round < 40 && quiet < 10 && !pending.empty() && !g_picture_cache_stop; ++round) {
    struct Tree {
      uint16_t id, variant;
      std::shared_ptr<const FigureUpgrades> upgrades;
      std::vector<std::shared_ptr<const FigureImage>> images;  // per upgrade, in order
      bool complete = true;  // every upgrade with a picture key has its picture
    };
    auto found = std::make_shared<std::promise<std::vector<Tree>>>();
    auto result = found->get_future();
    auto batch = std::make_shared<std::vector<std::pair<uint16_t, uint16_t>>>(pending.begin(), pending.end());
    if (!g_app_context) return;
    g_app_context->CallInUIThread([found, batch] {
      FigureUpgradesProvider upgrades_provider;
      ArtImageProvider art_provider;
      {
        std::lock_guard lock(g_provider_mutex);
        upgrades_provider = g_upgrades_provider;
        art_provider = g_art_provider;
      }
      std::vector<Tree> out;
      for (const auto& [id, variant] : *batch) {
        auto upgrades = upgrades_provider ? upgrades_provider(id, variant) : nullptr;
        if (!upgrades) continue;
        Tree tree{id, variant, upgrades, {}, true};
        for (const auto& path : upgrades->paths) {
          for (const auto& u : path.upgrades) {
            tree.images.push_back(art_provider && !u.image.empty() ? art_provider(u.image) : nullptr);
            if (!u.image.empty() && !tree.images.back()) tree.complete = false;
          }
        }
        out.push_back(std::move(tree));
      }
      found->set_value(std::move(out));
    });
    if (result.wait_for(10s) != std::future_status::ready) continue;
    const auto trees = result.get();
    quiet = trees.empty() ? quiet + 1 : 0;
    for (const Tree& tree : trees) {
      if (!tree.complete && ++waited[{tree.id, tree.variant}] < 6) continue;
      char prefix[48];
      std::snprintf(prefix, sizeof(prefix), "%u-%u", unsigned(tree.id), unsigned(tree.variant));
      std::string text;
      size_t n = 0;
      int path_number = 0;
      for (const auto& path : tree.upgrades->paths) {
        const bool is_path = path.kind == FigureUpgradePath::Kind::kPath;
        text += "P\t" + std::to_string(int(path.kind)) + "\t" + std::to_string(is_path ? path_number++ : -1) + "\t" +
                CacheField(path.name) + "\t" + CacheField(path.description) + "\n";
        for (const auto& u : path.upgrades) {
          std::string picture;
          const auto& image = tree.images[n];
          if (image && image->width > 0 && image->height > 0 &&
              image->rgba.size() >= size_t(image->width) * image->height * 4) {
            picture = "up-" + std::string(prefix) + "-" + std::to_string(n) + ".png";
            if (!WritePng(dir / picture, image->width, image->height, image->rgba.data())) picture.clear();
          }
          text += "U\t" + CacheField(u.name) + "\t" + std::to_string(u.cost) + "\t" + std::to_string(u.bit) + "\t" +
                  std::to_string(u.alternate_bit) + "\t" + picture + "\t" + CacheField(u.description) + "\n";
          ++n;
        }
      }
      std::ofstream(dir / ("upgrades-" + std::string(prefix) + ".txt"), std::ios::binary) << text;
      pending.erase({tree.id, tree.variant});
      ++written;
    }
    for (int i = 0; i < 4 && !g_picture_cache_stop; ++i) std::this_thread::sleep_for(500ms);
  }
  if (written) REXLOG_INFO("Portal menu: the upgrades of {} figures for the launcher", written);
}

// The picture folder StartFigurePictureCache was given, for OtherGamePicture. UI thread.
std::filesystem::path g_own_pictures_dir;
std::map<uint32_t, std::shared_ptr<const FigureImage>> g_other_pictures;  // also the misses

std::shared_ptr<const FigureImage> OtherGamePicture(uint16_t id, uint16_t variant) {
  if (g_own_pictures_dir.empty()) return nullptr;
  const uint32_t key = uint32_t(id) << 16 | variant;
  if (auto it = g_other_pictures.find(key); it != g_other_pictures.end()) return it->second;
  // The games' picture folders, the newest game first: it knows the most figures.
  static constexpr std::string_view kGames[] = {"Imaginators", "SuperChargers", "Trap Team",
                                                "Swap Force", "Giants", "Spyro's Adventure"};
  char name[32];
  std::snprintf(name, sizeof(name), "%u-%u.png", unsigned(id), unsigned(variant));
  std::shared_ptr<const FigureImage> found;
  for (const std::string_view game : kGames) {
    const std::filesystem::path dir =
        g_own_pictures_dir.parent_path() / std::filesystem::path(std::u8string(game.begin(), game.end()));
    if (dir == g_own_pictures_dir) continue;
    std::error_code ec;
    if (!std::filesystem::exists(dir / name, ec)) continue;
    auto image = std::make_shared<FigureImage>();
    if (ReadPng(dir / name, image->width, image->height, image->rgba)) {
      found = image;
      break;
    }
  }
  g_other_pictures.emplace(key, found);
  return found;
}

namespace {

// "hat-<number>.png" or "kind-<name>.png" from the other games' picture folders (SuperChargers first: it has a picture
// of every hat; the numbers are the series' own, the same in every game). Looked up once per name.
std::map<std::string, std::shared_ptr<const FigureImage>> g_other_files;  // also the misses

std::shared_ptr<const FigureImage> OtherGameFile(const std::string& name) {
  if (g_own_pictures_dir.empty()) return nullptr;
  if (auto it = g_other_files.find(name); it != g_other_files.end()) return it->second;
  static constexpr std::string_view kGames[] = {"SuperChargers", "Imaginators", "Trap Team",
                                                "Swap Force", "Giants", "Spyro's Adventure"};
  std::shared_ptr<const FigureImage> found;
  for (const std::string_view game : kGames) {
    const std::filesystem::path dir =
        g_own_pictures_dir.parent_path() / std::filesystem::path(std::u8string(game.begin(), game.end()));
    if (dir == g_own_pictures_dir) continue;
    std::error_code ec;
    if (!std::filesystem::exists(dir / name, ec)) continue;
    auto image = std::make_shared<FigureImage>();
    if (ReadPng(dir / name, image->width, image->height, image->rgba)) {
      found = image;
      break;
    }
  }
  g_other_files.emplace(name, found);
  return found;
}

}  // namespace

namespace {
void RunFigurePictureCache(std::filesystem::path dir, int pictures_version);

// --export_pictures: once the cache has run, the achievements' list is waited for (at most 20 s)
// and the game quits; nothing of it is needed any more (a hidden, muted run of the launcher's).
void FinishPictureExport(const std::filesystem::path& dir) {
  using namespace std::chrono_literals;
  std::error_code ec;
  for (int i = 0; i < 40 && !std::filesystem::exists(dir / "achievements.txt", ec); ++i) {
    std::this_thread::sleep_for(500ms);
  }
  size_t pictures = 0;
  for (std::filesystem::directory_iterator it(dir, ec), end; it != end; it.increment(ec)) {
    pictures += it->path().extension() == ".png" ? 1 : 0;
  }
  REXLOG_INFO("Pictures exported: {} PNG files in {}", pictures, rex::cvar::GetFlagByName("export_pictures"));
  rex::FlushLogging();
  std::_Exit(0);
}
}  // namespace

void StartFigurePictureCache(std::filesystem::path dir, int pictures_version) {
  // --export_pictures: into that folder, then quit (with a limit, should the game never get there).
  const std::string export_dir = REXCVAR_GET(export_pictures);
  if (!export_dir.empty()) {
    dir = std::filesystem::path(std::u8string(export_dir.begin(), export_dir.end()));
    std::thread([] {
      std::this_thread::sleep_for(std::chrono::seconds(180));
      REXLOG_WARN("Pictures export: not done after 180 s, quitting");
      rex::FlushLogging();
      std::_Exit(3);
    }).detach();
  }
  g_own_pictures_dir = dir;
  // The achievements go into the same folder (achievements_ui.h).
  StartAchievementCache(dir);
  std::thread([dir, pictures_version, figures = FiguresDir()] {
    // The figure files once now, so the menu's first opening finds them read (LoadFigureFileKept).
    portal::ScanFigureCatalog(figures);
    RunFigurePictureCache(dir, pictures_version);
    if (!REXCVAR_GET(export_pictures).empty()) FinishPictureExport(dir);
  }).detach();
}

namespace {

// The element symbols the menu shows ("element:<name>" from the art provider), the special toys' ("kind:<name>") and
// Imaginators' battle classes' ("class:<name>"), as element-<name>.png, kind-<name>.png and class-<name>.png for the
// launcher's figure library and the other games. Asked for a few rounds
// (some games read them on demand once asked); the ones a game doesn't have (Light and Dark before Trap Team) never
// come. A file once there is kept.
void WriteElementPictures(const std::filesystem::path& dir) {
  namespace fs = std::filesystem;
  using namespace std::chrono_literals;
  std::vector<std::string> symbols = {
      "element:magic", "element:earth", "element:water", "element:fire",  "element:tech", "element:undead", "element:life",
      "element:air",   "element:light", "element:dark",  "element:kaos", "kind:swapper", "kind:sensei"};
  for (const portal::BattleClass& c : portal::kBattleClasses) symbols.push_back(std::string("class:") + c.picture);
  const auto file_of = [&](std::string key) {
    std::replace(key.begin(), key.end(), ':', '-');
    return dir / (key + ".png");
  };
  std::error_code ec;
  std::vector<std::string> missing;
  for (const std::string& symbol : symbols) {
    if (!fs::exists(file_of(symbol), ec)) missing.push_back(symbol);
  }
  size_t written = 0;
  int empty_rounds = 0;
  for (int round = 0; round < 6 && !missing.empty() && !g_picture_cache_stop; ++round) {
    using Found = std::vector<std::pair<std::string, std::shared_ptr<const FigureImage>>>;
    auto found = std::make_shared<std::promise<Found>>();
    auto result = found->get_future();
    auto batch = std::make_shared<std::vector<std::string>>(missing);
    if (!g_app_context) return;
    g_app_context->CallInUIThread([found, batch] {
      ArtImageProvider art_provider;
      {
        std::lock_guard lock(g_provider_mutex);
        art_provider = g_art_provider;
      }
      Found out;
      for (const std::string& symbol : *batch) {
        if (auto image = art_provider ? art_provider(symbol) : nullptr) out.emplace_back(symbol, image);
      }
      found->set_value(std::move(out));
    });
    if (result.wait_for(10s) != std::future_status::ready) continue;
    const Found images = result.get();
    // Done once three rounds in a row add none while the game has given some (in this run or an earlier one): the rest
    // it doesn't have. Not after the first: Swap Force reads its Swappers' symbol only once it was asked for.
    empty_rounds = images.empty() ? empty_rounds + 1 : 0;
    if (empty_rounds >= 3 && missing.size() < symbols.size()) break;
    for (const auto& [symbol, image] : images) {
      if (image->width > 0 && image->height > 0 &&
          image->rgba.size() >= size_t(image->width) * image->height * 4 &&
          WritePng(file_of(symbol), image->width, image->height, image->rgba.data())) {
        ++written;
      }
      std::erase(missing, symbol);
    }
    for (int i = 0; i < 4 && !missing.empty() && !g_picture_cache_stop; ++i) std::this_thread::sleep_for(500ms);
  }
  if (written) REXLOG_INFO("Portal menu: {} symbols for the launcher", written);
}

// The cache's work, on its own thread: the figures' pictures, the element symbols, the hats, the
// upgrade trees.
void RunFigurePictureCache(std::filesystem::path dir, int pictures_version) {
    namespace fs = std::filesystem;
    using namespace std::chrono_literals;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return;
    auto file_of = [&](const SkylanderInfo& sky) {
      char name[32];
      std::snprintf(name, sizeof(name), "%u-%u.png", unsigned(sky.id), unsigned(sky.variant));
      return dir / name;
    };
    // The figures' pictures are written once and then kept; a game whose pictures got better
    // (Imaginators' sharper icons, Core of Light #171) raises pictures_version, and pictures
    // written before (a lower number in pictures-version.txt, 1 without it) are written anew.
    const fs::path version_file = dir / "pictures-version.txt";
    int had_version = 1;
    if (std::ifstream in{version_file}; !(in >> had_version)) had_version = 1;
    const bool rewrite = had_version < pictures_version;
    if (rewrite) {
      REXLOG_INFO("Portal menu: the launcher's figure pictures are written anew (version {} -> {})", had_version,
                  pictures_version);
    }
    std::vector<const SkylanderInfo*> pending;
    for (const SkylanderInfo& sky : portal::AllSkylanders()) {
      if (rewrite || !fs::exists(file_of(sky), ec)) pending.push_back(&sky);
    }
    // The game loads its pictures in the background first.
    for (int i = 0; i < 20 && !g_picture_cache_stop; ++i) std::this_thread::sleep_for(500ms);
    size_t written = 0;
    // Figures the game doesn't know never come: done once five rounds in a row add none after the
    // first pictures came (the game may still be loading before that, up to the 60 rounds).
    int figure_quiet = 0;
    for (int round = 0; round < 60 && figure_quiet < 5 && !pending.empty() && !g_picture_cache_stop; ++round) {
      using Found = std::vector<std::pair<const SkylanderInfo*, std::shared_ptr<const FigureImage>>>;
      auto found = std::make_shared<std::promise<Found>>();
      auto result = found->get_future();
      auto batch = std::make_shared<std::vector<const SkylanderInfo*>>(pending);
      if (!g_app_context) break;
      // The provider is meant for the UI thread: asked there, all at once (it only looks up).
      g_app_context->CallInUIThread([found, batch] {
        FigureImageProvider provider;
        {
          std::lock_guard lock(g_provider_mutex);
          provider = g_image_provider;
        }
        Found out;
        for (const SkylanderInfo* sky : *batch) {
          if (auto image = provider ? provider(sky->id, sky->variant) : nullptr) out.emplace_back(sky, image);
        }
        found->set_value(std::move(out));
      });
      if (result.wait_for(10s) != std::future_status::ready) continue;
      const Found images = result.get();
      figure_quiet = images.empty() && (written || pending.size() < portal::AllSkylanders().size()) ? figure_quiet + 1 : 0;
      for (const auto& [sky, image] : images) {
        if (g_picture_cache_stop) return;
        if (image->width > 0 && image->height > 0 &&
            image->rgba.size() >= size_t(image->width) * image->height * 4 &&
            WritePng(file_of(*sky), image->width, image->height, image->rgba.data())) {
          ++written;
        }
        std::erase(pending, sky);
      }
      for (int i = 0; i < 4 && !g_picture_cache_stop; ++i) std::this_thread::sleep_for(500ms);
    }
    if (written) REXLOG_INFO("Portal menu: {} figure pictures for the launcher in {}", written, PathUtf8(dir));
    // The new number once the pictures were asked for to the end (a game closed before that
    // writes them anew next time).
    if (rewrite && !g_picture_cache_stop) std::ofstream{version_file} << pictures_version << '\n';
    WriteElementPictures(dir);
    // The hats, once: asked until three rounds in a row add none (the game's hat table loads in the
    // background; numbers it doesn't have never come).
    if (fs::exists(dir / "hats.txt", ec)) {
      WriteUpgradeCache(dir);
      return;
    }
    constexpr uint16_t kLastHat = 300;
    struct Hat {
      std::shared_ptr<const HatInfo> info;
      std::shared_ptr<const FigureImage> image;
    };
    std::map<uint16_t, Hat> hats;
    int quiet = 0;
    for (int round = 0; round < 30 && quiet < 3 && !g_picture_cache_stop; ++round) {
      using Found = std::vector<std::pair<uint16_t, Hat>>;
      auto found = std::make_shared<std::promise<Found>>();
      auto result = found->get_future();
      auto known = std::make_shared<std::vector<uint16_t>>();
      for (const auto& [hat, unused] : hats) known->push_back(hat);
      if (!g_app_context) return;
      g_app_context->CallInUIThread([found, known] {
        HatInfoProvider info_provider;
        ArtImageProvider art_provider;
        {
          std::lock_guard lock(g_provider_mutex);
          info_provider = g_hat_info_provider;
          art_provider = g_art_provider;
        }
        Found out;
        for (uint16_t hat = 1; info_provider && hat <= kLastHat; ++hat) {
          if (std::find(known->begin(), known->end(), hat) != known->end()) continue;
          auto info = info_provider(hat);
          if (!info || info->name.empty()) continue;
          out.emplace_back(hat, Hat{info, art_provider && !info->image.empty() ? art_provider(info->image) : nullptr});
        }
        found->set_value(std::move(out));
      });
      if (result.wait_for(10s) != std::future_status::ready) continue;
      const Found more = result.get();
      quiet = more.empty() && !hats.empty() ? quiet + 1 : 0;
      for (const auto& [hat, entry] : more) hats[hat] = entry;
      for (int i = 0; i < 4 && !g_picture_cache_stop; ++i) std::this_thread::sleep_for(500ms);
    }
    if (g_picture_cache_stop) return;
    if (hats.empty()) return WriteUpgradeCache(dir);
    // Pictures some games read on demand once asked: asked again for a few rounds.
    for (int round = 0; round < 6 && !g_picture_cache_stop; ++round) {
      auto missing = std::make_shared<std::vector<std::pair<uint16_t, std::string>>>();
      for (const auto& [hat, entry] : hats) {
        if (!entry.image && !entry.info->image.empty()) missing->emplace_back(hat, entry.info->image);
      }
      if (missing->empty()) break;
      using Found = std::vector<std::pair<uint16_t, std::shared_ptr<const FigureImage>>>;
      auto found = std::make_shared<std::promise<Found>>();
      auto result = found->get_future();
      if (!g_app_context) return;
      g_app_context->CallInUIThread([found, missing] {
        ArtImageProvider art_provider;
        {
          std::lock_guard lock(g_provider_mutex);
          art_provider = g_art_provider;
        }
        Found out;
        for (const auto& [hat, key] : *missing) {
          if (auto image = art_provider ? art_provider(key) : nullptr) out.emplace_back(hat, image);
        }
        found->set_value(std::move(out));
      });
      if (result.wait_for(10s) != std::future_status::ready) continue;
      for (const auto& [hat, image] : result.get()) hats[hat].image = image;
      for (int i = 0; i < 4 && !g_picture_cache_stop; ++i) std::this_thread::sleep_for(500ms);
    }
    std::string text;
    size_t pictures = 0;
    for (const auto& [hat, entry] : hats) {
      std::string bonuses;
      for (const HatStat& stat : entry.info->stats) {
        char value[32];
        std::snprintf(value, sizeof(value), stat.value == std::floor(stat.value) ? "%+.0f" : "%+.1f",
                      double(stat.value));
        bonuses += (bonuses.empty() ? "" : " / ") + std::string(value) + " " + stat.name;
      }
      text += std::to_string(hat) + "\t" + entry.info->name + "\t" + bonuses + "\n";
      const auto& image = entry.image;
      if (image && image->width > 0 && image->height > 0 &&
          image->rgba.size() >= size_t(image->width) * image->height * 4 &&
          WritePng(dir / ("hat-" + std::to_string(hat) + ".png"), image->width, image->height, image->rgba.data())) {
        ++pictures;
      }
    }
    std::ofstream(dir / "hats.txt", std::ios::binary) << text;
    REXLOG_INFO("Portal menu: {} hats ({} pictures) for the launcher", hats.size(), pictures);
    WriteUpgradeCache(dir);
}

}  // namespace

void SetFigureNameProvider(FigureNameProvider provider) {
  std::lock_guard lock(g_provider_mutex);
  g_name_provider = std::move(provider);
}

void SetAdventurePackName(std::string name) {
  std::lock_guard lock(g_provider_mutex);
  g_pack_name = std::move(name);
}

void SetFigureTraitProvider(FigureTraitProvider provider) {
  std::lock_guard lock(g_provider_mutex);
  g_trait_provider = std::move(provider);
}

void SetFigureStatsTraitProvider(FigureStatsTraitProvider provider) {
  std::lock_guard lock(g_provider_mutex);
  g_stats_trait_provider = std::move(provider);
}

void SetArtImageProvider(ArtImageProvider provider) {
  std::lock_guard lock(g_provider_mutex);
  g_art_provider = std::move(provider);
}

void SetFigureUpgradesProvider(FigureUpgradesProvider provider) {
  std::lock_guard lock(g_provider_mutex);
  g_upgrades_provider = std::move(provider);
}

void SetHatInfoProvider(HatInfoProvider provider) {
  std::lock_guard lock(g_provider_mutex);
  g_hat_info_provider = std::move(provider);
}

void SetItemDurationProvider(ItemDurationProvider provider) {
  std::lock_guard lock(g_provider_mutex);
  g_item_duration_provider = std::move(provider);
}

void SetGameBusyProvider(std::function<bool()> busy) {
  std::lock_guard lock(g_provider_mutex);
  g_game_busy = std::move(busy);
}

void AddPortalMenuFonts(ImFontAtlas* atlas) { menu_draw::AddFonts(atlas); }

void RegisterPortalMenu(rex::ui::ImGuiDrawer* drawer, rex::ui::WindowedAppContext* app_context,
                        rex::ui::ImmediateDrawer* immediate_drawer) {
  g_drawer = drawer;
  g_app_context = app_context;
  g_immediate_drawer = immediate_drawer;
  g_item_app_context = app_context;
  g_menu_thread_context = app_context;
  // The menus' stone frame made now, at the start: decoding it on the first menu open was a first-open hitch (code
  // review 2026-11-18), as the figure pictures were before their budget.
  ImVec2 frame_size;
  menu_draw::MenuFrameTexture(frame_size);
  menu_draw::MenuBarTexture(frame_size);
  run::FollowMode();  // the profile's game mode, before the first Skylander goes on
  g_swap_row = std::make_unique<SwapRowOverlay>(drawer);
  RegisterDevOverlay(drawer);  // the dev_overlay line (off by default)
  run::RegisterShopPage(drawer, app_context);
  RegisterSaveNet();
  menu_input::SetOpenHandler([](DeviceId device, uint32_t user) {
    if (!g_app_context) return;
    g_app_context->CallInUIThread([device, user] { OpenMenu(device, user, false); });
  });
  // Back + Y (portal_item_off_buttons): the portal overview, where the item comes off too
  // (SwapForceRecomp #70).
  menu_input::SetButtonHandler(menu_input::ButtonAction::kItemOff, [](DeviceId device, uint32_t user) {
    if (g_app_context) g_app_context->CallInUIThread([device, user] { ShowPortalOverview(device, user, false); });
  });
  SetRealFigureArrivedHandler([](int slot) {
    if (g_app_context) g_app_context->CallInUIThread([slot] { RealFigureArrived(slot); });
  });
  SetRealToyRules(&AsksAboutToys, &JudgeRealToys);
  menu_input::SetButtonHandler(menu_input::ButtonAction::kQuickSwap, [](DeviceId device, uint32_t user) {
    if (g_app_context) g_app_context->CallInUIThread([device, user] { QuickSwap(device, user); });
  });
  menu_input::SetButtonHandler(menu_input::ButtonAction::kSwapWheel, [](DeviceId device, uint32_t user) {
    if (g_app_context) g_app_context->CallInUIThread([device, user] { OpenSwapWheel(device, user, false); });
  });
  menu_input::SetButtonHandler(menu_input::ButtonAction::kBesideWheel, [](DeviceId device, uint32_t user) {
    if (g_app_context) g_app_context->CallInUIThread([device, user] { OpenSwapWheel(device, user, true); });
  });
  rex::ui::RegisterBind("bind_portal_quick_swap", "F2",
                        "Put the Skylander played before back on the portal, without the menu", [] {
                          if (menu_input::MenuOpen()) return;
                          if (auto keyboard = menu_input::KeyboardDevice()) {
                            QuickSwap(*keyboard, menu_input::UserOf(*keyboard));
                          } else {
                            QuickSwap(DeviceId::kInvalid, 0);
                          }
                        });
  rex::ui::RegisterBind("bind_portal_item_off", "F5",
                        "The portal overview: take single figures off the portal", [] {
                          if (menu_input::MenuOpen()) return;
                          if (auto keyboard = menu_input::KeyboardDevice()) {
                            ShowPortalOverview(*keyboard, menu_input::UserOf(*keyboard), true);
                          } else {
                            ShowPortalOverview(DeviceId::kInvalid, 0, true);
                          }
                        });
  rex::ui::RegisterBind("bind_portal_menu", "F6",
                        "Open or close the portal menu for the keyboard's player", [] {
                          if (g_menu && !g_menu->revealed() && menu_input::KeyboardSteersMenu()) {
                            g_menu->Reveal();  // pressed again while it waits hidden: now (#160)
                          } else if (g_menu) {
                            if (menu_input::KeyboardSteersMenu() || menu_input::KeyboardMayCloseMenu()) g_menu->Cancel();
                          } else if (g_overview && !menu_input::KeyboardSteersMenu() && menu_input::KeyboardMayCloseMenu()) {
                            g_overview->Close();
                          } else if (menu_input::MenuOpen()) {
                            // Another menu (the player menu) is open.
                          } else if (auto keyboard = menu_input::KeyboardDevice()) {
                            OpenMenu(*keyboard, menu_input::UserOf(*keyboard), true);
                          } else {
                            OpenMenu(DeviceId::kInvalid, 0, true);
                          }
                        });
}

std::optional<uint32_t> RealToyOwner(uint16_t toy) {
  std::optional<uint32_t> owner;
  for (size_t slot = 0; slot < g_real_toy_owner.size(); ++slot) {
    const uint32_t value = g_real_toy_owner[slot].load();
    if (!value || uint16_t(value) != toy) continue;
    // The note outlives the toy: one that has left again says nothing about the same Skylander from the menu.
    const SkylanderInfo* sky = FigureIn(int(slot));
    if (!sky || sky->id != toy) continue;
    if (owner && *owner != (value >> 16) - 1) return std::nullopt;
    owner = (value >> 16) - 1;
  }
  return owner;
}

std::vector<uint16_t> ToysOfPlayer(uint32_t user) {
  std::vector<uint16_t> toys;
  for (int slot : PlayerSkylanderSlots(user)) {
    if (const SkylanderInfo* sky = FigureIn(slot)) toys.push_back(sky->id);
  }
  return toys;
}

void SetPlayerScreenPoint(std::function<std::optional<ScreenPoint>(uint32_t user)> where) {
  g_player_point = std::move(where);
}

int PlaceNetworkFigure(uint32_t user, const std::array<uint8_t, 1024>& data, const std::vector<int>& preferred,
                       const std::function<void(int)>& on_slot) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software || user >= g_player_slots.size()) return -2;
  // The run's rules as in the menu (ConfirmGuest): a figure the add-on puts on without a pick (the guest's own at
  // the start, again after a rejoin) met none of them (code review 2026-12-14).
  if (const SkylanderInfo* sky = SkyOfFile(data, std::nullopt)) {
    std::string why;
    const bool crystal = run::Active() && sky->category == "Creation Crystals";  // by its Imaginator's class, as there
    const auto stats = crystal ? portal::ParseFigureStats(data) : std::nullopt;
    if ((crystal && run::CrystalLockedMessage(*sky, stats ? &*stats : nullptr, German(), why)) ||
        run::LockedMessage(*sky, German(), why) || run::TeamRefuses(user, *sky, German(), why) ||
        (run::KeepsTiredOut() && run::InPlay() && IsTired(sky))) {
      REXLOG_INFO("Portal menu: player {}: the co-op guest's {} not placed (the run's rules)", user + 1, sky->name);
      return -3;
    }
  }
  // The same toy as one that is on already, a copy of the same dump: the games know a toy by its number, link the Skylander
  // that plays to the record that came last and save its gold and experience there, so the player here would lose them.
  for (int other = 0; other < portal::kMaxFigures; ++other) {
    const std::optional<portal::FigureData> on = software->Figure(other);
    if (!on || OwnerOf(other) == user || !std::equal(data.begin(), data.begin() + 4, on->begin()) ||
        portal::ReadFigureId(*on) != portal::ReadFigureId(data)) {
      continue;
    }
    REXLOG_WARN("Portal menu: player {}: the co-op guest's figure {} is the same toy as the one in slot {}, not placed", user + 1,
                portal::ReadFigureId(data), other);
    return -3;
  }
  auto& slots = g_player_slots[user];
  const int slot = FreeSlot(user, preferred, slots);
  if (slot < 0) return -1;
  if (on_slot) on_slot(slot);
  if (!software->PlaceFigure(slot, data)) return -2;
  slots.push_back(slot);
  if (const SkylanderInfo* sky = FigureIn(slot)) {
    // As PlaceForPlayer: a Skylander marked as tired gets its check, and it is one of this level's team
    // (run_team_size).
    if (g_tired.contains(Key(*sky))) g_tired_checks.push_back({Key(*sky), Clock::now()});
    run::Placed(user, *sky);
  }
  return slot;
}

void TakeOffNetworkFigure(int slot) {
  RemoveFigureFromSlot(slot);
  for (auto& slots : g_player_slots) slots.erase(std::remove(slots.begin(), slots.end(), slot), slots.end());
}

std::string MenuGame() { return RunningGame(); }

bool IsWholeSkylander(uint16_t id, uint16_t variant) {
  const SkylanderInfo* sky = portal::FindSkylander(id, variant);
  return sky && portal::GetSwapperHalf(*sky) == SwapperHalf::kNone && !StandsBeside(*sky);
}

bool HostSkylanderOn() {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return false;
  for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
    // A co-op guest's figure has no source file. Whose it is in the player menu doesn't matter: the host's controller may be
    // another player there than the first.
    if (!software->HasFigure(slot) || !software->Source(slot)) continue;
    const SkylanderInfo* sky = FigureIn(slot);
    if (!IsItem(sky) && !IsCompanion(sky)) return true;
  }
  return false;
}

std::optional<uint32_t> NetworkFigurePlayer(uint32_t user) {
  uint32_t taken = 0;
  for (uint32_t other = 0; other < g_player_slots.size(); ++other) {
    for (int slot : PlayerSkylanderSlots(other)) {
      const SkylanderInfo* sky = FigureIn(slot);
      if (!IsItem(sky) && !IsCompanion(sky)) taken |= 1u << other;
    }
  }
  const uint32_t place = GuestPlaceOfUser(user, taken);
  if (place != user && g_menu && g_menu->user() == place) return std::nullopt;
  return place;
}

bool CallInMenuThread(std::function<void()> fn) {
  rex::ui::WindowedAppContext* context = g_menu_thread_context.load();
  if (!context) return false;
  context->CallInUIThread(std::move(fn));
  return true;
}

}  // namespace skylanders
