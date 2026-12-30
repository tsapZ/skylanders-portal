#pragma once

// Input plumbing for the portal menu (portal_menu.h). The game's input system is built like the
// SDK's default one, but every driver is wrapped, so the menu can
//   - notice its open button on any controller and know which player that controller is,
//   - hide all controller and keyboard input from the game while the menu is open,
//   - read each controller itself while the game sees nothing.
// The Guide button is always hidden from the game; the game has no use for it. Buttons that may
// start an open entry (Back for back+start or hold_back) reach the game only once it's clear
// they don't open the menu, so Back doesn't open the game's pause menu on the way.
// keyboard_player picks which player the keyboard plays as.
//
// Besides the portal menu, the same kind of button entries take the item off the portal
// (portal_item_off_buttons), open the player menu (player_menu_buttons) and the settings menu
// (settings_menu_buttons), and swap back to the Skylander played before
// (portal_quick_swap_buttons). A game can add an action of its own setting (SetButtonEntries), e.g.
// Spyro's Adventure's gather_buttons.

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/input/device.h>
#include <rex/input/input.h>

namespace rex::input {
class InputDriver;
}  // namespace rex::input
namespace rex::system {
class IInputSystem;
}  // namespace rex::system

REXCVAR_DECLARE(std::string, portal_menu_open_buttons);
REXCVAR_DECLARE(std::string, portal_item_off_buttons);
REXCVAR_DECLARE(std::string, player_menu_buttons);
REXCVAR_DECLARE(std::string, settings_menu_buttons);
REXCVAR_DECLARE(std::string, portal_quick_swap_buttons);
REXCVAR_DECLARE(std::string, portal_swap_wheel_buttons);
REXCVAR_DECLARE(std::string, portal_swap_wheel_beside_buttons);
REXCVAR_DECLARE(std::string, portal_swap_wheel_place);
REXCVAR_DECLARE(bool, portal_swap_wheel_elements);
REXCVAR_DECLARE(bool, portal_swap_wheel_items);
REXCVAR_DECLARE(bool, portal_swap_wheel_companions);

