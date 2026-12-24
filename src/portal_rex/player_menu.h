#pragma once

// The player menu: which controller plays as which player. Opens with player_menu_buttons (default
// L3 + R3 together) on any controller or bind_player_menu (F9) on the keyboard. It shows the two
// players the games have and a column for controllers that don't play. Every controller moves
// itself with left / right, all at the same time, so a Bluetooth controller that dropped out
// and came back as another player is put back in a moment; Y puts every controller back in
// connection order. The game sees no input while it is open.
//
// The assignment lasts for this session (controllers get new ids when they reconnect).
// Needs the input system from CreatePortalMenuInputSystem (portal_menu_input.h).

#include <cstdint>

namespace rex::ui {
class ImGuiDrawer;
class WindowedAppContext;
}  // namespace rex::ui

namespace skylanders {

void RegisterPlayerMenu(rex::ui::ImGuiDrawer* drawer, rex::ui::WindowedAppContext* app_context);

// The player menu as an action row for the settings menu ("Open the player menu"), so it opens
// from there too (its button combination can be switched off).
struct Setting;
struct SettingsPage;
Setting PlayerMenuSetting();
// The swap wheel's rows for the Controls page, after Quick swap: its button and where it comes up.
void AddSwapWheelSettings(SettingsPage& page);

// Closes the menu; call from ReXApp::OnShutdown.
void ShutdownPlayerMenu();

// A game with extra players (Spyro's Adventure's extra_players and extra_players_four) gets their
// columns after Player 2: 1 = Player 3 (guest user 3), 2 = Players 3 and 4 (guest user 2 too; with
// four players every guest user plays, so there is no "Not playing" column). 0 by default; set once
// at the start.
void SetPlayerMenuExtraPlayers(int extras);
// The same with one extra player or none (SetPlayerMenuExtraPlayers(on ? 1 : 0)); on leaves a setting of two alone.
void SetPlayerMenuThirdPlayer(bool on);

// The player (0 = player 1) a controller on guest user `user` plays as, for labels and colours: players 1 and 2 on
// guest users 0 and 1, the extra players as SetPlayerMenuExtraPlayers set them (player 3 on guest user 3, player 4 on
// 2). A guest user no player has keeps its own index, as before there were extra players.
uint32_t PlayerIndexOfUser(uint32_t user);
// Whether a controller on guest user `user` is a player's in this game (not in the menu's "Not playing" column).
bool UserPlays(uint32_t user);
// A controller on guest user `user` that was put into "Not playing": portal::PlayerColumns::SilentForGame.
bool SilentForGame(uint32_t user, bool put_there, bool other_plays);
// The guest user a co-op guest on `user` plays as when their Skylander goes on (portal::PlayerColumns::GuestPlace).
uint32_t GuestPlaceOfUser(uint32_t user, uint32_t taken);

}  // namespace skylanders
