#pragma once

// The games' own HUD has two players. With the extra players (Spyro's Adventure's experimental third player, Core of
// Light #183) players 3 and 4 get a panel of ours instead, in the look of the game's own (the owner's wish,
// 2026-12-04): the figure's picture in a ring of the player's colour with a "P3" / "P4" badge, its element symbol
// and level badge, its name, the gold above it and the health bar with its number. The owner's layout (2026-12-04): not more of them along the bottom,
// but two per side, stacked: player 3 above player 1's HUD on the left, player 4 above player 2's on the right.
// The game hands each extra player's state over from its own thread (SetExtraPlayerHud, every frame or so); the
// panel draws it on the UI thread and fades out a moment after the last update (the player left, a level load).
// A game that can show the player in a copy of its own HUD (Spyro's Adventure, 2026-12-08) sets panel = false: then
// only the ring under the player (or its badge) comes from here.

#include <cstdint>

namespace rex::ui {
class ImGuiDrawer;
}  // namespace rex::ui

namespace skylanders {

struct ExtraPlayerHud {
  uint16_t figure_id = 0, variant = 0;  // the figure the player plays (its picture), 0 = none known
  // That figure's first four bytes (its serial, byte 0 lowest), 0 = not known. Picks his own figure for the nickname
  // when the portal holds two of the same (Core of Light #183: player 3 showed player 2's nickname).
  uint32_t serial = 0;
  float health = 0.0f, max_health = 0.0f;
  int level = 0;  // the level the game shows, 0 = not known (no badge)
  int gold = -1;  // the gold the game shows, -1 = not known (no coin row); a rise shows the game's pot of gold
                  // (art key "ui:potgold", if the game has one) in place of the picture for a moment, as its own HUD
  // The game draws its HUD in the middle 16:9 of a wider window (Spyro's Adventure's ultrawide_hud) rather than
  // stretched across it: the panel goes where the game's HUD is.
  bool hud_in_middle_16_9 = false;
  // The ring on the ground under the player, as the game draws players 1 and 2's (Spyro's Adventure: its models
  // player01_icon / player02_icon, none for more players): the ring's centre and the ends of two radii at right angles,
  // projected by the game onto the window (0..1 across and down). ring = false: none (a game without it, the player
  // behind the camera).
  bool ring = false;
  float ring_centre[2]{}, ring_a[2]{}, ring_b[2]{};
  // The game draws its 3D picture in the middle 16:9 of a wider window (black bars): the ring's 0..1 are of that part.
  bool ring_in_middle_16_9 = false;
  // The game draws the ring itself, in the scene where rocks and feet hide it (Spyro's Adventure, Core of Light #183:
  // an overlay ring drew over them): only the "P3" / "P4" badge at the ring's front comes from here.
  bool ring_badge_only = false;
  // The game draws the player's panel itself (Spyro's Adventure: a second copy of its own HUD for players 3 and 4):
  // only the ring (or its badge) comes from here.
  bool panel = true;
};

// Player 3 or 4 (`player`: 3 or 4) is in the world with this state; any thread, cheap (a lock and a copy).
void SetExtraPlayerHud(int player, const ExtraPlayerHud& hud);
// The player left: the panel fades out now instead of after the timeout.
void ClearExtraPlayerHud(int player);

// A line where player 3's or 4's panel would be, while he isn't in: how he joins. Any thread, cheap; to be called every frame or
// so while it should show, as SetExtraPlayerHud (it fades out half a second after the last call).
enum class ExtraJoinLine {
  kPressA,   // "Player 3 / (A) Press to join"
  kChoose,   // he pressed it and has no Skylander yet: "Player 3 / (A) Choose a Skylander"
};
void ShowExtraPlayerJoinLine(int player, ExtraJoinLine line);

// Where the panels sit, in units of a 1920 x 1080 screen: the bottom edge of player 3's panel on the left and player
// 4's on the right (scaled with the height), i.e. just above the game's own HUD there; `side` the distance of the
// picture's edge from the HUD area's side (scaled with its width: the whole window, or its middle 16:9 when the game
// puts its HUD there, as the game's own HUD is laid out). Each game sets its own once; the defaults suit Spyro's
// Adventure.
void SetExtraPlayerHudLayout(float left_bottom, float right_bottom, float side);

// Call once the drawer exists (ReXApp::OnCreateDialogs).
void RegisterExtraPlayerHud(rex::ui::ImGuiDrawer* drawer);

// Removes it; call from ReXApp::OnShutdown (the pictures belong to the menu's drawer).
void ShutdownExtraPlayerHud();

}  // namespace skylanders
