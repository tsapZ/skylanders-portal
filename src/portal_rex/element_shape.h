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

// The small mark of a special toy, about r big: `art` is the games' own symbol from the player's disc (ToyKindKey: Swap
// Force and SuperChargers have the Swappers', Imaginators the Senseis'). Without one our own drawing in the same gold: a
// horned head for a Giant, two arrows for a Swapper, a crystal for a Trap Master, a steering wheel for a SuperCharger, a
// bud for a Sensei. Nothing for kNone.
void DrawToyKindMark(ImDrawList* dl, ImVec2 c, float r, portal::ToyKind kind, int alpha = 255, ImTextureID art = ImTextureID{});

// The symbol's name in the art keys ("kind:swapper") and in the shared picture folders ("kind-swapper.png"); empty for the
// kinds no game has a picture of.
inline const char* ToyKindKey(portal::ToyKind kind) {
  return kind == portal::ToyKind::kSwapper ? "swapper" : kind == portal::ToyKind::kSensei ? "sensei" : "";
}

}  // namespace skylanders::menu_draw