namespace skylanders {

// The SDK's default input system (SDL or XInput by input_backend, keyboard/mouse emulation, the
// fallback device) with every driver wrapped for the portal menu. Pass it as
// RuntimeConfig::input_factory in OnPreSetup.
std::unique_ptr<rex::system::IInputSystem> CreatePortalMenuInputSystem(bool tool_mode);

// Wraps an extra driver the app adds later (e.g. scripted input for tests) the same way.
// `pollable`: its GetDeviceState may also be called from the UI thread.
std::unique_ptr<rex::input::InputDriver> WrapForPortalMenu(
    std::unique_ptr<rex::input::InputDriver> driver, bool pollable, bool keyboard = false);

namespace menu_input {

// What a button entry does.
enum class ButtonAction {
  kPortalMenu,  // portal_menu_open_buttons
  kItemOff,     // portal_item_off_buttons
  kPlayerMenu,  // player_menu_buttons
  kSettingsMenu,  // settings_menu_buttons
  kQuickSwap,     // portal_quick_swap_buttons
  kSwapWheel,     // portal_swap_wheel_buttons: the wheel is open while they are held
  kBesideWheel,   // portal_swap_wheel_beside_buttons (BesideWheelButtons): the same for magic items, traps, vehicles, sidekicks
  kGather,        // the game's own setting (SetButtonEntries): every player to the one who pressed it
  kCoopLobby,     // Back + LB while a co-op add-on is there: the launcher opens its lobby, the game sees nothing
  kPhotoMode,     // photo_mode_buttons (photo_mode.cpp), empty by default
};

// The second wheel's buttons; empty when there is none, also when it has the first wheel's: that one keeps everything then.
std::string BesideWheelButtons();

// Called on a game input thread when a controller's button entry for `action` fires while no menu
// is open, with the device and the player (guest user index) it belongs to.
void SetButtonHandler(ButtonAction action,
                      std::function<void(rex::input::DeviceId device, uint32_t user)> handler);
// The button entries of an action whose setting the game defines itself (kGather; Spyro's Adventure's
// gather_buttons), in the *_buttons format, read at each check like the others. Without one the action has no
// entries, so a game that doesn't have it keeps no button back for it. `value` runs on the input threads with this
// file's locks held: it may read settings, but must not call back into menu_input (that would deadlock).
void SetButtonEntries(ButtonAction action, std::function<std::string()> value);
// Same as SetButtonHandler(ButtonAction::kPortalMenu, handler).
void SetOpenHandler(std::function<void(rex::input::DeviceId device, uint32_t user)> handler);

// While open, the game sees every wrapped device as a neutral controller. Closing keeps hiding a
// device until all its buttons are released, so the closing press doesn't reach the game.
void SetMenuOpen(bool open);
bool MenuOpen();
// An open menu that is this player's alone (guest user index): only their controllers are kept from the game, the others
// play on. Right after SetMenuOpen(true); SetMenuOpen(false) ends it.
void SetMenuOwner(uint32_t user);
// Who steers the open menu, the others can't: the controllers that play as `user`, else the one that opened it (one in
// "Not playing"), and with `keyboard` the keyboard and mouse. While it is open nobody else's settings buttons close it
// either. Right after SetMenuOpen(true); SetMenuOpen(false) ends it. Without it (the player menu) everybody steers.
void SetMenuSteeredBy(uint32_t user, rex::input::DeviceId opener, bool keyboard);
// The controllers that steer a menu of this player's (SetMenuSteeredBy).
std::vector<rex::input::DeviceId> MenuPads(uint32_t user, rex::input::DeviceId opener);
// None of them is connected any more and the keyboard isn't this player's, while somebody else on this PC plays: for them
// the game stands still behind a menu nobody can close. The keyboard alone is nobody else, it may be the same person's,
// unless it plays on behind the menu (SetMenuOwner).
bool MenuLeftAlone(uint32_t user, rex::input::DeviceId opener);
// What the open menu (SetMenuSteeredBy) has to know each frame. UI thread.
struct MenuWatch {
  bool left = false;        // its player's controller has been gone for 5 s and somebody else waits (MenuLeftAlone)
  bool may_close = false;   // its player has done nothing for 10 s: the others may close it, not steer it
  // Another player plays on behind it (SetMenuOwner; input in the last 30 s) and its own has done nothing for 30 s.
  bool quiet = false;
  // The game stands still and one of the others has a controller in hand (any input since the game started) to do it
  // with, holding B. Not with a menu the others play on behind: B is a move there.
  bool pad_may = false;
  bool pad_closes = false;  // held for 2 s
};
// `used`: the keyboard or the mouse did something since the last call. While the game stands still it asks for no
// controller, so this looks itself which ones are there: one that comes back works again.
MenuWatch WatchMenu(bool used, std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
// The keyboard may close the open menu although it doesn't steer it (MenuWatch::may_close).
bool KeyboardMayCloseMenu();
// The keyboard and mouse may act on the open menu: no menu, one everybody steers, one they steer (SetMenuSteeredBy), or
// one whose player has no controller now. The last not while the keyboard plays on as another player (SetMenuOwner).
bool KeyboardSteersMenu();
// The player the keyboard and mouse belong to, also with the keyboard as a controller off (keyboard_player).
uint32_t KeyboardUser();
// The same for one player only (guest user index), while the others play on: a quick swap. MenuOpen() stays false.
void SetUserHidden(uint32_t user, bool hidden);
// Only this player's right stick is kept from the game: it points in the swap wheel while the player walks on.
void SetRightStickHidden(uint32_t user, bool hidden);
// Left and right on this player's d-pad turn the swap wheel's pages: a press made meanwhile never reaches the game, also
// when it is let go only after the wheel closed. One that was down before stays the game's.
void SetPageButtonsHidden(uint32_t user, bool hidden);

// The open menu (the portal or the player menu) can be asked to close like with its Back button,
// so that the settings menu can come up instead. Set right after SetMenuOpen(true); SetMenuOpen
// (false) clears it. While one is set, the settings menu's button entry fires even though a menu
// is open. UI thread.
void SetMenuCloser(std::function<void()> closer);
// Asks the open menu to close; false if no menu is open or it can't be closed this way.
bool CloseOpenMenu();

// The device's current state, read now from the UI thread; nullopt for devices that can't be
// polled there (keyboard/mouse emulation) or that are gone.
std::optional<rex::input::X_INPUT_GAMEPAD> ReadPad(rex::input::DeviceId device);

// The player a device plays as: its connection slot for controllers, keyboard_player - 1 for the
// keyboard, 0 for other synthetic devices.
uint32_t UserOf(rex::input::DeviceId device);

// The keyboard/mouse emulation device, if there is one.
std::optional<rex::input::DeviceId> KeyboardDevice();

// A device that plays as a given player: a controller the menu can poll if there is one, else
// the keyboard when it plays as that player.
struct PlayerDevice {
  rex::input::DeviceId id;
  bool keyboard = false;
};
std::optional<PlayerDevice> DeviceForUser(uint32_t user);

// All controllers the menu can poll that play as this player: not one in "Not playing" and not a fifth one, which the
// game doesn't see.
std::vector<rex::input::DeviceId> PadsOfUser(uint32_t user);
// A controller or the keyboard of this PC (not a co-op guest's pad) plays as this user.
bool LocalDeviceOfUser(uint32_t user);
// The same without a controller put into "Not playing" and without the second entry of another one.
bool LocalDevicePlaysAs(uint32_t user);

// Buzzes the player's controllers for a moment at `percent` of full strength (F4 > Controller,
// when the vibration strength changes; SwapForceRecomp #73).
void RumbleTest(uint32_t user, int percent);

// The game stands still behind a menu (rexglue-sdk frame_gate.h): the motors it left on go off and what it still sends
// them is dropped, since its own "off" waits with its next frame; and the menu's reads of the controllers (ReadPad) also
// look for the settings menu's buttons, as the game asks for no controller meanwhile.
void SetGameStopped(bool stopped);

// The guest user each connection slot plays as when nobody moved its controller, the first controller connected first
// (default 0 1 2 3). The player menu sets it with the extra players (SetPlayerMenuExtraPlayers, PlayerColumns::
// UserOfSlot). Not the four users once each: left as it was, with a log line.
void SetSlotUsers(const std::array<uint32_t, rex::input::kMaxGuestUsers>& users);

// Makes a device play as `user` (nullopt: back to its slot). For test scripts that act as a
// second player. `not_playing`: the player put it into "Not playing", so the game sees it untouched
// (portal::PlayerColumns::SilentForGame).
void SetDevicePlayer(rex::input::DeviceId device, std::optional<uint32_t> user, bool not_playing = false);
// Marks the co-op add-on's network pad (network_pad.cpp): the game sees nothing from it while it has no player in
// a level (the title, its menus, a load; dev/where.h HasPlayer), so a guest pressing at the title screen doesn't
// become player 1 (the game takes whoever presses there first). `home_user` (0-based) is where SetDevicePlayer's
// "back to its slot" puts it: player 2 for the first guest, 3 and 4 for the others.
void SetDeviceGuest(rex::input::DeviceId device, uint32_t home_user = 1);
// The device is the co-op guest's pad (SetDeviceGuest).
bool IsDeviceGuest(rex::input::DeviceId device);
// Which guests the game may see, by their home user (bit n: a guest whose SetDeviceGuest home is guest user n); the
// others are mute for the game as outside play. Default all. Spyro's Adventure's extra players clear player 3's guest
// (user 3) until player 2 or 3 is in and player 4's (user 2) until player 3 or 4 is: the game's join of player 2 takes A
// from any controller, so a guest there for player 3 started player 2's join on whoever had player 2's controller
// (code review 2026-12-14). Any thread.
void SetGuestHomesLive(uint32_t users);
// A guest pad's home player (SetDeviceGuest's home_user, 0-based; 1 = player 2, the first guest); 0 for any other device.
uint32_t GuestHomeUser(rex::input::DeviceId device);

// Shows the game a short press of `button` (X_INPUT_GAMEPAD_*) on every device of `user`, a moment
// from now and even while the device is still hidden after a menu: the menu presses the game's own
// buttons with it (B "leave the game" on the portal screen).
void TapButton(uint32_t user, uint16_t button);
// The same press again and again until EndTaps, for a game screen that takes the button only after a while (Swap Force's
// "Unjoin Game"). It also ends when the player presses something, and after 12 s.
void TapButtonUntilEnd(uint32_t user, uint16_t button);
void EndTaps();
// The same, but it reaches the game while a menu is open too (its own slot, so a TapButton doesn't replace it):
// the portal menu's pause behind it (PauseGameWhileMenuOpen: Start on open, B before a swap).
void TapButtonThroughMenu(uint32_t user, uint16_t button);

// The X_INPUT_GAMEPAD_* bit of a button name as the *_buttons settings write it ("b", "rs",
// "start", ...); 0 for an unknown name.
uint16_t ButtonByName(const std::string& name);
// The buttons pressed (down after up) on any controller or the keyboard since the last call, as
// X_INPUT_GAMEPAD_* bits; the game sees them as usual. For the movie skip (movie_skip.h).
uint16_t TakeNewPresses();
// These buttons, where they are held right now, stay hidden from the game until they are let go: a press that did
// something of ours (the movie skip) isn't also one for the game.
void HideUntilReleased(uint16_t buttons);
// The buttons newly pressed since the last call on the devices that play as this player (0-3), as the game sees
// them: not a press made while a menu is open. Any thread. For Spyro's Adventure's player 3, who joins with A
// (Core of Light #183); the game itself reads that player's controller only once player 3 is in.
uint16_t TakeUserPresses(uint32_t user);
// The portal menu's "Leave the game" for this player (0-3), kept until it's asked for: the menu's tap of the game's
// leave button (TapButton) isn't among TakeUserPresses' presses. Any thread.
void NoteUserLeaves(uint32_t user);
bool TakeUserLeaves(uint32_t user);
// Lets SDL pass controller events on while the game window is in the background, as the setting
// controller_in_background says (Core of Light #111); at the input system's start and when the setting changes.
void ApplyControllerBackground();
// The same presses, collected apart for the games' Skip talks option, so it and the movie skip don't take each
// other's.
uint16_t TakeNewSkipPresses();

// True when this button set fires the open button (used by the menu to close again with the
// same button). Edge detection is the caller's job.
bool IsOpenChord(uint16_t buttons);
// The same for any action's entries.
bool IsActionChord(ButtonAction action, uint16_t buttons);

// A device the input system has now, for the player menu.
struct ConnectedDevice {
  rex::input::DeviceId id;
  std::string name;
  uint32_t slot = 0;       // connection order
  uint32_t user = 0;       // the player it plays as now
  uint32_t natural_user = 0;  // the player it plays as when nobody moved it
  bool keyboard = false;   // the keyboard/mouse emulation
  bool pollable = false;   // ReadPad works for it
  bool reassigned = false;  // moved with SetDevicePlayer
  // The co-op guest's network pad (SetDeviceGuest). The host's own screens (settings, player menu, achievements,
  // problem note, portal check and overview) skip it when they read pads: a guest steers only the game and his own
  // portal menu, never the host's settings (co-op security review 2026-12-13).
  bool guest = false;
};
// Controllers, the keyboard and other wrapped devices (a test script), in connection order. Without the ones left out as
// a second entry of another controller (portal/twin_pads.h, controller_hide_remapped).
std::vector<ConnectedDevice> ConnectedDevices();

// The name of the controller that pressed a button last ("PS4 Controller"), empty before any: the
// menus' hints show that controller's buttons (Core of Light #29). Any thread.
std::string LastPadName();

}  // namespace menu_input
}  // namespace skylanders
