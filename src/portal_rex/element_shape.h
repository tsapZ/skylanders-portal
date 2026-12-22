#pragma once

// The element symbols the menus draw themselves, for where there is no picture of the game's own. Only Dear ImGui is
// needed, not the games' SDK: Core of Light uses them too.

#include <imgui.h>

#include "portal/figure_info.h"

namespace skylanders::menu_draw {

// An eight-pointed star, mountains, a drop with a wave, a flame, a gear, a skull, three leaves, a swirl, the sun, a crescent,
// Kaos' six petals; a
// cut gem for none. `fill` is the symbol, `detail` the lines and holes cut into it, `glow` the lighter inner parts.
void DrawElementShape(ImDrawList* dl, ImVec2 c, float r, portal::Element element, ImU32 fill, ImU32 detail, ImU32 glow);

}  // namespace skylanders::menu_draw
