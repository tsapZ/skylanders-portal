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
// Its picture and size in pixels; lives in portal_menu.cpp, which owns the textures.
ImTextureID MenuBarTexture(ImVec2& size);

}  // namespace skylanders::menu_draw
