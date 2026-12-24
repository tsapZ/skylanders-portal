#pragma once

// The pieces the portal menu's new look is drawn with (the owner's choice, 2026-12-22: one column per element, the chosen
// Skylander standing in a stone portal lit in its element): the portal, a plain row of tabs and the bar with the buttons.
// UI thread only.

#include <cstddef>
#include <string>
#include <vector>

#include <imgui.h>

#include "portal_rex/stone_portal.h"

namespace skylanders::menu_draw {

// A row of tabs as plain words, the chosen one gold; scrolls like DrawTabRow. Returns the tab clicked, else -1. `end`: where
// the last word ended.
int DrawPlainTabs(ImDrawList* dl, ImVec2 a, float right, float size, const std::vector<std::string>& titles, size_t active,
                  size_t& first, bool clickable, float* end = nullptr);

// The bar at the bottom that holds the buttons: morpheus284's options bar from Core of Light (assets/README.md), its ends
// kept in shape. A plain dark bar when the picture couldn't be made.
// `edge_height`: a bar of more than one line keeps the stone's edges as thick as on a bar of this height.
void DrawMenuBar(ImDrawList* dl, ImVec2 a, ImVec2 b, float edge_height = 0);
// Over the game's picture: dark enough that a menu of the game behind it (its pause menu has large white words)
// doesn't get between the lines.
inline constexpr ImU32 kBackdrop = IM_COL32(10, 17, 46, 240);

// Off with portal_menu_classic (portal_menu.cpp), which keeps the framed panels in every menu.
bool NewLook();
// Off with portal_menu_animations = false: the portal's light stands still and pictures don't grow in.
bool Animated();

// A whole-screen page (the settings, achievements, players): the game's picture darkened, the title where the portal
// menu has its tabs, the bar for the buttons. Classic: the framed panel with its gold title. `a`, `b`: the room for
// the page's contents. The buttons go to `hints`; the space up to `hints_right` is free for a note.
struct MenuPage {
  ImVec2 a, b;
  ImVec2 hints;
  float hints_right = 0;
  bool classic = false;
};
// `classic_height`: how much of the window the earlier look's panel takes.
MenuPage DrawMenuPage(ImDrawList* dl, float width, float height, const char* title, float max_width,
                      float classic_height = 0.86f);

// Moves the row of buttons drawn from `page.hints` on (its first vertex, where the next button would start) to the
// middle of the bar. For a page without a note at the right. Classic: they stay at the left.
void CentreHints(ImDrawList* dl, const MenuPage& page, int first_vertex, float end);

// A line of a list or a question's answer: the chosen one on a soft blue band, the others plain. Classic: a tile
// each, the chosen one with a gold rim.
void DrawListRow(ImDrawList* dl, ImVec2 a, ImVec2 b, bool active);

// The settings' chosen row in the new look: the bar of the buttons in a soft gold light; and a row's small symbol
// (portal/setting_look.h).
void DrawStoneRow(ImDrawList* dl, ImVec2 a, ImVec2 b);
void DrawSettingSymbol(ImDrawList* dl, const char* symbol, ImVec2 centre, float size, ImU32 colour);

// The window that opens over a page (versions, details, options, questions): the stone frame, not see-through.
// Classic: the blue box with the gold rim.
void DrawWindow(ImDrawList* dl, ImVec2 a, ImVec2 b);

// Its picture and size in pixels; lives in portal_menu.cpp, which owns the textures.
ImTextureID MenuBarTexture(ImVec2& size);

}  // namespace skylanders::menu_draw
