#pragma once
// How a run's shop page looks (Core of Light #284): the menus' whole-screen page, morpheus284's stone frame round each offer,
// and in it the game's own Soul Gem with the Skylander. Only drawing: run_shop.cpp has the page, portal/shop_page.h what is in
// it. Drawn without a game too (a test tool writes the page as pictures).

#include <string>

#include <imgui.h>

#include "portal/figure_catalog.h"
#include "portal/shop_page.h"

namespace skylanders::menu_draw {

struct ShopLook {
  const portal::run::ShopPage* page = nullptr;
  int player = -1;       // 0-3: whose page it is, shown when several play; -1: nobody else is there
  std::string joined;    // the Skylander bought just now, for a moment
  bool failed = false;   // it couldn't be bought, for a moment
  float refused = 0;     // 1 .. 0 after A without enough coins: the price stands out
  bool german = false;
  uint32_t opens_in = 0;      // new levels until the shop is there again (run_shop_every); 0: it is
  bool before_first = false;  // no level finished in this run yet, so there was never anything to buy
};

struct ShopHit {
  size_t over = portal::run::ShopPage::kNone;  // the mouse moved onto this card
  bool buy = false;                            // clicked the chosen card or the button
  bool close = false;                          // clicked the close button
};

// The page over the whole window `display`. It sets the scale itself: the page fits a window narrower than 4:3 as well.
ShopHit DrawShopPage(ImDrawList* dl, ImVec2 display, const ShopLook& look);

// A Soul Gem of the game with the Skylander in it, its points at `r` from `c`. The game's pictures by art key
// (portal_menu.h SetArtImageProvider): "soulgem:frame", square, its points at the edge and its middle open (portal/
// soul_gem_frame.h), without which it is the menu's round picture; and "soulgem:<toy id>", without which it is the figure's own
// picture.
void DrawSoulGem(ImDrawList* dl, ImVec2 c, float r, const portal::SkylanderInfo* sky, bool chosen);

}  // namespace skylanders::menu_draw
