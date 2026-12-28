#pragma once

// The portal menu: swap Skylanders with a controller or the keyboard, like taking a figure off a
// real portal and putting another one on.
//
// - Opens for the controller whose open button fired (portal_menu_open_buttons, see
//   portal_menu_input.h) or from the keyboard (bind_portal_menu, F6; player 1).
// - Opening lifts that player's figure off the emulated portal, so the game reacts on its own:
//   alone it pauses and asks for a Skylander, in co-op only that player drops out. Each player
//   can only change their own figure.
// - Choosing places the new figure (both halves for a swapper); closing puts the old one back.
// - Opened with a button, the menu waits for the game's own portal screen (the camera zooming out
//   to the portal) before it fades in; opened by the game's prompt, it comes up at once.
// - Start: options (which games are listed, only my figures) and, for a second player, leaving
//   the portal.
// - X: a figure's details. There Y lists the backups of its file (figure_file.h), newest first
//   with the level and gold each holds; A puts one back after asking, and only while the figure
//   is off the portal. The file as it was becomes a backup too, so a restore can be undone.
// - portal_item_off_buttons / bind_portal_item_off (F5) take the item off without the menu.
// - portal_quick_swap_buttons (Back+X) / bind_portal_quick_swap (F2): the Skylander played before
//   (the player's Recent list, the newest that isn't on the portal now) goes back on, no menu.
//
// Needs the input system from CreatePortalMenuInputSystem and the emulated (software) portal.

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <rex/cvar.h>

#include "portal/figure_info.h"
#include "portal/figure_stats.h"

struct ImFontAtlas;
namespace rex::ui {
class ImGuiDrawer;
class ImmediateDrawer;
class WindowedAppContext;
}  // namespace rex::ui

REXCVAR_DECLARE(std::string, portal_menu_games);
REXCVAR_DECLARE(bool, portal_menu_auto_open);
REXCVAR_DECLARE(std::string, portal_menu_hidden_games);
REXCVAR_DECLARE(bool, portal_menu_owned_only);
REXCVAR_DECLARE(bool, portal_figure_wishes);
REXCVAR_DECLARE(int32_t, portal_menu_open_delay_ms);

