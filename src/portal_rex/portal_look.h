#pragma once

// The pieces the portal menu's new look is drawn with (the owner's choice, 2026-12-22: one column per element, the chosen
// Skylander standing in a stone portal lit in its element): the portal, a plain row of tabs and the bar with the buttons.
// UI thread only.

#include <cstddef>
#include <string>
#include <vector>

#include <imgui.h>

namespace skylanders::menu_draw {

// The Portal of Power as the top of a stone tower, `c` the middle of its opening, `r` its radius, `light` the colour it
// shines in. Drawn in two parts, the figure's picture between them: first everything behind it (front = false), then the
// near half of the rim, over its foot.
void DrawStonePortal(ImDrawList* dl, ImVec2 c, float r, ImU32 light, bool front);
// How far below `c` the portal reaches, in radii.
inline constexpr float kStonePortalBelow = 0.62f;

// A row of tabs as plain words, the chosen one gold; scrolls like DrawTabRow. Returns the tab clicked, else -1. `end`: where
// the last word ended.
int DrawPlainTabs(ImDrawList* dl, ImVec2 a, float right, float size, const std::vector<std::string>& titles, size_t active,
                  size_t& first, bool clickable, float* end = nullptr);

// The bar at the bottom that holds the buttons: morpheus284's options bar from Core of Light (assets/README.md), its ends
// kept in shape. A plain dark bar when the picture couldn't be made.
void DrawMenuBar(ImDrawList* dl, ImVec2 a, ImVec2 b);
// Over the game's picture: dark enough that a menu of the game behind it (its pause menu has large white words)
// doesn't get between the lines.
inline constexpr ImU32 kBackdrop = IM_COL32(10, 17, 46, 240);

// Off with portal_menu_classic (portal_menu.cpp), which keeps the framed panels in every menu.
bool NewLook();

// A whole-screen page (the settings, achievements, players): the game's picture darkened, the title where the portal
// menu has its tabs, the bar for the buttons. Classic: the framed panel with its gold title. `a`, `b`: the room for
// the page's contents. The buttons go to `hints`; the space up to `hints_right` is free for a note.
struct MenuPage {
  ImVec2 a, b;
  ImVec2 hints;
  float hints_right = 0;
  bool classic = false;
};
MenuPage DrawMenuPage(ImDrawList* dl, float width, float height, const char* title, float max_width);

// A line of a list or a question's answer: the chosen one on a soft blue band, the others plain. Classic: a tile
// each, the chosen one with a gold rim.
void DrawListRow(ImDrawList* dl, ImVec2 a, ImVec2 b, bool active);

// The window that opens over a page (versions, details, options, questions): the stone frame, not see-through.
// Classic: the blue box with the gold rim.
void DrawWindow(ImDrawList* dl, ImVec2 a, ImVec2 b);

// Its picture and size in pixels; lives in portal_menu.cpp, which owns the textures.
ImTextureID MenuBarTexture(ImVec2& size);

}  // namespace skylanders::menu_draw
