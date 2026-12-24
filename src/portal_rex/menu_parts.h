#pragma once
// Pieces of the portal menu for the pages in files of their own, so they look and behave the same. They live in portal_menu.cpp,
// which owns the textures. UI thread only.

#include <cstdint>
#include <string>
#include <string_view>

#include <imgui.h>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"

namespace skylanders::menu_draw {

ImU32 ElementTint(portal::Element element, float brightness = 1.0f, int alpha = 255);
// "Undead" / "Untot", in the menu's language.
std::string_view ElementWord(portal::Element element);
// The game's symbol of the element.
void DrawElementMark(ImDrawList* dl, ImVec2 c, float r, portal::Element element);
// The game's coin.
void DrawCoin(ImDrawList* dl, ImVec2 c, float r);
// A figure's picture, cut to a circle; its element's symbol while there is none.
void DrawRoundPicture(ImDrawList* dl, ImVec2 c, float r, const portal::SkylanderInfo* sky);

// The plainest figure of a run's character (CharacterName), or null.
const portal::SkylanderInfo* FigureOfCharacter(const std::string& name);

// The game as a still picture behind a menu, as behind the portal menu. False, and it plays on, when a friend plays along in
// their own copy. One ReleaseGameStill for each true.
bool HoldGameStill();
void ReleaseGameStill();

}  // namespace skylanders::menu_draw