namespace skylanders {

// Asking for real figures (portal/figure_wish.h): whether the menu offers it at all. The setting portal_figure_wishes, off by
// default, turns it on.
inline constexpr bool kFigureWishesOffered = true;

// Adds the fonts the menu draws with (Segoe UI Black/Bold where available). Call from
// ReXApp::OnConfigureFonts; without it the menu falls back to the default font.
void AddPortalMenuFonts(ImFontAtlas* atlas);

// Registers the menu's keyboard bind and the controller open handler. With an immediate drawer
// the menu can show figure pictures (SetFigureImageProvider).
void RegisterPortalMenu(rex::ui::ImGuiDrawer* drawer, rex::ui::WindowedAppContext* app_context,
                        rex::ui::ImmediateDrawer* immediate_drawer = nullptr);

// The player's Skylander stays on the portal while the menu is open, until another one is picked (Core of Light
// #99: Giants writes the gold to the toy only at area changes, so lifting it on open and putting it back with B
// lost what was collected since). Without it the menu lifts the Skylander when it opens (the game's own
// "put a Skylander on" pause) and B puts it back. Set once, before the game runs.
void KeepSkylanderOnWhileMenuOpen(bool keep);

// With the Skylander kept on, the game plays on behind the menu. This makes it stop while a player has the menu open
// by button (not when the game opened it, asks for a trap or a vehicle, or for a quick swap), until the menu leaves its
// UI: B, or a pick, before the swap. It stops as a still picture (portal_menu_still_picture, the owner 2026-12-23), or
// with that setting off in its own pause menu: the menu taps Start and then B (Giants, 2026-11-18). Set once, before
// the game runs.
void PauseGameWhileMenuOpen(bool pause);

// Who joins the run from the Soul Gem of `gem` (its own Skylander's catalog name) while Soul Gems bring random
// Skylanders (run_rules.h GemsAreRandom), for the game's own message at a pickup: "" with the switch off, when nobody
// joins, and until the first answer is there (asked for here, a moment later on the UI thread). Keeps the answer once
// the gem is found. Any thread; cheap enough for every frame.
std::string GemJoiner(std::string_view gem);

// The game itself is about to tell the player who joins (Giants: the box of the pickup shows this name), so the menu
// says nothing when that is who the gem brings. Called right before the gem reaches the run; any thread.
// kGemBoxAnyone: it names whoever that is (Trap Team fills all its names in at once, before it is known which gem it was).
inline constexpr std::string_view kGemBoxAnyone = "*";
void GemBoxNames(std::string_view skylander);

// The settings file the menu writes its options to (ReXApp's config path). Without it the options
// last for this session only.
void SetPortalMenuConfigPath(std::filesystem::path config_path);

// For a game in which the Skylanders from the earlier games are weaker (Imaginators: 0.65 times the damage dealt, 1.5 times
// the damage taken) and that has a switch against it: the first time a player picks one in the menu, the menu says so and
// offers the switch, before the Skylander goes on (portal/older_hint.h: when). Once per start of the game, and never again
// after "don't show this again" or once the switch was turned on there. Without this call there is no hint. Set once, before
// the game runs; both settings are the game's own, on or off.
struct OlderSkylanderHint {
  std::string game;           // the game's name in the catalog
  std::string full_strength;  // the setting that takes the weakness off
  std::string wanted;         // the setting that keeps the hint, turned off by the menu
};
void SetOlderSkylanderHint(OlderSkylanderHint hint);

// Imaginators without its title update 1.1.0: the menu says at the chests that can't open there (portal/figure_info.h
// NeedsTitleUpdate) what they need, on the figure's panel and once more when one goes on. Set once, before the game runs.
void SetTitleUpdateMissing(bool missing);

// Frees the menu's textures; call before the immediate drawer goes away (ReXApp::OnShutdown).
// A window that is closed never comes here: closing.h.
void ShutdownPortalMenu();

// When the game closes (FinishBeforeClosing, closing.h): asks the game to write what the figures on the portal gained and
// waits for it, at most 7 seconds (`hurry`: 3). Over at once with nothing to write. Not the toys on a real portal, as with the
// menu: only the game's own rhythm writes them. A menu that holds the game lets it go for this. Any thread.
void FinishFigureSaves(bool hurry);

// Before all figures from the menu go at once while the game goes on (another portal mode): `then` on the UI thread once the
// game has written what they gained, at once with nothing to write. `what`: whose, for the log. Any thread.
void AfterFigureSaves(std::string what, std::function<void()> then);

// A figure's picture.
struct FigureImage {
  int width = 0;
  int height = 0;
  std::vector<uint8_t> rgba;  // width * height * 4
};

// Pictures for the menu, e.g. from the game's own data. Called on the UI thread for what is on
// screen, every frame, so it must not block: return nullptr while a picture is still loading and
// the menu asks again. Without a provider (or a picture), the menu draws the element symbol.
using FigureImageProvider =
    std::function<std::shared_ptr<const FigureImage>(uint16_t id, uint16_t variant)>;
void SetFigureImageProvider(FigureImageProvider provider);

// The pictures for the Core of Light launcher's figure library, which reads no disc itself: once
// the game is running, every figure picture it has (from SetFigureImageProvider) goes into `dir`
// as "<id>-<variant>.png", once; pictures already there are kept. The pictures are asked for on
// the UI thread, a few at a time, and written on a thread of its own; a picture the game is still
// loading is asked for again for about two minutes. The hats go there too, once: "hats.txt" (one
// line per hat the game knows: its number, a tab, its name in the menu's language, a tab, its
// bonuses joined by " / ") and "hat-<number>.png" for those with a picture (SetHatInfoProvider,
// SetArtImageProvider). And the upgrade trees of the figures in the figure folder next to the
// Pictures folder (SetFigureUpgradesProvider): "upgrades-<id>-<variant>.txt", one line per path
// ("P", its kind 0-4 as FigureUpgradePath::Kind, its number among the two paths or -1, name,
// description) and per upgrade after it ("U", name, cost, bit, alternate bit, its picture's file
// or nothing, description), tab-separated, with the pictures as "up-<id>-<variant>-<n>.png".
// Call after RegisterPortalMenu. `dir` is typically
// SharedPicturesDir(user_data_root, "<the game's name>"). A figure's picture is written once and
// kept; raise `pictures_version` when the game's pictures got better, and those written with a
// lower one (pictures-version.txt in `dir`, 1 without it) are written anew once.
void StartFigurePictureCache(std::filesystem::path dir, int pictures_version = 1);
// <user data root's parent>\Skylanders\Pictures\<game>, next to the shared figure folder.
std::filesystem::path SharedPicturesDir(const std::filesystem::path& user_data_root, std::string_view game);

// A figure's picture as another game on this PC left it in its picture folder (the folders next to
// the one given to StartFigurePictureCache, the newest game first), or null. Only after
// StartFigurePictureCache; looked up once per figure. The menu takes it by itself for a figure the
// game's provider has no picture of; a provider can ask for it where it has only a stand-in
// (Spyro's Adventure's symbol for a magic item it has no picture of). UI thread.
std::shared_ptr<const FigureImage> OtherGamePicture(uint16_t id, uint16_t variant);

// The name the game shows for a figure in its current language (magic items and adventure packs
// have translated names), or nullopt to keep the catalog name. Same rules as above.
using FigureNameProvider = std::function<std::optional<std::string>(uint16_t id, uint16_t variant)>;
void SetFigureNameProvider(FigureNameProvider provider);

// What the game calls an adventure pack (the toys 300-399, each opening a level of its own) in its
// current language, e.g. Spyro's Adventure's "Ortselement" / "Location piece"; empty keeps the
// menu's "Abenteuer-Paket" / "Adventure pack". Shown in the details view and the portal check.
void SetAdventurePackName(std::string name);

// A figure's trait the game shows with a symbol of its own, e.g. Swap Force's SWAP skill of a
// swapper's bottom half ("Hüpfen" with the HUD's bounce symbol). The menu puts the symbol on the
// figure's card and the name next to it in the preview and the details view; for a swapper it asks
// for the bottom half. `image` is an art key for the art image provider; `name` in the menu's
// language. Same rules as the other providers (UI thread, must not block).
struct FigureTrait {
  std::string image;
  std::string name;
};
using FigureTraitProvider = std::function<std::optional<FigureTrait>(uint16_t id, uint16_t variant)>;
void SetFigureTraitProvider(FigureTraitProvider provider);
// A trait kept on the figure itself rather than given by the toy, e.g. the battle class an
// Imaginators creation crystal's Imaginator was made with (FigureStats::battle_class). Asked
// first when the menu has a file of the figure (the one played last), else the provider above.
using FigureStatsTraitProvider = std::function<std::optional<FigureTrait>(
    uint16_t id, uint16_t variant, const portal::FigureStats& stats)>;
void SetFigureStatsTraitProvider(FigureStatsTraitProvider provider);

// Pictures from the game's own files by key, for the menu's symbols: "element:magic" (the
// element names in lower case, "light" and "dark" from Trap Team on, "kaos" in Imaginators), "ui:gold" (the game's
// gold symbol, for the gold amount and the upgrade prices), and the keys the upgrade and hat
// data below name. Same rules as the figure pictures: return nullptr while loading; without one
// the menu draws its own symbols.
using ArtImageProvider = std::function<std::shared_ptr<const FigureImage>(const std::string& key)>;
void SetArtImageProvider(ArtImageProvider provider);

// A figure's upgrades as the game's upgrade screen lists them, for the details view.
struct FigureUpgrade {
  std::string name;
  std::string description;
  uint32_t cost = 0;
  int bit = -1;       // its bit in FigureStats::upgrades; -1: always there (the starting attacks)
  int alternate_bit = -1;  // a path's upgrade: its bit while the other path is the chosen one
  std::string image;  // key for the art image provider
};
struct FigureUpgradePath {
  enum class Kind { kStart, kBasic, kPath, kSoulGem, kWowPow };
  Kind kind = Kind::kBasic;
  std::string name;
  std::string description;
  std::vector<FigureUpgrade> upgrades;
};
struct FigureUpgrades {
  std::vector<FigureUpgradePath> paths;  // in the game's order: start, basic, two paths, ...
};
// The upgrades for exactly this figure (the Wow Pow follows the variant's year); nullptr while
// loading or if the game has none (items, sidekicks). Called on the UI thread, must not block.
using FigureUpgradesProvider =
    std::function<std::shared_ptr<const FigureUpgrades>(uint16_t id, uint16_t variant)>;
void SetFigureUpgradesProvider(FigureUpgradesProvider provider);

// A hat (its kTfbSpyroTag_Hat_* number, as a figure stores it): the game's name for it in its
// language, its picture and what it adds to the wearer's stats.
struct HatStat {
  std::string name;   // "Kritische Trefferwahrscheinlichkeit"
  float value = 0;
  std::string image;  // the stat's symbol, a key for the art image provider (may be empty)
};
struct HatInfo {
  std::string name;
  std::string image;
  std::vector<HatStat> stats;
};
using HatInfoProvider = std::function<std::shared_ptr<const HatInfo>(uint16_t hat)>;
void SetHatInfoProvider(HatInfoProvider provider);

// How long a magic item's effect lasts in the game, in seconds, for the details view; nullopt
// while unknown and for an item that acts at once. Same rules as the figure pictures.
using ItemDurationProvider = std::function<std::optional<int>(uint16_t id)>;
void SetItemDurationProvider(ItemDurationProvider provider);

// True while the game is busy with a figure change (its "place your Skylander" sequence). Putting
// an item on or taking it off waits until this is false, so the player's Skylander is back in
// the game first. Called from a background thread. Without it, item changes wait 0.7 s.
void SetGameBusyProvider(std::function<bool()> busy);

// For a game integration that knows when the game waits for a player's figure (its "place your
// Skylander" screen): opens the menu for that player (guest user index), steered by their
// controller, unless portal_menu_auto_open is off, a menu is already open or the portal isn't
// the emulated one. Callable from any thread.
void AutoOpenPortalMenu(uint32_t user);
// Where the game's own "place your Skylander" box is at the top of the screen: while `up` says it is there, what the
// players ask for (portal/figure_wish.h) stands below `bottom`, a height on a 1080 lines high screen. `up` is asked on
// the UI thread. Call once at the start; without it the wishes stay at the top edge.
void SetPromptBox(bool (*up)(), float bottom);
// Whether that opens a menu at all: its setting is on and no real portal is plugged in. Any thread.
bool PortalMenuOpensByItself();

// The same for a game that says it waits for a Skylander but not whose (Trap Team's portal script
// only has "Player State - Need Toy"): opens the menu for the first player without a Skylander on
// the emulated portal, the order in which the game itself hands figures to players. So player 2's
// prompt while player 1 plays opens player 2's menu. Callable from any thread.
void AutoOpenPortalMenuForPlayerWithoutFigure();

// For a game integration that knows when the game asks for a companion instead of a Skylander:
// Trap Team's trap ("Stecke eine Wasser-Falle ins Portal"), the vehicle from SuperChargers on.
// Until CompanionRequestEnded, a menu that opens (by itself here, or with the button) doesn't lift
// the player's Skylander (that made the game forget its request), starts on a tab of the game's
// traps or vehicles, on the row of `element` (kNone: the first), and puts the chosen one on at
// once. Callable from any thread.
void AutoOpenPortalMenuForCompanion(uint32_t user, portal::Element element);
// The same for a vehicle of one terrain (1 land, 2 sky, 3 sea, as the games' vehicle toy data
// numbers them; 0: any): the vehicles' tab opens on that terrain's row, on its first card of
// `element` if one is asked for too (an elemental gate), e.g. at SuperChargers' "place a land
// vehicle" or its "wrong vehicle type" screen. Callable from any thread.
// When each player has their own (a race), the first one without a vehicle gets it instead of `user`.
void AutoOpenPortalMenuForVehicle(uint32_t user, int terrain, portal::Element element);
// While the game still asks: opens the menu for the next player without a vehicle, once the one asked before has theirs.
// Does nothing while a menu is open. Callable from any thread, any number of times.
void AskNextPlayerForVehicle(int terrain, portal::Element element);
// The same request from its first moment, before its element or terrain is known (Trap Team's comes up to 1.2 s after
// it): opens nothing yet, but a menu the player opens meanwhile leaves the Skylander on, presses nothing (the menu's
// pause, PauseGameWhileMenuOpen, is Start and then B) and puts the chosen figure on at once instead of waiting up to
// 10 s for the game to be done with it. A player's villains were let go at every trap (Core of Light #249); either of
// the two is the suspected cause, the capture's decision has a timer. Then one of the two above as usual. Callable from
// any thread.
void CompanionRequestNoticed();
// The game stopped asking: a menu it opened closes again if nothing was chosen yet.
void CompanionRequestEnded();

// The game says player `user`'s Skylander is out of health (Swap Force's and the later games' Dead
// state, the older games' "this Skylander needs a break"): its card in the menu gets a red cross
// until it has been on the portal a while again without the game saying so (a new level). It
// stays pickable. Any thread. `on_for`: only a Skylander that has been on the portal that long, for a game that tells
// the moment of the fall (Spyro's Adventure): one put on just now isn't the one that fell, and a Nuzlocke run would
// lose it for good.
void PlayerSkylanderTired(uint32_t user, std::chrono::milliseconds on_for = std::chrono::milliseconds(0));

// The same from a game that doesn't say whose Skylander fell (Trap Team): the one player's who has one on the portal, and
// their menu opens to swap it. With several players nothing is marked and no menu opens: a wrong guess would take a
// Skylander out of a Nuzlocke run for good. Any thread.
void OnlySkylanderTired();

// The portrait the game just drew for player `user`'s (0-3) Imaginator, `rgba` width * height * 4 bytes, rows top to
// bottom: kept as its picture for the menu and the launcher (portal/imaginator_picture.h, Core of Light #296), the newest
// each time. Nothing happens while that player's Skylander isn't a creation crystal. Any thread.
void KeepImaginatorPicture(uint32_t user, int width, int height, std::vector<uint8_t> rgba);

// The game wants back the Skylander player `user` took off and takes no other (Giants' "put the
// Skylander back on the portal", 301_PortalError_ToyMissing, after it came off in a shop or a
// talk; the console does the same): the menu for that player opens (unless portal_menu_auto_open
// is off) or, open, turns to a message naming that Skylander, and A or B puts it back. Taken off
// some other way than by the menu, it is the Skylander taken off last. Callable from any thread.
void PlayerSkylanderWantedBack(uint32_t user);
// For the input script's putback: puts back the Skylander the game wants back (above); false if
// it wants none back. UI thread.
bool PutBackWantedSkylander();
// How often the game has asked for a Skylander back so far (each new request once), for a test
// that then has to leave the shop another way. Any thread.
uint32_t WantedBackCount();

// The game says a level was finished (its own signal, the level as dev/where.h names it): in a
// Soul Gem run its first finish frees Skylanders (run_rules.h), and the player sees who. Any thread.
// `stars`: the stars the level has in the save now, one bit each, of `all_stars`; both 0: the game doesn't tell. A level
// played again is told too, it may have a new one.
void LevelFinished(std::string_view level, uint32_t stars = 0, uint32_t all_stars = 0);

// For the settings menu's Problem melden (problem_note.h), UI thread: the game's picture as it is
// now (the guest output, without the menus over it) as RGBA, false without one; the figures on the
// emulated portal ("Chop Chop (player 1), ..."); and a short message at the top of the screen. `edge`: right at the
// screen's edge, for one that comes over the game's pause menu and would cover its heading.
bool CaptureGamePicture(int& width, int& height, std::vector<uint8_t>& rgba);
// The same picture small and without waiting for the graphics card, from one thread of its own (last_seconds.cpp): Start asks for
// a copy, at most `max_width` wide, Take gives it once the card is done, some frames later, and false until then. Start does
// nothing while the one before is still there to be taken. HasSmallGamePictures: whether this SDK can do it.
bool HasSmallGamePictures();
bool StartSmallGamePicture(int max_width);
bool TakeSmallGamePicture(int& width, int& height, std::vector<uint8_t>& rgba);
std::string PortalFiguresText();
void ShowPortalToast(std::string text, bool edge = false);
// The same from any thread (a game hook's hint), in English or German as the menus are: the message goes to the UI
// thread. Spyro's Adventure's "Player 3: press A to join" (Core of Light #183). `whole`: it stays its whole time, the
// next message waits for it.
void PostPortalToast(const char* en, const char* de, float seconds = 2.4f, bool whole = false);
// With values: each "{}" of the text is the next of `values`. The text is looked up before they are in it, so it has a
// translation (portal/texts.h), which one put together with fmt::format can't have.
void PostPortalToast(const char* en, const char* de, std::initializer_list<std::string> values, float seconds = 2.4f);

// For a game integration that knows when the game shows its portal error screen ("too many
// Skylanders / items on the portal", a figure it can't read; `reason` is the game's own reason
// code, see magic_moment_watch.cpp): opens the portal check. It lists everything on the emulated
// portal, marks what there is too much of, and takes off what the player picks, so a stuck error
// screen can always be left. Only with the emulated portal and while no other menu is open.
// Not for "too many Skylanders" while the portal holds no more Skylanders than the game has players
// (SetPortalCheckPlayers): with one player in, a second figure brings up that screen with the game's own
// "Press A to join", and the check's window took the second controller's A (it marked player 1's figure
// to take off) so nobody could join that way (kit run 2026-12-08, Spyro's Adventure).
// Reason 100 is the library's own: a vehicle lies there and the game takes none now, so the vehicle is marked.
void ShowPortalCheck(uint32_t reason);
// SuperChargers: whether the game takes one vehicle for all its players now (its story, where one drives and the other
// shoots) or one for each (a race). With one, any player's pick replaces it, as a trap's does. Any thread.
void SetOneVehicleForAll(bool one);
// How many players the game can have at once, for ShowPortalCheck: 2 (the default), 3 with Spyro's
// Adventure's experimental third player. Any thread.
void SetPortalCheckPlayers(int players);
// The game left its error screen: closes the portal check if it is still open.
void ClosePortalCheck();

// The game stopped waiting: closes the menu again if AutoOpenPortalMenu opened it and nothing was
// chosen yet. Callable from any thread.
void CloseAutoOpenedPortalMenu();

// The game started its portal sequence for this player (the camera zooms out to the portal): a
// menu opened with the button and waiting for the portal screen comes up 0.6 s later, just before
// the game's "place your Skylander" text. Callable from any thread.
void PortalScreenComing(uint32_t user);

// The co-op guest's figure (network_figures.cpp), UI thread only. PlaceNetworkFigure puts it on a free slot for
// `user` (one of `preferred` first, never another player's) and counts it as that player's: the slot, -1 when
// none is free, -2 when it can't go on, -3 when the run's rules keep it off (as in the menu) or
// the same toy is on already for another player. TakeOffNetworkFigure takes it off the slot and forgets whose it was.
// `on_slot` hears the slot before the figure is there: the game's first write may come at once.
int PlaceNetworkFigure(uint32_t user, const std::array<uint8_t, 1024>& data, const std::vector<int>& preferred,
                       const std::function<void(int)>& on_slot);
void TakeOffNetworkFigure(int slot);
// Whether a Skylander of the host's PC is on the portal, so not a co-op guest's, an item, a trap or a vehicle.
bool HostSkylanderOn();
// The guest user the co-op guest on `user` plays as with the Skylander that goes on now: a lower player's place if that
// player has none on (GuestPlaceOfUser), else `user`. Nothing while that player's portal menu is open: their Skylander may
// be in hand and come back. UI thread only.
std::optional<uint32_t> NetworkFigurePlayer(uint32_t user);
// The running game's name in the catalog (portal_menu_games), empty when none is set. Any thread.
std::string MenuGame();
// Whether a figure is a whole Skylander, as the Recent lists have them: no half of a Swapper, no item, trap, vehicle or
// sidekick. UI thread only.
bool IsWholeSkylander(uint16_t id, uint16_t variant);
// Runs `fn` on the UI thread (false before RegisterPortalMenu). Any thread.
bool CallInMenuThread(std::function<void()> fn);

// Where a player's Skylander is on the screen, for the swap wheel over it (portal_swap_wheel_place): the point above
// its head, 0 .. 1 from the left and from the top of the game's picture; nullopt while it isn't there or not in view.
// Called on the UI thread. Without one the wheel comes up at the health bar.
struct ScreenPoint {
  float x = 0, y = 0;
  bool known = true;  // false: the player is in the game, but where isn't known (in a vehicle); at the health bar then
};
void SetPlayerScreenPoint(std::function<std::optional<ScreenPoint>(uint32_t user)> where);
// Whose the toy with this number (467 Enigma) is that came from the real portal (guest user): the player who asked for
// it, or whose it was found to be. nullopt: no such toy, or two of them with two owners. Any thread.
std::optional<uint32_t> RealToyOwner(uint16_t toy);
// The figure numbers (467 Enigma) of the Skylander a player has on the software portal, both halves of a swapped one.
// UI thread only.
std::vector<uint16_t> ToysOfPlayer(uint32_t user);

}  // namespace skylanders
