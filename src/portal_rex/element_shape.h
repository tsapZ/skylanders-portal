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

// The small mark of a special toy on a dark disc of radius r with a rim: broad shoulders for a Giant, a disc in two shifted
// halves for a Swapper, a crystal for a Trap Master, a steering wheel for a SuperCharger, a throwing star for a Sensei.
// Nothing for kNone. Our own drawings, not the symbols on the packages.
void DrawToyKindMark(ImDrawList* dl, ImVec2 c, float r, portal::ToyKind kind, int alpha = 255);

}  // namespace skylanders::menu_draw
