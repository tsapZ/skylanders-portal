#pragma once

// The Portal of Power the portal menu's new look shows the chosen Skylander in. Only Dear ImGui is needed, not the games'
// SDK: Core of Light draws the same one in its figure library.

#include <imgui.h>

#include "portal/figure_info.h"

namespace skylanders::menu_draw {

// The Portal of Power as the top of a stone tower, `c` the middle of its opening, `r` its radius, `light` the colour it
// shines in. Drawn in two parts, the figure's picture between them: first everything behind it (front = false), then the
// near half of the rim, over its foot. The near stones have the elements' symbols etched into them; the one of `element`
// glows in the light, and the portal turns until it is the nearest one. `still`: the light doesn't move, and the
// portal stands right at once.
void DrawStonePortal(ImDrawList* dl, ImVec2 c, float r, ImU32 light, bool front,
                     portal::Element element = portal::Element::kNone, bool still = false);
// How far below `c` the portal reaches, in radii.
inline constexpr float kStonePortalBelow = 0.62f;

}  // namespace skylanders::menu_draw
