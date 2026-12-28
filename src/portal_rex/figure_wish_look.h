#pragma once

// How a wish for a real figure looks (portal/figure_wish.h): the bar the portal menu's messages stand in, with the Skylander's
// round picture in a ring of the colour of the player who asks. Only drawing, so a test tool can write it as pictures without
// a game. UI thread only.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <imgui.h>

namespace skylanders::menu_draw {

struct WishLook {
  uint32_t player = 0;  // the number shown minus one, for the colour
  std::string text;     // "Player 2 would like Bash"
  std::string name;     // the part of it that stands out: "Bash"
  // Draws the Skylander's picture, a circle at `c`; the menu has it (its own pictures of Imaginators, the rim of square ones).
  std::function<void(ImDrawList* dl, ImVec2 c, float r)> picture;
};

// The first bar's top, where the menu's messages stand too, and the room `count` of them take: a message goes below them.
float WishBarsTop();
void SetWishBarsBelow(bool (*up)(), float bottom);  // portal_menu.h SetPromptBox
float WishBarsHeight(size_t count);

// One bar per wish below each other, in the middle of a window `width` wide: of players who aren't in the game yet.
void DrawWishBars(ImDrawList* dl, float width, const std::vector<WishLook>& wishes);

// The same smaller, for a player in the game: above their health bar, `at` the middle of its lower edge. In lines, at most
// kWishBesideBar wide (portal/figure_wish.h).
void DrawWishAtBar(ImDrawList* dl, ImVec2 at, const WishLook& wish);

}  // namespace skylanders::menu_draw
